/* ne_uhs (usbhs step 2, ne68uhs, 2026-12-18): our own polled EHCI0 host for the game stick (STEP2_DESIGN.md).
 *
 * Ported from our own LR code (no Cobra / GPL source): lr_ehci.c (the ownership guards, port reset, give-back),
 * lr_hc.c (qTD fill, run-and-poll, the bridge's word swap), lr_usb.c (enumeration, swap detection).
 *
 * Facts it rests on:
 *   - netemu runs EHCI1 only; EHCI0 0x60200000 is mapped by netemu's attach and never started (stock ELF 0x6bf70,
 *     0x19c7c: MEASURED). The slim (ne67hcp, 12-18): EHCI0 cmd 00080b00 sts 00001000 intr 0 cfg 0, hcs 00001212 (2 ports,
 *     PPC), the stick on UHC0 root port 0, no hub (MEASURED).
 *   - EHCI0's interrupt is plugged to netemu's one EHCI handler: USBINTR stays 0, everything is polled with a timeout.
 *   - lpar(ea) = ea for 0x800000 <= ea < 0x3200000 (re_notes/netemu_ra_data_rw_lpar_2026-11-30.md): our .bss and XBUF.
 *   - Registers and descriptors are big-endian words; DATA may arrive word-swapped (both seen on UHC1): detected.
 *
 * Memory: the controller's page (QHs, qTDs, setup, a 512-byte small buffer, our state) is XBUF's NE_UHS_BASE page;
 * data goes straight into ne_msc's DMA block (lr_dma, .bss) when the caller's buffer is inside it, else through its
 * data window (lr_fs's read-ahead window is dropped first) or the small buffer. Both are mapped for UHC0's device
 * through our own lv1 region.
 *
 * Threads: take / release / transfers run on the module's thread. ne_uhs_tick runs on netemu's USB threads: register
 * reads plus PORT_OWNER on ports that are not ours, only while ST_RUN; no log, no netemu calls. */
#include "ne.h"
#include "ne_libc.h"
#include "lr.h"
#include "ne_usb.h"
#include "ne_dev9.h"
#include "ne_uhs.h"

s64 ne_hvcall(u64 n, u64 *regs);
void lr_fs_win_drop(void);

#define EA_EHCI0	0x60200000UL

/* EHCI operational registers */
#define USBCMD		0x00
#define USBSTS		0x04
#define USBINTR		0x08
#define CTRLDSSEG	0x10
#define ASYNCLIST	0x18
#define CONFIGFLAG	0x40
#define PORTSC(n)	(0x44 + 4 * (n))
#define INSNREG01	0x84
#define INSNREG03	0x8C

#define CMD_RUN		0x00000001u
#define CMD_RESET	0x00000002u
#define CMD_ASE		0x00000020u
#define CMD_ITC8	0x00080000u
#define STS_HALTED	0x00001000u
#define STS_ASS		0x00008000u
#define STS_HSE		0x00000010u

#define P_CCS		0x00000001u
#define P_PE		0x00000004u
#define P_RESET		0x00000100u
#define P_LINE		0x00000c00u
#define P_LINE_K	0x00000400u
#define P_POWER		0x00001000u
#define P_OWNER		0x00002000u
#define P_RWC		0x0000002au	/* connect, enable, over-current change */

#define T_ACTIVE	0x00000080u
#define T_HALTED	0x00000040u
#define T_ERRBITS	0x00000038u
#define PID_OUT		0u
#define PID_IN		1u
#define PID_SETUP	2u
#define LINK_T		1u
#define LINK_QH		2u

/* the controller's page */
#define Q_HEAD		0
#define Q_CTRL		1
#define Q_IN		2
#define Q_OUT		3
#define OFF_TD		0x100
#define N_TD		6		/* working qTDs; TD(N_TD) is the short-packet terminator */
#define TD_MAX		0x4000u
#define OFF_SETUP	0x200
#define OFF_SMALL	0x240
#define SMALL_SZ	0x200
#define OFF_STATE	0x440
#define OFF_CFG		0xE00		/* the config descriptor while enumerating (SMALL_SZ) */

#define ADDR		1		/* the stick's address on our bus */
#define DMA_REGION	0x20000ULL	/* the lv1 region: data pages at bus +0, the controller's page at +DESC_BUS */
#define DESC_BUS	0x18000ULL
#define DMA_FLAGS	0xe000000000000800ULL	/* netemu's own map flags (0x160fc's callers) */

enum { ST_OFF, ST_TAKING, ST_RUN, ST_GONE };

typedef struct
{
	ne_dev dev;			/* the stick, as ne_msc sees it */
	volatile u32 state;
	u32 bus_id, dev_id, port, nports, swap, mapped, hse;
	u64 bus, data_lpar, data_len, page_lpar;
	u64 tick_tb;
	u32 ticks, handed, ours_lost, xfers, errs, timeouts, bounced, last_tok;
	u32 hold;				/* ports kept on EHCI0 until netemu has seen their devices go (HOLD_MS) */
	u64 cf_tb;				/* when CONFIGFLAG went to 1 */
	int usbd_before, usbd_held, usbd_back;	/* usbd's device count: before CONFIGFLAG, at the hand-back, 1 s later */
	int r_alloc, r_map1, r_map2, r_unmap1, r_unmap2, r_free;
} uhs_state;

typedef char uhs_fits[(OFF_STATE + sizeof(uhs_state) <= OFF_CFG && OFF_CFG + SMALL_SZ <= 0x1000 && NE_UHS_END - NE_UHS_BASE >= 0x1000) ? 1 : -1];
typedef char uhs_aligned[(NE_UHS_BASE & 0xfff) == 0 ? 1 : -1];
#define PAGE	((u8 *)NE_UHS_BASE)
#define S	(*(uhs_state *)(NE_UHS_BASE + OFF_STATE))

u32 ne_uhs_mode;
ne_dev *ne_uhs_dev;

/* ---------------------------------------------------------------- registers */

static u32 rd(u32 off)
{
	u32 v = *(volatile u32 *)(EA_EHCI0 + 0x10 + off);	/* CAPLENGTH 0x10: checked before any op access */

	__asm__ volatile("eieio" : : : "memory");
	return v;
}

static void wr(u32 off, u32 v)
{
	*(volatile u32 *)(EA_EHCI0 + 0x10 + off) = v;
	__asm__ volatile("eieio" : : : "memory");
}

static u32 cap_rd(u32 off)
{
	u32 v = *(volatile u32 *)(EA_EHCI0 + off);

	__asm__ volatile("eieio" : : : "memory");
	return v;
}

static int wait_bits(u32 off, u32 mask, u32 want, u32 ms)
{
	u64 end = lr_tb() + (u64)ms * LR_TB_PER_MS;

	while ((rd(off) & mask) != want)
		if ((s64)(lr_tb() - end) > 0)
			return LR_E_TIMEOUT;
	return 0;
}

static void spin_ms(u32 ms)
{
	u64 end = lr_tb() + (u64)ms * LR_TB_PER_MS;

	while ((s64)(lr_tb() - end) < 0)
		;
}

/* ---------------------------------------------------------------- lv1 */

static s64 hv(u64 n, u64 a0, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5, u64 *out)
{
	u64 r[8] = { a0, a1, a2, a3, a4, a5, 0, 0 };
	s64 st = ne_hvcall(n, r);

	if (out)
		*out = r[1];
	return st;
}

static u64 key(const char *s)
{
	u64 k = 0;
	int i;

	for (i = 0; i < 8; i++)
	{
		k <<= 8;
		if (*s)
			k |= (u8)*s++;
	}
	return k;
}

/* lv1 get_repository_node_value (91), lpar 1 (the PME): the first SB_USB device (type 4) of the SB bus (type 1). Each
 * SB_USB device is one UHC; netemu's attach 0x19c7c walks them in the same order (table entry 0 = UHC0). */
/* The walk of ne_disc.c's find_rom, which works on the slim: no bus "type" node is read (run 2A 12-18 failed on
 * that). The slim's repository as the NE LPAR sees it (bench_logs/ne62_probe7.log, 12-17): bus 0 id 0 (1 dev, type 0),
 * bus 1 id 1 with devices of type 3 4 4 6 (gelic, USB, USB, GPIO), buses 2-3 empty, bus 4 id 4 (storage).
 * UHC0 = the first type-4 device (INFERRED: netemu attaches them in repository order). */
static int find_uhc0(u32 *bus_id, u32 *dev_id)
{
	u64 b, d;

	for (b = 0; b < 10; b++)
	{
		u64 kb = (key("bus") >> 32) + b, id, nd;

		if (hv(91, 1, kb, key("id"), 0, 0, 0, &id) || hv(91, 1, kb, key("num_dev"), 0, 0, 0, &nd))
			continue;
		for (d = 0; d < nd && d < 32; d++)
		{
			u64 t, did;

			if (hv(91, 1, kb, key("dev") + d, key("type"), 0, 0, &t) || t != 4)
				continue;
			if (hv(91, 1, kb, key("dev") + d, key("id"), 0, 0, &did))
				continue;
			*bus_id = (u32)id;
			*dev_id = (u32)did;
			lr_log("uhs: repository: bus %u (index %u) dev %u (index %u) is SB_USB\n", (u32)id, (u32)b, (u32)did, (u32)d);
			return 0;
		}
	}
	return -1;
}

static u64 page_down(u64 a) { return a & ~0xfffULL; }
static u64 page_up(u64 a) { return (a + 0xfff) & ~0xfffULL; }

static int dma_up(void)
{
	u64 bus = 0;

	S.data_lpar = page_down((u64)lr_dma);			/* lpar = ea (module .bss) */
	S.data_len = page_up((u64)lr_dma + LR_DMA_SZ) - S.data_lpar;
	S.page_lpar = (u64)PAGE;
	if (S.data_len > DESC_BUS || S.data_lpar < 0x800000 || (u64)lr_dma + LR_DMA_SZ > 0x3200000)
	{
		lr_log("uhs: data block %lx+%x outside the lpar = ea range\n", (unsigned long)lr_dma, LR_DMA_SZ);
		return LR_E_STATE;
	}
	S.r_alloc = (int)hv(174, S.bus_id, S.dev_id, DMA_REGION, 12, 0, 0, &bus);
	if (S.r_alloc)
		return LR_E_STATE;
	S.bus = bus;
	S.r_map1 = (int)hv(176, S.bus_id, S.dev_id, S.data_lpar, bus, S.data_len, DMA_FLAGS, NULL);
	S.r_map2 = S.r_map1 ? -1 : (int)hv(176, S.bus_id, S.dev_id, S.page_lpar, bus + DESC_BUS, 0x1000, DMA_FLAGS, NULL);
	S.mapped = (S.r_map1 == 0) | ((S.r_map2 == 0) << 1);
	if (S.r_map1 || S.r_map2 || ((bus + DMA_REGION) >> 32))
		return LR_E_STATE;
	return 0;
}

static void dma_down(void)
{
	if (!S.bus)
		return;
	if (S.mapped & 1)
		S.r_unmap1 = (int)hv(177, S.bus_id, S.dev_id, S.bus, S.data_len, 0, 0, NULL);
	if (S.mapped & 2)
		S.r_unmap2 = (int)hv(177, S.bus_id, S.dev_id, S.bus + DESC_BUS, 0x1000, 0, 0, NULL);
	S.r_free = (int)hv(175, S.bus_id, S.dev_id, S.bus, 0, 0, 0, NULL);
	S.mapped = 0;
	S.bus = 0;
}

static u32 bus_of(const void *p)
{
	u64 a = (u64)p;

	if (a >= S.page_lpar && a < S.page_lpar + 0x1000)
		return (u32)(S.bus + DESC_BUS + (a - S.page_lpar));
	return (u32)(S.bus + (a - S.data_lpar));
}

static int in_data(const void *p, u32 n)
{
	u64 a = (u64)p;

	return a >= (u64)lr_dma && a + n <= (u64)lr_dma + LR_DMA_SZ;
}

/* ---------------------------------------------------------------- schedule */

static u32 *QH(int q) { return (u32 *)(PAGE + 0x40 * q); }
static u32 *TD(int i) { return (u32 *)(PAGE + OFF_TD + 0x20 * i); }
static u32 vrd(const u32 *p) { return *(volatile const u32 *)p; }
static void vwr(u32 *p, u32 v) { *(volatile u32 *)p = v; }

static void qh_idle(u32 *h)
{
	int k;

	for (k = 3; k < 12; k++)
		vwr(h + k, 0);
	vwr(h + 4, LINK_T);
	vwr(h + 5, LINK_T);
	__asm__ volatile("sync" : : : "memory");
}

/* QH words: 0 link, 1 characteristics, 2 capabilities, 3 current qTD, 4.. the overlay */
static void qh_set(int q, u32 addr, u32 ep, u32 mps)
{
	u32 *h = QH(q);

	qh_idle(h);
	vwr(h + 1, (mps << 16) | (2u << 12) | (ep << 8) | addr | (q == Q_CTRL ? 0x4000u : 0) | (q == Q_HEAD ? 0x8000u : 0));
	vwr(h + 2, 1u << 30);			/* one transaction per micro-frame */
	__asm__ volatile("sync" : : : "memory");
}

static void ring_build(void)
{
	int q;

	memset(PAGE, 0, OFF_STATE);
	for (q = 0; q < 4; q++)
		vwr(QH(q), bus_of(QH(q == 3 ? 0 : q + 1)) | LINK_QH);
	qh_set(Q_HEAD, 0, 0, 64);
	qh_set(Q_CTRL, 0, 0, 64);
	qh_set(Q_IN, 0, 0, 512);
	qh_set(Q_OUT, 0, 0, 512);
}

static void td_fill(int i, u32 pid, u32 dt, u32 bus, u32 len, int last)
{
	u32 *t = TD(i);
	int k;

	vwr(t + 0, last ? LINK_T : bus_of(TD(i + 1)));
	vwr(t + 1, bus_of(TD(N_TD)));
	vwr(t + 3, bus);
	for (k = 1; k < 5; k++)
		vwr(t + 3 + k, (bus & ~0xfffu) + 0x1000u * (u32)k);
	vwr(t + 2, (dt << 31) | (len << 16) | (3u << 10) | (pid << 8) | T_ACTIVE);
}

/* run TD(0..n-1) on queue head q: 0, LR_E_STALL, LR_E_XACT, LR_E_SHORT (bytes left in a qTD), LR_E_TIMEOUT */
static int run(int q, int n, u32 ms, u32 *left, int cont)
{
	u32 *h = QH(q);
	u64 end;
	int r, i;

	if (vrd(h + 6) & T_HALTED)
		qh_idle(h);
	vwr(TD(N_TD) + 0, LINK_T);
	vwr(TD(N_TD) + 1, LINK_T);
	vwr(TD(N_TD) + 2, 0);
	vwr(h + 5, LINK_T);
	__asm__ volatile("sync" : : : "memory");
	vwr(h + 4, bus_of(TD(0)));
	__asm__ volatile("sync" : : : "memory");
	S.xfers++;
	*left = 0;
	end = lr_tb() + (u64)ms * LR_TB_PER_MS;
	for (;;)
	{
		r = 1;
		for (i = 0; i < n; i++)
		{
			u32 t = vrd(TD(i) + 2);

			if (t & T_HALTED)
			{
				S.last_tok = t;
				r = (t & T_ERRBITS) ? LR_E_XACT : LR_E_STALL;
				break;
			}
			if (t & T_ACTIVE)
				break;
			if (((t >> 16) & 0x7fff) && !cont)
			{
				r = LR_E_SHORT;
				break;
			}
			if (i == n - 1)
			{
				r = 0;
				break;
			}
		}
		if (r <= 0)
			break;
		if (rd(USBSTS) & STS_HSE)
		{
			S.hse = 1;
			r = LR_E_XACT;
			break;
		}
		if ((s64)(lr_tb() - end) > 0)
		{
			r = LR_E_TIMEOUT;
			break;
		}
	}
	for (i = 0; i < n; i++)
		*left += (vrd(TD(i) + 2) >> 16) & 0x7fff;
	if (r < 0)
		S.errs++;
	if (r == LR_E_STALL || r == LR_E_XACT)
		qh_idle(h);
	else if (r == LR_E_TIMEOUT)
		S.timeouts++;
	/* a transfer that never ended, or a host system error: the bus is not usable. The stick goes back to OHCI0 at the
	 * next call (from the read path's own recovery), where the 1.1 path picks it up again. */
	if ((r == LR_E_TIMEOUT || S.hse) && S.state == ST_RUN)
		S.state = ST_GONE;
	return r;
}

static void swap_words(u8 *p, u32 len)
{
	u32 *w = (u32 *)p, n = (len + 3) >> 2;

	while (n--)
	{
		u32 v = *w;

		*w++ = (v >> 24) | ((v >> 8) & 0xff00) | ((v << 8) & 0xff0000) | (v << 24);
	}
}

/* ---------------------------------------------------------------- transfers */

static int ctrl_raw(u8 rt, u8 req, u16 val, u16 idx, void *buf, u16 len, int *count)
{
	u8 *s = PAGE + OFF_SETUP, *d = PAGE + OFF_SMALL;
	int in = rt & 0x80, n = 0, r;
	u32 left;

	if (count)
		*count = 0;
	if (len > SMALL_SZ)
		return LR_E_STATE;
	s[0] = rt;
	s[1] = req;
	s[2] = (u8)val;
	s[3] = (u8)(val >> 8);
	s[4] = (u8)idx;
	s[5] = (u8)(idx >> 8);
	s[6] = (u8)len;
	s[7] = (u8)(len >> 8);
	memset(d, 0, (len + 3u) & ~3u);
	if (len && !in)
		memcpy(d, buf, len);
	if (S.swap)
	{
		swap_words(s, 8);
		if (len && !in)
			swap_words(d, len);
	}
	td_fill(n++, PID_SETUP, 0, bus_of(s), 8, 0);
	if (len)
	{
		td_fill(n++, in ? PID_IN : PID_OUT, 1, bus_of(d), len, 0);
		vwr(TD(1) + 1, bus_of(TD(2)));	/* a short IN data stage goes on to the status stage */
	}
	td_fill(n++, (len && in) ? PID_OUT : PID_IN, 1, 0, 0, 1);
	r = run(Q_CTRL, n, 1000, &left, 1);
	if (r == 0 && len && in)
	{
		u32 got = len - (left > len ? len : left);

		if (S.swap)
			swap_words(d, len);
		memcpy(buf, d, got);
		if (count)
			*count = (int)got;
	}
	else if (r == 0 && count)
		*count = len;
	return r;
}

int ne_uhs_ctrl(u8 rt, u8 req, u16 val, u16 idx, void *buf, u16 len, int *count)
{
	int r;

	if (S.state == ST_GONE)
		ne_uhs_release("the stick is gone");
	if (S.state != ST_RUN)
		return LR_E_NODEV;
	r = ctrl_raw(rt, req, val, idx, buf, len, count);
	if (r == 0 && rt == 0x02 && req == 1 && val == 0)	/* CLEAR_FEATURE(ENDPOINT_HALT): the toggle starts at 0 again */
		qh_idle(QH((idx & 0x80) ? Q_IN : Q_OUT));
	return r == LR_E_STALL ? LR_E_XACT : r;
}

/* one bulk transfer of len (<= 64 KB) bytes, at buf (in the data block) or through a mapped bounce */
int ne_uhs_bulk(int in, void *buf, int len, int *count)
{
	u8 *p = buf;
	u32 pid = in ? PID_IN : PID_OUT, done = 0, left;
	int n = 0, r, q = in ? Q_IN : Q_OUT;

	if (count)
		*count = 0;
	if (S.state == ST_GONE)
		ne_uhs_release("the stick is gone");
	if (S.state != ST_RUN)
		return LR_E_NODEV;
	if (len <= 0 || len > NE_BULK_MAX)
		return LR_E_STATE;
	if (!in_data(buf, (u32)len) || ((u64)buf & 3))
	{
		S.bounced++;
		if ((u32)len <= SMALL_SZ)
			p = PAGE + OFF_SMALL;
		else
		{
			lr_fs_win_drop();		/* the read-ahead window is the bounce now */
			p = lr_dma + LR_OFF_DATA;
		}
		if (!in)
			memcpy(p, buf, len);
	}
	if (S.swap && !in)
		swap_words(p, (u32)len);
	while (done < (u32)len)
	{
		u32 chunk = (u32)len - done;

		if (chunk > TD_MAX)
			chunk = TD_MAX;
		td_fill(n++, pid, 0, bus_of(p + done), chunk, done + chunk == (u32)len);
		done += chunk;
	}
	r = run(q, n, 3000, &left, 0);
	if (r == LR_E_SHORT && in)
		r = 0;
	if (S.swap && (!in || r == 0))
		swap_words(p, (u32)len);
	if (r == 0)
	{
		u32 got = (u32)len - (left > (u32)len ? (u32)len : left);

		if (in && p != buf)
			memcpy(buf, p, got);
		if (count)
			*count = (int)got;
	}
	return r == LR_E_STALL ? LR_E_XACT : r;
}

/* ---------------------------------------------------------------- ports */

/* 12-19 slim run 2B: a device that was on OHCI0 before CONFIGFLAG 1 and handed straight back (PORT_OWNER within ~0.3 s)
 * was never detached by netemu: usbd kept it, and its transfers failed from then on (a hub with a DS4, a DS3 and a
 * headset; headset packets bad 38694 of 40184) until it was replugged. So such a port stays EHCI0's for HOLD_MS: OHCI0
 * sees it empty, netemu detaches its devices, and the hand-back is a fresh plug (as the replugs on the slim were).
 * HOLD_MS is INFERRED (netemu noticed real unplugs within one 5 s status line); the log line shows usbd's count. */
#define HOLD_MS		2000

static u32 port_get(u32 n) { return rd(PORTSC(n)); }

/* 1 = enabled after reset (high speed) */
static int port_reset(u32 n)
{
	u32 v = port_get(n);
	int i;

	wr(PORTSC(n), (v & ~(P_RWC | P_PE)) | P_RESET);
	lr_mdelay(50);
	v = port_get(n);
	wr(PORTSC(n), v & ~(P_RWC | P_RESET));
	for (i = 0; i < 20 && (port_get(n) & P_RESET); i++)
		spin_ms(1);
	spin_ms(2);
	v = port_get(n);
	return (v & (P_CCS | P_PE | P_RESET)) == (P_CCS | P_PE);
}

/* the device on a freshly reset port, at address 0: 1 = it is `stick`, now at ADDR and the S.dev fields set */
static int enumerate(u16 vid, u16 pid)
{
	u8 d[64], *cfgbuf = PAGE + OFF_CFG;
	int r = -1, cnt = 0, t, total, i;
	u8 ep_in = 0, ep_out = 0, iface = 0, sub = 0;
	u16 mps_in = 0, mps_out = 0;

	qh_set(Q_CTRL, 0, 0, 64);
	for (t = 0; t < 2; t++)
	{
		S.swap = (u32)!(t & 1);		/* the swapped bridge first, as lr_usb.c */
		memset(d, 0, 8);
		r = ctrl_raw(0x80, 6, 0x0100, 0, d, 8, &cnt);
		if (r == 0 && d[0] == 18 && d[1] == 1)
			break;
		qh_idle(QH(Q_CTRL));
	}
	lr_log("uhs: descriptor at address 0: swap %u -> %d (%02x %02x %02x %02x)\n", S.swap, r, d[0], d[1], d[2], d[3]);
	if (t == 2)
		return 0;
	r = ctrl_raw(0x00, 5, ADDR, 0, NULL, 0, NULL);
	if (r)
		return 0;
	spin_ms(10);
	qh_set(Q_CTRL, ADDR, 0, d[7] ? d[7] : 64);
	r = ctrl_raw(0x80, 6, 0x0100, 0, d, 18, &cnt);
	if (r || cnt < 18)
		return 0;
	S.dev.vid = (u16)(d[8] | (d[9] << 8));
	S.dev.pid = (u16)(d[10] | (d[11] << 8));
	S.dev.bcd_usb = (u16)(d[2] | (d[3] << 8));
	lr_log("uhs: port %u device %04x:%04x usb %x\n", S.port, S.dev.vid, S.dev.pid, S.dev.bcd_usb);
	if (S.dev.vid != vid || S.dev.pid != pid)
		return 0;
	r = ctrl_raw(0x80, 6, 0x0200, 0, cfgbuf, 9, &cnt);
	total = (r == 0 && cnt == 9) ? (cfgbuf[2] | (cfgbuf[3] << 8)) : 0;
	if (total < 9 || total > SMALL_SZ)
		return 0;
	r = ctrl_raw(0x80, 6, 0x0200, 0, cfgbuf, (u16)total, &cnt);
	if (r || cnt != total)
		return 0;
	for (i = 0; i + 2 <= total && cfgbuf[i] >= 2; i += cfgbuf[i])
	{
		const u8 *x = cfgbuf + i;

		if (x[1] == 4 && x[0] >= 9)
		{
			if (ep_in && ep_out)
				break;		/* the first bulk-only interface wins */
			iface = x[2];
			sub = x[6];
			ep_in = ep_out = 0;
			if (x[5] != 8 || x[7] != 0x50)
				iface = 0xff;
		}
		else if (x[1] == 5 && x[0] >= 7 && iface != 0xff && (x[3] & 3) == 2)
		{
			u16 mps = (u16)(x[4] | (x[5] << 8));

			if (x[2] & 0x80)
				ep_in = x[2], mps_in = mps;
			else
				ep_out = x[2], mps_out = mps;
		}
	}
	if (!ep_in || !ep_out || iface == 0xff)
		return 0;
	S.dev.cfg = cfgbuf[5];
	S.dev.iface = iface;
	S.dev.subclass = sub;
	S.dev.ep_in = ep_in;
	S.dev.ep_out = ep_out;
	S.dev.mps_in = mps_in;
	S.dev.mps_out = mps_out;
	qh_set(Q_IN, ADDR, ep_in & 0xf, mps_in);
	qh_set(Q_OUT, ADDR, ep_out & 0xf, mps_out);
	return 1;
}

/* ---------------------------------------------------------------- take / release */

static int guards(void)
{
	u32 c0 = cap_rd(0), hcs = cap_rd(4), cmd, sts, cfg;

	if ((c0 & 0xff) != 0x10)
	{
		lr_log("uhs: EHCI0 CAPLENGTH %x, not 0x10: untouched\n", c0 & 0xff);
		return LR_E_STATE;
	}
	cmd = rd(USBCMD);
	sts = rd(USBSTS);
	cfg = rd(CONFIGFLAG);
	S.nports = hcs & 0xf;
	if (S.nports > 4)
		S.nports = 4;
	lr_log("uhs: EHCI0 cap %08x hcs %08x cmd %08x sts %08x cfg %08x\n", c0, hcs, cmd, sts, cfg);
	if (!(sts & STS_HALTED) || (cmd & CMD_RUN) || (cfg & 1) || !S.nports)
	{
		lr_log("uhs: EHCI0 is not idle (somebody owns it): untouched\n");
		return LR_E_STATE;
	}
	return 0;
}

static int dma_prepare(void)
{
	if (find_uhc0(&S.bus_id, &S.dev_id))
	{
		lr_log("uhs: no SB_USB device in the repository\n");
		return LR_E_STATE;
	}
	if (dma_up())
	{
		lr_log("uhs: DMA bus %x dev %x: alloc %d map %d/%d bus %lx: no DMA\n", S.bus_id, S.dev_id, S.r_alloc, S.r_map1,
			S.r_map2, (unsigned long)S.bus);
		dma_down();
		return LR_E_STATE;
	}
	lr_log("uhs: DMA bus %x dev %x region %lx: data %lx+%lx page %lx\n", S.bus_id, S.dev_id, (unsigned long)S.bus,
		(unsigned long)S.data_lpar, (unsigned long)S.data_len, (unsigned long)S.page_lpar);
	return 0;
}

int ne_uhs_stage_a(void)
{
	int r;

	memset(&S, 0, sizeof(S));
	r = dma_prepare();
	dma_down();
	lr_log("uhs: stage A %s (alloc %d map %d/%d unmap %d/%d free %d)\n", r ? "FAIL" : "ok", S.r_alloc, S.r_map1, S.r_map2,
		S.r_unmap1, S.r_unmap2, S.r_free);
	return r;
}

void ne_uhs_release(const char *why)
{
	u32 st = S.state;

	if (st == ST_OFF)
		return;
	S.state = ST_OFF;
	ne_uhs_dev = NULL;
	S.dev.alive = 0;
	(void)st;
	wr(USBCMD, rd(USBCMD) & ~(CMD_RUN | CMD_ASE));
	wait_bits(USBSTS, STS_HALTED, STS_HALTED, 20);
	if (S.cf_tb)
	{
		u64 t = lr_tb() - S.cf_tb;	/* every device that left OHCI0 at CONFIGFLAG 1 must be seen gone first */

		if (t < HOLD_MS * LR_TB_PER_MS)
			lr_mdelay((u32)((HOLD_MS * LR_TB_PER_MS - t) / LR_TB_PER_MS) + 1);
	}
	wr(CONFIGFLAG, 0);			/* every UHC0 port back to OHCI0 */
	dma_down();
	lr_log("uhs: released (%s): cmd %08x sts %08x cfg %08x, unmap %d/%d free %d\n", why, rd(USBCMD), rd(USBSTS),
		rd(CONFIGFLAG), S.r_unmap1, S.r_unmap2, S.r_free);
}

int ne_uhs_take(const ne_dev *stick)
{
	u32 n, v;
	int found = 0;
	u16 vid = stick->vid, pid = stick->pid;	/* OHCI0's detach clears the 1.1 record */
	u64 end;

	memset(&S, 0, sizeof(S));
	if (guards() || dma_prepare())
		return LR_E_STATE;
	S.state = ST_TAKING;

	wr(USBCMD, CMD_RESET);
	if (wait_bits(USBCMD, CMD_RESET, 0, 250))
	{
		ne_uhs_release("HCRESET did not end");
		return LR_E_STATE;
	}
	wr(INSNREG01, 0x01000020);		/* the PS3 EHCI erratum settings HCRESET puts back (throughput only) */
	wr(INSNREG03, 1);
	wr(USBINTR, 0);
	wr(CTRLDSSEG, 0);
	ring_build();
	wr(ASYNCLIST, bus_of(QH(Q_HEAD)));
	wr(USBCMD, CMD_ITC8 | CMD_ASE | CMD_RUN);
	if (wait_bits(USBSTS, STS_HALTED | STS_ASS, STS_ASS, 20))
	{
		ne_uhs_release("did not start");
		return LR_E_STATE;
	}
	S.usbd_before = ne_usb_dev_count();
	wr(CONFIGFLAG, 1);			/* every UHC0 port is EHCI0's now: OHCI0 sees them all go */
	S.cf_tb = lr_tb();
	spin_ms(5);
	for (n = 0; n < S.nports; n++)
	{
		v = port_get(n);
		if (!(v & P_POWER))
			wr(PORTSC(n), (v & ~(P_RWC | P_PE)) | P_POWER);
	}
	end = lr_tb() + 1500 * LR_TB_PER_MS;	/* power good + the device's connect */
	for (;;)
	{
		for (n = 0; n < S.nports && !(port_get(n) & P_CCS); n++)
			;
		if (n < S.nports || (s64)(lr_tb() - end) > 0)
			break;
		lr_mdelay(10);
	}
	lr_mdelay(100);				/* connect debounce (USB 2.0 7.1.7.3) */

	for (n = 0; n < S.nports; n++)
	{
		v = port_get(n);
		lr_log("uhs: port %u %08x\n", n, v);
		if (!(v & P_CCS))
			continue;
		if ((v & P_LINE) == P_LINE_K || found)
		{
			S.hold |= 1u << n;	/* low speed, or a second device: OHCI0's after HOLD_MS */
			continue;
		}
		if (!port_reset(n))
		{
			S.hold |= 1u << n;	/* full speed: OHCI0's after HOLD_MS */
			continue;
		}
		S.port = n;
		if (enumerate(vid, pid))
			found = 1;
		else
		{
			wr(PORTSC(n), port_get(n) & ~(P_RWC | P_PE));
			S.hold |= 1u << n;	/* high speed, not the stick: 1.1 on OHCI0 after HOLD_MS (Bananafuzzbuddy's rule) */
		}
	}
	if (!found)
	{
		ne_uhs_release("the stick was not found on EHCI0");
		return LR_E_NODEV;
	}
	S.dev.dev = 0x20000 | ADDR;		/* "bus 2": in logs only */
	S.dev.used = 1;
	S.dev.alive = 1;
	S.dev.configured = 0;
	S.dev.seq = 0;
	ne_uhs_dev = &S.dev;
	S.tick_tb = lr_tb();
	__asm__ volatile("sync" : : : "memory");
	S.state = ST_RUN;
	lr_log("uhs: the stick %04x:%04x is ours on EHCI0 port %u (swap %u, mps %u/%u), held %x, usbd %d -> %d\n", S.dev.vid,
		S.dev.pid, S.port, S.swap, S.dev.mps_in, S.dev.mps_out, S.hold, S.usbd_before, ne_usb_dev_count());
	return 0;
}

/* ---------------------------------------------------------------- the watcher (netemu's USB threads) */

void ne_uhs_tick(void)
{
	u64 now;
	u32 n, v;

	if (S.state != ST_RUN || ne_uhs_mode < 2)
		return;
	now = lr_tb();
	if (now - S.tick_tb < 4 * LR_TB_PER_MS)
		return;
	S.tick_tb = now;
	S.ticks++;
	for (n = 0; n < S.nports; n++)
	{
		v = port_get(n);
		if (n == S.port)
		{
			if ((v & (P_CCS | P_PE)) != (P_CCS | P_PE))
			{
				S.ours_lost++;
				S.dev.alive = 0;	/* the read path sees LR_E_NODEV and releases from its own thread */
				S.state = ST_GONE;
			}
			continue;
		}
		if (S.hold & (1u << n))
		{
			if (now - S.cf_tb < HOLD_MS * LR_TB_PER_MS)
				continue;
			S.hold &= ~(1u << n);
			S.usbd_held = ne_usb_dev_count();
		}
		if ((v & P_CCS) && !(v & P_OWNER))
		{
			wr(PORTSC(n), (v & ~(P_RWC | P_PE)) | P_OWNER);
			S.handed++;
		}
	}
}

void ne_uhs_log(void)
{
	lr_log("uhs: state %u port %u xfers %u errs %u timeouts %u bounced %u ticks %u handed %u held %x lost %u hse %u tok %08x "
		"usbd %d/%d/%d\n", S.state, S.port, S.xfers, S.errs, S.timeouts, S.bounced, S.ticks, S.handed, S.hold, S.ours_lost,
		S.hse, S.last_tok, S.usbd_before, S.usbd_held, ne_usb_dev_count());
}
