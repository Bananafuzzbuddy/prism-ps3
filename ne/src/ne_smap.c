/* NE virtual PS2 network adapter: see ne_smap.h. Line-for-line with PCSX2's SpeedRead/SpeedWrite,
 * smap_read8/16/32, smap_write8/16/32, emac3_write, tx_process, rx_process, smap_*DMA8Mem and
 * smap_async, minus the ATA/HDD and flash parts (the bay advertises SMAP only). Differences, each on
 * purpose: registers are a 16 KB window (SPEED + SMAP + BDs) instead of PCSX2's 64 KB; the deferred
 * RXEND is raised from smap_tick; PHY reset values (ad_reset) are ps2sdk's own ID checks. */
#include "ne_smap.h"

#ifdef NE_HOST
#include <string.h>
#else
#include "ne_libc.h"
#endif

#define SPD(o)		(0x10000000u + (o))
#define SMAP(o)		(0x10000100u + (o))
#define DEV9_R_REV	0x1F80146Eu

#define SPD_R_REV_1	SPD(0x00)
#define SPD_R_REV_2	SPD(0x02)
#define SPD_R_REV_3	SPD(0x04)
#define SPD_R_0e	SPD(0x0e)
#define SPD_R_20	SPD(0x20)
#define SPD_R_DMA_CTRL	SPD(0x24)
#define SPD_R_INTR_STAT	SPD(0x28)
#define SPD_R_INTR_MASK	SPD(0x2a)
#define SPD_R_PIO_DIR	SPD(0x2c)
#define SPD_R_PIO_DATA	SPD(0x2e)
#define SPD_R_XFR_CTRL	SPD(0x32)
#define SPD_R_IF_CTRL	SPD(0x64)
#define SPD_CAPS_SMAP	(1 << 0)

#define SMAP_INTR_EMAC3	(1 << 6)
#define SMAP_INTR_RXEND	(1 << 5)
#define SMAP_INTR_TXEND	(1 << 4)
#define SMAP_INTR_RXDNV	(1 << 3)
#define SMAP_INTR_TXDNV	(1 << 2)

#define SMAP_R_BD_MODE		SMAP(0x02)
#define SMAP_R_INTR_CLR		SMAP(0x28)
#define SMAP_R_TXFIFO_CTRL	SMAP(0xf00)
#define SMAP_R_TXFIFO_WR_PTR	SMAP(0xf04)
#define SMAP_R_TXFIFO_SIZE	SMAP(0xf08)
#define SMAP_R_TXFIFO_FRAME_CNT	SMAP(0xf0c)
#define SMAP_R_TXFIFO_FRAME_INC	SMAP(0xf10)
#define SMAP_R_TXFIFO_DATA	SMAP(0x1000)
#define SMAP_R_RXFIFO_CTRL	SMAP(0xf30)
#define SMAP_R_RXFIFO_RD_PTR	SMAP(0xf34)
#define SMAP_R_RXFIFO_SIZE	SMAP(0xf38)
#define SMAP_R_RXFIFO_FRAME_CNT	SMAP(0xf3c)
#define SMAP_R_RXFIFO_FRAME_DEC	SMAP(0xf40)
#define SMAP_R_RXFIFO_DATA	SMAP(0x1100)
#define SMAP_FIFO_RESET		(1 << 0)
#define SMAP_FIFO_DMAEN		(1 << 1)

#define E3(o)			SMAP(0x1f00 + (o))
#define E3_END			E3(0x70)
#define SMAP_R_EMAC3_MODE0_L	E3(0x00)
#define SMAP_R_EMAC3_TxMODE0_L	E3(0x08)
#define SMAP_R_EMAC3_TxMODE1_L	E3(0x0c)
#define SMAP_R_EMAC3_STA_CTRL_L	E3(0x5c)
#define SMAP_R_EMAC3_STA_CTRL_H	E3(0x5e)
#define E3_RXMAC_IDLE		(1u << 31)
#define E3_TXMAC_IDLE		(1u << 30)
#define E3_SOFT_RESET		(1u << 29)
#define E3_TX_GNP_0		(1u << 31)
#define E3_PHY_OP_COMP		(1u << 15)
#define E3_PHY_READ		(1u << 12)
#define E3_PHY_WRITE		(2u << 12)
#define E3_PHY_REG_MSK		0x1f

#define BD_TX_BASE		SMAP(0x2f00)
#define BD_RX_BASE		SMAP(0x3100)
#define BD_SIZE			512
#define BD_N			64
#define BD_TX_READY		(1 << 15)
#define BD_RX_EMPTY		(1 << 15)

#define PHY_BMCR	0x00
#define PHY_BMSR	0x01
#define PHY_IDR1	0x02
#define PHY_IDR2	0x03
#define PHY_ANAR	0x04
#define PHY_ANLPAR	0x05
#define PHY_STS		0x10
#define BMCR_RST	(1 << 15)
#define BMCR_ANEN	(1 << 12)
#define BMSR_ANCP	(1 << 5)
#define BMSR_LINK	(1 << 2)
#define STS_LINK	(1 << 0)
#define STS_FDX		(1 << 2)
#define STS_ANCP	(1 << 4)
#define NS_OUI		0x080017u

enum { EE_READY, EE_OPCD0, EE_OPCD1, EE_ADDR0, EE_ADDR5 = EE_ADDR0 + 5, EE_TDATA };

/* ---- the register window, little-endian like the IOP ---- */
static uint32_t off(uint32_t a)
{
	return a & (SMAP_REGS_SZ - 1);
}

static uint8_t *R8(smap_dev *d, uint32_t a)
{
	return &d->regs[off(a)];
}

static uint16_t g16(smap_dev *d, uint32_t a)
{
	uint8_t *p = R8(d, a);

	return (uint16_t)(p[0] | (p[1] << 8));
}

static void s16(smap_dev *d, uint32_t a, uint16_t v)
{
	uint8_t *p = R8(d, a);

	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
}

static uint32_t g32(smap_dev *d, uint32_t a)
{
	return g16(d, a) | ((uint32_t)g16(d, a + 2) << 16);
}

static void s32(smap_dev *d, uint32_t a, uint32_t v)
{
	s16(d, a, (uint16_t)v);
	s16(d, a + 2, (uint16_t)(v >> 16));
}

static uint32_t fifo_u32(const uint8_t *f, uint32_t p)
{
	return f[p] | (f[p + 1] << 8) | (f[p + 2] << 16) | ((uint32_t)f[p + 3] << 24);
}

static void fifo_put32(uint8_t *f, uint32_t p, uint32_t v)
{
	f[p] = (uint8_t)v;
	f[p + 1] = (uint8_t)(v >> 8);
	f[p + 2] = (uint8_t)(v >> 16);
	f[p + 3] = (uint8_t)(v >> 24);
}

/* ---- interrupts: level = cause & mask ---- */
static void irq_update(smap_dev *d)
{
	int lv = (d->irqcause & d->irqmask) != 0;

	if (lv != d->irq_level)
	{
		d->irq_level = lv;
		if (d->host.irq)
			d->host.irq(lv, d->host.arg);
	}
}

static void raise(smap_dev *d, uint16_t cause)
{
	d->irqcause |= cause;
	irq_update(d);
}

/* ---- BDs (8 bytes: ctrl_stat, reserved, length, pointer; LE u16 each) ---- */
static uint32_t bd(uint32_t base, uint32_t i)
{
	return base + 8 * (i & (BD_N - 1));
}

static void phy_reset(smap_dev *d)
{
	memset(d->phyregs, 0, sizeof(d->phyregs));
	d->phyregs[PHY_BMCR] = BMCR_ANEN;
	d->phyregs[PHY_BMSR] = 0x7809;			/* 100TX FD/HD, 10T FD/HD, extended regs */
	d->phyregs[PHY_IDR1] = (uint16_t)(((NS_OUI << 2) >> 8) & 0xffff);
	d->phyregs[PHY_IDR2] = (uint16_t)(((NS_OUI << 10) & 0xfc00) | ((2 << 4) & 0x3f0) | 1);	/* DP83846A rev 1 */
	d->phyregs[PHY_ANAR] = 0x01e1;
	d->phyregs[PHY_ANLPAR] = 0x45e1;		/* partner: 100 FD/HD, 10 FD/HD, ack */
}

void smap_init(smap_dev *d, const uint8_t mac[6], uint8_t *fifos, const smap_host *h)
{
	int i;

	memset(d, 0, sizeof(*d));
	d->rxfifo = fifos;
	d->txfifo = fifos + SMAP_FIFO_SZ;
	memset(fifos, 0, 2 * SMAP_FIFO_SZ);
	if (h)
		d->host = *h;
	d->link = 1;
	/* EEPROM words 0-2: the MAC as the IOP (little-endian) reads it; word 3: their sum */
	for (i = 0; i < 3; i++)
		d->eeprom[i] = (uint16_t)(mac[2 * i] | (mac[2 * i + 1] << 8));
	d->eeprom[3] = (uint16_t)(d->eeprom[0] + d->eeprom[1] + d->eeprom[2]);
	for (i = 0; i < BD_N; i++)
		s16(d, bd(BD_RX_BASE, (uint32_t)i), BD_RX_EMPTY);
	s32(d, SMAP_R_TXFIFO_SIZE, SMAP_FIFO_SZ);
	s32(d, SMAP_R_RXFIFO_SIZE, SMAP_FIFO_SZ);
	phy_reset(d);
}

int smap_owns(uint32_t a)
{
	return (a >= 0x10000000u && a < 0x10000000u + SMAP_REGS_SZ) || (a >= 0x1F801460u && a < 0x1F801480u);
}

/* ---------------------------------------------------------------- SPEED */
static uint16_t speed_read(smap_dev *d, uint32_t a)
{
	uint16_t hard = 0;

	switch (a)
	{
	case SPD_R_20:
		return 1;
	case SPD_R_INTR_STAT:
		return d->irqcause;
	case SPD_R_INTR_MASK:
		return d->irqmask;
	case SPD_R_PIO_DATA:
		if (d->ee_state == EE_TDATA && d->ee_cmd == 2)
		{
			if (d->ee_bit != 0xff)
				hard = (uint16_t)(((d->eeprom[d->ee_addr & 31] << d->ee_bit) & 0x8000) >> 11);
			d->ee_bit++;
			if (d->ee_bit == 16)
			{
				d->ee_addr++;
				d->ee_bit = 0;
			}
		}
		return hard;
	case SPD_R_REV_1:
		return 0;
	case SPD_R_REV_2:
		return 0x11;
	case SPD_R_REV_3:
		return SPD_CAPS_SMAP;		/* no HDD: a game must not try ATA */
	case SPD_R_0e:
		return 0;
	case SPD_R_XFR_CTRL:
		return d->xfr_ctrl;
	case SPD_R_IF_CTRL:
		return d->if_ctrl;
	default:
		d->n_unknown++;
		return g16(d, a);
	}
}

static void speed_write(smap_dev *d, uint32_t a, uint16_t v)
{
	switch (a)
	{
	case SPD_R_20:
		return;
	case SPD_R_INTR_STAT:
		d->irqcause = v;
		irq_update(d);
		return;
	case SPD_R_INTR_MASK:
		d->irqmask = v;
		irq_update(d);
		return;
	case SPD_R_PIO_DIR:
		if ((v & 0xc0) != 0xc0)
			return;
		if ((v & 0x30) == 0x20)
			d->ee_state = EE_READY;
		d->ee_dir = (uint8_t)((v >> 4) & 3);
		return;
	case SPD_R_PIO_DATA:
		if ((v & 0xc0) != 0xc0)
			return;
		switch (d->ee_state)
		{
		case EE_READY:
			d->ee_cmd = 0;
			d->ee_state++;
			break;
		case EE_OPCD0:
			d->ee_cmd = (uint8_t)((v >> 4) & 2);
			d->ee_state++;
			d->ee_bit = 0xff;
			break;
		case EE_OPCD1:
			d->ee_cmd |= (uint8_t)((v >> 5) & 1);
			d->ee_state++;
			break;
		case EE_TDATA:
			break;		/* writes to the EEPROM are not kept (PCSX2 keeps them; no game needs it) */
		default:
			if (d->ee_state >= EE_ADDR0 && d->ee_state <= EE_ADDR5)
			{
				int s = d->ee_state - EE_ADDR0;

				d->ee_addr = (uint8_t)((d->ee_addr & (63 ^ (1 << s))) | ((v >> s) & (0x20 >> s)));
				d->ee_state++;
			}
			break;
		}
		return;
	case SPD_R_DMA_CTRL:
		d->dma_ctrl = v;
		return;
	case SPD_R_XFR_CTRL:
		d->xfr_ctrl = v;
		return;
	case SPD_R_IF_CTRL:
		d->if_ctrl = v;
		return;
	default:
		d->n_unknown++;
		s16(d, a, v);
		return;
	}
}

/* ---------------------------------------------------------------- SMAP */
static void tx_process(smap_dev *d)
{
	uint8_t pkt[1520];
	uint32_t cnt = 0;

	for (;;)
	{
		uint32_t b = bd(BD_TX_BASE, d->txbdi);
		uint16_t cs = g16(d, b), len = g16(d, b + 4), ptr = g16(d, b + 6);

		if (!(cs & BD_TX_READY))
			break;
		if (len <= 1514)
		{
			uint32_t base = (uint32_t)(ptr - 0x1000) & (SMAP_FIFO_SZ - 1);

			/* the adapter-detection frame every SMAP driver sends at init (PCSX2's hack) */
			if (len == 0x5ea && ptr == 0x1000)
			{
				uint32_t i, ok = 1;

				for (i = 0; i < 0x5ea && ok; i += 4)
					ok = fifo_u32(d->txfifo, (base + i) & (SMAP_FIFO_SZ - 1)) == i;
				if (ok)
					raise(d, SMAP_INTR_RXEND | SMAP_INTR_TXDNV);
			}
			if (base + len > SMAP_FIFO_SZ)
			{
				uint32_t was = SMAP_FIFO_SZ - base;

				memcpy(pkt, d->txfifo + base, was);
				memcpy(pkt + was, d->txfifo, len - was);
			}
			else
				memcpy(pkt, d->txfifo + base, len);
			d->n_tx++;
			if (d->host.tx)
				d->host.tx(pkt, len, d->host.arg);
		}
		s16(d, b, (uint16_t)(cs & ~BD_TX_READY));
		d->txbdi = (d->txbdi + 1) & (BD_N - 1);
		(*R8(d, SMAP_R_TXFIFO_FRAME_CNT))--;
		cnt++;
	}
	/* The engine stopped at a BD that is not ready: TXDNV ("descriptor not valid"), always, plus TXEND if
	 * anything went out. NOT PCSX2: it raises TXDNV only when nothing was sent, and says it does not know where
	 * the hardware sets it. ps2sdk smap.c (Sony's design, its header comment) enables TXDNV only after TX_GNP_0
	 * and continues a send that filled the 4 KB FIFO only on TXDNV ("asserted for as long as there is no valid
	 * frame to transmit"); without it, ps2sdk's own driver stalls on the PC until the stack sends again
	 * (hosttest burst check). From the driver's source, not measured on a PS2. */
	raise(d, (uint16_t)((cnt ? SMAP_INTR_TXEND : 0) | SMAP_INTR_TXDNV));
}

static void emac3_write(smap_dev *d, uint32_t a)
{
	uint32_t v = g32(d, a);
	uint32_t value = (v >> 16) | (v << 16);		/* EMAC3 words are stored L/H swapped (PCSX2 wswap) */

	switch (a)
	{
	case SMAP_R_EMAC3_MODE0_L:
		value = (value & ~E3_SOFT_RESET) | E3_TXMAC_IDLE | E3_RXMAC_IDLE;
		s16(d, SMAP_R_EMAC3_STA_CTRL_H, (uint16_t)(g16(d, SMAP_R_EMAC3_STA_CTRL_H) | E3_PHY_OP_COMP));
		break;
	case SMAP_R_EMAC3_TxMODE0_L:
		tx_process(d);
		value &= ~E3_TX_GNP_0;
		break;
	case SMAP_R_EMAC3_STA_CTRL_L:
		if (value & E3_PHY_READ)
		{
			int reg = (int)(value & E3_PHY_REG_MSK);
			uint16_t pv = d->phyregs[reg];

			value |= E3_PHY_OP_COMP;
			if (reg == PHY_BMSR && d->link)
				pv |= BMSR_LINK | BMSR_ANCP;
			if (reg == PHY_STS && d->link)
				pv |= STS_LINK | STS_FDX | STS_ANCP;	/* 100M = bit 1 clear */
			value = (value & 0xffff) | ((uint32_t)pv << 16);
		}
		if (value & E3_PHY_WRITE)
		{
			int reg = (int)(value & E3_PHY_REG_MSK);
			uint16_t pv = (uint16_t)(value >> 16);

			value |= E3_PHY_OP_COMP;
			if (reg == PHY_BMCR)
			{
				if (pv & BMCR_RST)
					phy_reset(d);
				pv = (uint16_t)((pv & ~BMCR_RST) | 1);
			}
			d->phyregs[reg] = pv;
		}
		break;
	default:
		break;
	}
	s32(d, a, (value >> 16) | (value << 16));
}

static uint32_t is_bd(uint32_t a)
{
	return (a >= BD_TX_BASE && a < BD_TX_BASE + BD_SIZE) || (a >= BD_RX_BASE && a < BD_RX_BASE + BD_SIZE);
}

static uint16_t smap_r16(smap_dev *d, uint32_t a)
{
	uint16_t rv = g16(d, a);

	if (is_bd(a) && d->bd_swap)
		return (uint16_t)((rv << 8) | (rv >> 8));
	return rv;
}

static void smap_w8(smap_dev *d, uint32_t a, uint8_t v)
{
	switch (a)
	{
	case SMAP_R_TXFIFO_FRAME_INC:
		(*R8(d, SMAP_R_TXFIFO_FRAME_CNT))++;
		return;
	case SMAP_R_RXFIFO_FRAME_DEC:
		*R8(d, a) = v;
		(*R8(d, SMAP_R_RXFIFO_FRAME_CNT))--;
		return;
	case SMAP_R_TXFIFO_CTRL:
		if (v & SMAP_FIFO_RESET)
		{
			d->txbdi = 0;
			*R8(d, SMAP_R_TXFIFO_FRAME_CNT) = 0;
			s32(d, SMAP_R_TXFIFO_WR_PTR, 0);
			s32(d, SMAP_R_TXFIFO_SIZE, SMAP_FIFO_SZ);
		}
		*R8(d, a) = (uint8_t)(v & ~SMAP_FIFO_RESET);
		return;
	case SMAP_R_RXFIFO_CTRL:
		if (v & SMAP_FIFO_RESET)
		{
			d->rxbdi = 0;
			d->rxfifo_wr_ptr = 0;
			*R8(d, SMAP_R_RXFIFO_FRAME_CNT) = 0;
			s32(d, SMAP_R_RXFIFO_RD_PTR, 0);
			s32(d, SMAP_R_RXFIFO_SIZE, SMAP_FIFO_SZ);
		}
		*R8(d, a) = (uint8_t)(v & ~SMAP_FIFO_RESET);
		return;
	case SMAP_R_BD_MODE:
		d->bd_swap = (uint8_t)(v & 1);
		return;
	default:
		*R8(d, a) = v;
		return;
	}
}

static void smap_w16(smap_dev *d, uint32_t a, uint16_t v)
{
	if (is_bd(a))
	{
		if (d->bd_swap)
			v = (uint16_t)((v >> 8) | (v << 8));
		s16(d, a, v);
		return;
	}
	if (a == SMAP_R_INTR_CLR)
	{
		d->irqcause &= (uint16_t)~v;
		irq_update(d);
		return;
	}
	if (a >= E3(0) && a < E3_END)
	{
		s16(d, a, v);
		if (a & 2)		/* the H half of an EMAC3 register completes it (PCSX2 EMAC3_H_WRITE) */
			emac3_write(d, a - 2);
		return;
	}
	s16(d, a, v);
}

uint32_t smap_read(smap_dev *d, uint32_t a, int w)
{
	if (a >= 0x1F801460u && a < 0x1F801480u)
	{
		/* the expansion bay (CXD9611): REV & 0xf0 = 0x30; the rest keeps what was written (PCSX2) */
		if ((a & ~1u) == DEV9_R_REV)
			return 0x32;
		return d->bay[((a - 0x1F801460u) >> 1) & 15];
	}
	if (a < SMAP(0))
	{
		uint16_t v = speed_read(d, a & ~1u);

		return w == 1 ? (a & 1 ? v >> 8 : v & 0xff) : v;
	}
	if (w == 1)
	{
		if (a == SMAP_R_BD_MODE)
			return d->bd_swap;
		return *R8(d, a);
	}
	if (w == 2)
		return smap_r16(d, a);
	if (a >= E3(0) && a < E3_END)
		return smap_r16(d, a) | ((uint32_t)smap_r16(d, a + 2) << 16);
	if (a == SMAP_R_RXFIFO_DATA)
	{
		uint32_t rd = g32(d, SMAP_R_RXFIFO_RD_PTR) & (SMAP_FIFO_SZ - 1), v = fifo_u32(d->rxfifo, rd);

		s32(d, SMAP_R_RXFIFO_RD_PTR, (rd + 4) & (SMAP_FIFO_SZ - 1));
		return v;
	}
	return g32(d, a);
}

void smap_write(smap_dev *d, uint32_t a, uint32_t v, int w)
{
	if (a >= 0x1F801460u && a < 0x1F801480u)
	{
		d->bay[((a - 0x1F801460u) >> 1) & 15] = (uint16_t)v;	/* power / reset strobes: kept, not acted on */
		return;
	}
	if (a < SMAP(0))
	{
		if (w == 4)
		{
			speed_write(d, a, (uint16_t)v);
			return;
		}
		if (w == 1 && a == SPD_R_INTR_MASK)
		{
			speed_write(d, a, (uint16_t)(v & 0xff));
			return;
		}
		speed_write(d, a & ~1u, (uint16_t)v);
		return;
	}
	if (w == 1)
	{
		smap_w8(d, a, (uint8_t)v);
		return;
	}
	if (w == 2)
	{
		smap_w16(d, a, (uint16_t)v);
		return;
	}
	if (a >= E3(0) && a < E3_END)
	{
		smap_w16(d, a, (uint16_t)v);
		smap_w16(d, a + 2, (uint16_t)(v >> 16));
		return;
	}
	if (a == SMAP_R_TXFIFO_DATA)
	{
		uint32_t wp = g32(d, SMAP_R_TXFIFO_WR_PTR) & (SMAP_FIFO_SZ - 1);

		fifo_put32(d->txfifo, wp, v);
		s32(d, SMAP_R_TXFIFO_WR_PTR, (wp + 4) & (SMAP_FIFO_SZ - 1));
		return;
	}
	s32(d, a, v);
}

void smap_dma_read(smap_dev *d, uint8_t *mem, uint32_t size)
{
	uint32_t rd;

	if (!(*R8(d, SMAP_R_RXFIFO_CTRL) & SMAP_FIFO_DMAEN))
		return;
	rd = g32(d, SMAP_R_RXFIFO_RD_PTR) & (SMAP_FIFO_SZ - 1);
	while (size >= 4)
	{
		fifo_put32(mem, 0, fifo_u32(d->rxfifo, rd));
		mem += 4;
		rd = (rd + 4) & (SMAP_FIFO_SZ - 1);
		size -= 4;
	}
	s32(d, SMAP_R_RXFIFO_RD_PTR, rd);
	*R8(d, SMAP_R_RXFIFO_CTRL) &= (uint8_t)~SMAP_FIFO_DMAEN;
}

void smap_dma_write(smap_dev *d, const uint8_t *mem, uint32_t size)
{
	uint32_t wp;

	if (!(*R8(d, SMAP_R_TXFIFO_CTRL) & SMAP_FIFO_DMAEN))
		return;
	wp = g32(d, SMAP_R_TXFIFO_WR_PTR) & (SMAP_FIFO_SZ - 1);
	while (size >= 4)
	{
		fifo_put32(d->txfifo, wp, fifo_u32(mem, 0));
		mem += 4;
		wp = (wp + 4) & (SMAP_FIFO_SZ - 1);
		size -= 4;
	}
	s32(d, SMAP_R_TXFIFO_WR_PTR, wp);
	*R8(d, SMAP_R_TXFIFO_CTRL) &= (uint8_t)~SMAP_FIFO_DMAEN;
}

int smap_rx(smap_dev *d, const uint8_t *frame, uint32_t len)
{
	uint32_t b = bd(BD_RX_BASE, d->rxbdi), bytes = (len + 3) & ~3u, i, rd, space;
	uint16_t pstart;

	if (len < 14 || len > 1514)
		return 0;
	/* PCSX2 rx_fifo_can_rx: a BD and room in the FIFO */
	if (*R8(d, SMAP_R_RXFIFO_FRAME_CNT) == BD_N)
		goto drop;
	rd = g32(d, SMAP_R_RXFIFO_RD_PTR);
	space = SMAP_FIFO_SZ - ((d->rxfifo_wr_ptr - rd) & (SMAP_FIFO_SZ - 1));
	if (space == 0)
		space = SMAP_FIFO_SZ;
	if (space < 1514)
		goto drop;
	if (!(g16(d, b) & BD_RX_EMPTY))
		goto drop;

	pstart = (uint16_t)(d->rxfifo_wr_ptr & (SMAP_FIFO_SZ - 1));
	for (i = 0; i < bytes; i++)
	{
		d->rxfifo[d->rxfifo_wr_ptr] = i < len ? frame[i] : 0;
		d->rxfifo_wr_ptr = (uint16_t)((d->rxfifo_wr_ptr + 1) & (SMAP_FIFO_SZ - 1));
	}
	d->rxbdi = (d->rxbdi + 1) & (BD_N - 1);
	s16(d, b + 4, (uint16_t)len);
	s16(d, b + 6, (uint16_t)(0x4000 + pstart));
	s16(d, b, (uint16_t)(g16(d, b) & ~BD_RX_EMPTY));
	(*R8(d, SMAP_R_RXFIFO_FRAME_CNT))++;
	d->fire_rx = 1;
	d->n_rx++;
	return 1;
drop:
	d->n_rx_drop++;
	return 0;
}

void smap_tick(smap_dev *d)
{
	if (d->fire_rx)
	{
		d->fire_rx = 0;
		raise(d, SMAP_INTR_RXEND);
	}
}
