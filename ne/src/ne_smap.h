/* NE virtual PS2 network adapter (expansion-bay SCPH-10350: DEV9 bay + SPEED + SMAP + DP83846A PHY).
 * A C port of PCSX2's DEV9 SPEED/SMAP register logic (pcsx2/DEV9/DEV9.cpp, smap.cpp; GPL-3.0+),
 * register map from ps2sdk common/include/smapregs.h + speedregs.h. Standalone: no netemu calls,
 * so the same file builds into the NE module and natively on the PC for its tests.
 *
 * Addresses are IOP physical: SPEED/SMAP 0x10000000..0x1000FFFF, the bay's own 0x1F80146x. */
#ifndef PRISM_NE_SMAP_H
#define PRISM_NE_SMAP_H

#include <stdint.h>

typedef struct
{
	/* backend: a frame the PS2 sends (Ethernet, no FCS) */
	void (*tx)(const uint8_t *frame, uint32_t len, void *arg);
	void *arg;
	/* the DEV9 interrupt line changed (level: cause & mask != 0) */
	void (*irq)(int level, void *arg);
} smap_host;

#define SMAP_FIFO_SZ	16384
#define SMAP_REGS_SZ	0x4000		/* 0x10000000..0x10003FFF: SPEED, SMAP, EMAC3, the BD tables */

typedef struct
{
	uint8_t regs[SMAP_REGS_SZ];	/* little-endian, as the IOP sees them */
	uint8_t *rxfifo, *txfifo;	/* SMAP_FIFO_SZ each, given by the caller */
	uint16_t eeprom[32];
	uint16_t bay[16];		/* 0x1F801460..0x1F80147F, as written */
	uint16_t phyregs[32];
	uint16_t irqcause, irqmask, dma_ctrl, xfr_ctrl, if_ctrl;
	uint16_t rxfifo_wr_ptr;
	uint32_t rxbdi, txbdi;
	uint8_t bd_swap, link, fire_rx;
	uint8_t ee_state, ee_cmd, ee_addr, ee_bit, ee_dir;
	int irq_level;
	smap_host host;
	uint32_t n_tx, n_rx, n_rx_drop, n_unknown;
} smap_dev;

void     smap_init(smap_dev *d, const uint8_t mac[6], uint8_t *fifos /* 2 * SMAP_FIFO_SZ */, const smap_host *h);
int      smap_owns(uint32_t addr);			/* 1 = an address this model answers */
uint32_t smap_read(smap_dev *d, uint32_t addr, int width);	/* width 1, 2 or 4 bytes */
void     smap_write(smap_dev *d, uint32_t addr, uint32_t val, int width);
void     smap_dma_read(smap_dev *d, uint8_t *iop_mem, uint32_t size);	/* DMA ch8, SMAP -> IOP (RX FIFO) */
void     smap_dma_write(smap_dev *d, const uint8_t *iop_mem, uint32_t size);	/* DMA ch8, IOP -> SMAP (TX FIFO) */
int      smap_rx(smap_dev *d, const uint8_t *frame, uint32_t len);	/* the LAN delivers: 1 = taken */
void     smap_tick(smap_dev *d);			/* deferred RXEND (PCSX2's smap_async) */

#endif
