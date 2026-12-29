/* NE DEV9 frontend (NO-G1b, 11-30 night): netemu's PS2 side sees ne_smap as its network adapter.
 *
 * Route (lr-f7, lr/re_notes/netemu_dev9_route_2026-11-30.md; static, stock e92af025): the IOP SPU stops with code
 * 1 (read) / 2 (write) for device registers, and netemu's SPE class-2 interrupt handler 0x114868 calls the descriptor
 * in slot 0xb241c0 (boot: 0x720db8 -> 0x11f18c) as handler(LS_EA, code); non-zero = resume. The request is the u64 at
 * LS+0x2C090 (lo32 IOP address, hi32 size code: (hi & 3) + 1 bytes); write data = hi32 of the u64 at LS+0x2C098; a
 * read stores its u32 at LS+0x2C098. Stock answers DEV9 (0x1F801460..7F) and SPEED/SMAP (0x10000000..0x10003FFE)
 * with 0 and drops writes: the "no network adaptor found". We swap the slot for our wrapper, serve those two ranges
 * from ne_smap and chain every other address to netemu's own handler.
 * IOP interrupt line 13 = a store of 1 << 13 to SPE0 Signal Notification 1 (LS_EA + 0x5400C), as 0x11e964 does.
 *
 * The wrapper runs in netemu's external-interrupt context: no usleep, UFS, log flush or gelic call there. A frame the
 * PS2 sends is queued and leaves from ne_dev9_poll(), which also feeds received frames in. The shared smap state is
 * touched by the poll with external interrupts off (MSR[EE] = 0), so the wrapper can never interrupt it half-way.
 * Big buffers live in [NE_XBUF_BASE, NE_XBUF_END): netemu's boot clear (patched to end there) zeroes it every boot,
 * and install refuses if anything has written it since (it would not be ours).
 * The poll context is netemu's timer 13 (API 0x111bfc(id, deadline_tb, cb_desc, arg); asserts unless called on hardware
 * thread 0; callbacks run in decrementer-interrupt context; lr-f7). The wrapper arms it the first time it runs on
 * thread 0; the callback re-arms itself. The wrapper and the timer may run on different hardware threads, so the smap
 * state is under a spinlock; every holder runs with MSR[EE] = 0, so a holder is never interrupted on its own thread.
 * ne16: per-game EE patches moved to a FILE (ne_cht.c); the timer only sends their counters ("cht live:").
 * DMA channel 8 (`dma=1`; MGO's SMAP.IRX imports dev9DmaTransfer): netemu's IOP DMA events reach the descriptor in slot
 * 0xb241b8 (boot 0x720d58 -> 0x11f050) as (LS_EA, phase << 8 | ch), in the same SPE interrupt; the return is ignored.
 * ch8's registers are little-endian in LS: MADR 0x28610, BCR 0x28614, CHCR 0x28618. 0x11e6dc(ch, buf, size) POSTS a
 * transfer the SPU then does between IOP RAM (MADR) and buf; 0x11e3ec(ch) acks at phase 2. Following SIO2 (lr-f7,
 * note section 6): to the device (CHCR bit 0 = 1): phase 0 posts, phase 1 = the data is in buf -> smap_dma_write;
 * from the device: fill buf from smap_dma_read, then post at phase 0.
 * The buffers (ne9, 12-01): netemu's OWN ch8 user is its PS2-HDD path (0x12bc6c: 0x11e6dc(8, ...)), with the boot area
 * SB_IOP_HDD (128 KB, 0x19a5c at 0x12c0e4): the HDD object 0x241c850 holds its alias at +3008 (IOP -> device half) and
 * +3016 (device -> IOP half, alias + 0x10000). The PPU uses the alias too (SIO2 does), but only WITHIN the area's size:
 * ne8 hung the console reading SB_SIO2's alias + 0x10000 (that area is 16 KB). Our SPEED caps say "no ATA", so the
 * HDD path stays idle (lr-f7, inferred). Whether the SPU follows CHCR's direction for ch8 is a console question
 * (netemu's HDD path suggests the engine is real). Other channels chain to netemu unchanged. */
#include "ne.h"
#include "ne_libc.h"
#include "ne_smap.h"
#include "ne_net.h"
#include "ne_wl.h"
#include "ne_dev9.h"
#include "ne_stop.h"
#include "ne_usbh.h"
#include "ne_cht.h"
#include "ne_entry.h"
#include "lr.h"
#include "ne_tcp.h"
#include "ne_dnsr.h"

#define SLOT_STOP	0xB241C0ULL
#define LS_REQ		0x2C090ULL
#define LS_DATA		0x2C098ULL
#define SPE0_SNR1	0x4005400CULL		/* LS_EA 0x40000000 + 0x5400C */
#define IRQ_DEV9	(1u << 13)

#define TIMER_SET	0x111BFCULL		/* (id, deadline_tb, cb_desc, arg) */
#define TIMER_ID	13			/* no static user (lr-f7) */
#define POLL_TB		(2 * LR_TB_PER_MS)
/* 12-01 console (ne13, mgo=1): reading the EE RAM backing at EA 0x1_0000_0000 from the timer HUNG netemu before USB
 * bring-up. netemu's own EE patch applier (0x122a4c, CONFIG 0x0A) reads and writes EE memory at EA 0x2_0000_0000 + addr,
 * which its DSI handler maps on demand (the DAR >> 32 == 2 case; lr-f7), from a thread context. Do the same. */
#define EE_RAM		0x200000000ULL		/* the EE's address space as netemu's JIT sees it, little-endian */

#define SLOT_MBOX	0xB241B8ULL
#define MBOX_BOOT	0x720D58ULL		/* {0x11f050, toc 0x751280} */
#define DMA_POST	0x11E6DCULL		/* (ch, buf, size) */
#define DMA_DONE	0x11E3ECULL		/* (ch) */
#define CH8_BCR		0x28614ULL
#define CH8_CHCR	0x28618ULL
#define HDD_OBJ		0x241C850ULL		/* netemu's PS2-HDD object: +3008 / +3016 = SB_IOP_HDD's halves */
#define DMA_MAX		0x10000u		/* one half of SB_IOP_HDD */

#define TXQ_N		8
#define FRAME_MAX	1536

typedef struct
{
	smap_dev sd;
	u8 fifos[2 * SMAP_FIFO_SZ];
	u8 txq[TXQ_N][FRAME_MAX];
	u16 txlen[TXQ_N];
	u8 rx[FRAME_MAX + 64];
	u8 tag[FRAME_MAX + 8];
	char live[160];
} xbuf;

static xbuf *X;
typedef char xbuf_ends_below_the_usb_state[(sizeof(xbuf) <= NE_DNSR_BASE - NE_XBUF_BASE) ? 1 : -1];	/* L2: below ne_dnsr's state */
static volatile u32 txq_w, txq_r;
static u8 mac[6];
static volatile int lk, armed;
ne_dev9_stats ne_dev9;

static const ne_fdesc d_timer = { TIMER_SET, NE_TOC };
static const ne_fdesc d_post = { DMA_POST, NE_TOC };
static const ne_fdesc d_done = { DMA_DONE, NE_TOC };
static u64 orig_mbox, dma_to, dma_from;	/* SB_IOP_HDD's halves (aliases: the PPU's and the SPU's address) */
static u32 ch8_size, ch8_to_dev, ch8_fed;
int ne_dev9_dma, ne_dev9_live;

static u64 ee_off(void);
static void ee_restore(u64 msr);

static u64 cur_slot_mbox(void)
{
	return *(volatile u64 *)SLOT_MBOX;
}

static u64 lock(void)
{
	u64 msr = ee_off();

	while (__sync_lock_test_and_set(&lk, 1))
		;
	return msr;
}

static void unlock(u64 msr)
{
	__sync_lock_release(&lk);
	ee_restore(msr);
}

static int on_thread0(void)
{
	u64 c;

	__asm__ volatile("mfspr %0,136" : "=r"(c));
	return ((c >> 30) & 1) == 0;		/* netemu's own test, 0x111c2c: mfctrl; rldicl 34,63 */
}

static void arm(void)
{
	((int (*)(u64, u64, const void *, u64))(void *)&d_timer)(TIMER_ID, lr_tb() + POLL_TB,
		(const void *)ne_dev9_timer, 0);
}

typedef u64 (*f_stop)(u64 ls, u64 code);

static void d9_tx(const uint8_t *frame, uint32_t len, void *arg)
{
	u32 w = txq_w;

	(void)arg;
	if (w - txq_r >= TXQ_N || len > FRAME_MAX)
	{
		ne_dev9.tx_drop++;
		return;
	}
	memcpy(X->txq[w % TXQ_N], frame, len);
	ne_dnsr_tx(X->txq[w % TXQ_N], len);	/* L2: the queued copy, under d9_stop's lock */
	X->txlen[w % TXQ_N] = (u16)len;
	__asm__ volatile("lwsync" ::: "memory");
	txq_w = w + 1;
}

static void d9_irq(int level, void *arg)
{
	(void)arg;
	if (level)
	{
		*(volatile u32 *)SPE0_SNR1 = IRQ_DEV9;
		ne_dev9.irqs++;
	}
}

/* 12-04 (PLAN_USB_hs1 Task 6): the slot and the request decode moved to ne_stop.c; this is the DEV9 / SPEED / SMAP
 * handler it calls, unchanged in what it serves and counts */
static int d9_stop(u32 addr, int code, int w, u32 wdata, u32 *rdata)
{
	u64 msr;

	if (!smap_owns(addr))
		return 0;
	msr = lock();
	if (code == 1)
	{
		*rdata = smap_read(&X->sd, addr, w);
		ne_dev9.reads++;
		ne_dev9.last_rd = addr;
	}
	else
	{
		smap_write(&X->sd, addr, wdata, w);
		ne_dev9.writes++;
	}
	if (!ne_dev9.first_addr)
		ne_dev9.first_addr = addr | ((u32)code << 30 & 0x80000000u);
	unlock(msr);
	if (!on_thread0())
		ne_dev9.stop_thr1++;	/* 12-01 console (ne9): the stop always came on thread 1, so it never armed */
	else if (!armed)
	{
		armed = 1;
		arm();
	}
	return 1;
}

static u32 ls32(u64 ea)
{
	u32 v;

	__asm__ volatile("lwbrx %0,0,%1" : "=r"(v) : "r"(ea));
	return v;
}

u64 ne_dev9_mbox(u64 ls, u64 value)
{
	u32 phase = (u32)(value >> 8) & 0xff;
	u64 msr;

	if ((value & 0xff) != 8 || !dma_to)
		return ((f_stop)(void *)orig_mbox)(ls, value);
	if (phase < 3)
		ne_dev9.ph[phase]++;
	if (phase == 0)
	{
		u32 bcr = ls32(ls + CH8_BCR), bs = bcr & 0xffff, ba = bcr >> 16;

		u32 rxen, txen;

		ne_dev9.ch8_bcr = bcr;
		ne_dev9.ch8_chcr = ls32(ls + CH8_CHCR);
		/* 12-01 console (ne12): a RECEIVE showed LS "CHCR" 0x00020041, bit 0 set: that word is not the IOP's CHCR
		 * layout, and taking bit 0 as "to the device" fed the TX FIFO, so the driver spun on RXFIFO_CTRL. The adapter
		 * knows: the driver arms exactly one FIFO's DMA (DMAEN) before the transfer. CHCR bit 0 only as a fallback. */
		msr = lock();
		rxen = smap_read(&X->sd, 0x10001030, 1) & 2;
		txen = smap_read(&X->sd, 0x10001000, 1) & 2;
		unlock(msr);
		ch8_to_dev = rxen ? 0 : txen ? 1 : (ne_dev9.ch8_chcr & 1);
		ne_dev9.dir_guess += !rxen && !txen;
		ch8_fed = 0;
		ch8_size = bs * 4 * (ba ? ba : 1);
		if (ch8_size > DMA_MAX)
		{
			ne_dev9.dma_big++;
			ch8_size = DMA_MAX;
		}
		if (!ch8_to_dev)
		{
			msr = lock();
			smap_dma_read(&X->sd, (u8 *)dma_from, ch8_size);
			unlock(msr);
		}
		((void (*)(u64, u64, u64))(void *)&d_post)(8, ch8_to_dev ? dma_to : dma_from, ch8_size);
		ne_dev9.dma++;
	}
	/* 12-01 console (ne11): one DMA, then the IOP driver spun on a register: a to-device transfer fed the TX FIFO only
	 * at phase 1. Feed it at phase 1 or 2, whichever comes first (phase 2 = the channel's end: the data is in buf). */
	if ((phase == 1 || phase == 2) && ch8_to_dev && !ch8_fed)
	{
		ch8_fed = 1;
		msr = lock();
		smap_dma_write(&X->sd, (const u8 *)dma_to, ch8_size);
		unlock(msr);
	}
	if (phase == 2)
		((void (*)(u64))(void *)&d_done)(8);
	return 1;
}

/* ne8 HUNG the console here (12-01): it touched SB_SIO2's alias 64 KB past that 16 KB area. ne9 uses the area netemu
 * itself drives ch8 with, inside its size, and only reads its two pointers before the first transfer. */
static int dma_setup(void)
{
	u64 to = *(volatile u64 *)(HDD_OBJ + 3008), from = *(volatile u64 *)(HDD_OBJ + 3016);

	lr_log("dev9: SB_IOP_HDD halves %lx %lx\n", (unsigned long)to, (unsigned long)from);
	if ((to >> 28) != 8 || from != to + 0x10000ULL || (to & 0xFFF) || cur_slot_mbox() != MBOX_BOOT)
	{
		lr_log("dev9: no ch8 DMA (halves %lx %lx, mailbox slot %lx)\n", (unsigned long)to, (unsigned long)from,
			(unsigned long)cur_slot_mbox());
		return -1;
	}
	dma_to = to;
	dma_from = from;
	orig_mbox = MBOX_BOOT;
	__asm__ volatile("sync" ::: "memory");
	*(volatile u64 *)SLOT_MBOX = (u64)(void *)ne_dev9_mbox;
	__asm__ volatile("sync" ::: "memory");
	lr_log("dev9: ch8 DMA via SB_IOP_HDD %lx / %lx\n", (unsigned long)dma_to, (unsigned long)dma_from);
	return 0;
}

static u64 ee_off(void)
{
	u64 msr;

	__asm__ volatile("mfmsr %0" : "=r"(msr));
	__asm__ volatile("mtmsrd %0,1" :: "r"(msr & ~0x8000ULL) : "memory");	/* EE off (L=1: EE/RI only) */
	return msr;
}

static void ee_restore(u64 msr)
{
	__asm__ volatile("mtmsrd %0,1" :: "r"(msr) : "memory");
}

int ne_dev9_install(const u8 m[6])
{
	u64 a;
	int r;
	static const smap_host host = { d9_tx, NULL, d9_irq };

	if (X)
		return 0;
	if (sizeof(xbuf) > NE_DNSR_BASE - NE_XBUF_BASE)	/* 12-04: the USB port owns XBUF from NE_USBH_BASE */
		return -1;
	for (a = NE_XBUF_BASE; a < NE_DNSR_BASE; a += 8)	/* L2: ne_dnsr's window (after it) is written by the cfg first */
		if (*(volatile u64 *)a)
		{
			lr_log("dev9: %lx is not zero (%lx): someone else uses it; no adapter\n", (unsigned long)a,
				(unsigned long)*(volatile u64 *)a);
			return -2;
		}
	X = (xbuf *)NE_XBUF_BASE;
	memcpy(mac, m, 6);
	smap_init(&X->sd, mac, X->fifos, &host);
	__asm__ volatile("sync" ::: "memory");
	r = ne_stop_add(d9_stop);		/* 12-04: the slot has one owner, ne_stop.c */
	if (r)
	{
		X = 0;
		lr_log("dev9: stop handler not added (%d); no adapter\n", r);
		return r;
	}
	lr_log("dev9: adapter installed (stop slot %lx -> %lx), %u bytes of state\n", (unsigned long)SLOT_STOP,
		(unsigned long)*(volatile u64 *)SLOT_STOP, (u32)sizeof(xbuf));
	if (ne_dev9_dma)
		dma_setup();
	return 0;
}

static int for_us(const u8 *f)
{
	return (f[0] & 1) || !memcmp(f, mac, 6);		/* multicast / broadcast, or our MAC */
}

/* W7: one consumer at a time: the timer's loop above all stops once ne_wl_up() is set */
u32 ne_dev9_wl_tx(u8 *to, u32 max)
{
	u32 r = txq_r, len;

	if (!X || r == txq_w)
		return 0;
	__asm__ volatile("lwsync" ::: "memory");
	len = X->txlen[r % TXQ_N];
	if (len > max)
		len = max;
	memcpy(to, X->txq[r % TXQ_N], len);
	__asm__ volatile("lwsync" ::: "memory");
	txq_r = r + 1;
	ne_dev9.tx++;
	return len;
}

void ne_dev9_wl_rx(const u8 *f, u32 n)
{
	u64 msr;

	if (!X || n < 14 || n > FRAME_MAX || !for_us(f))
	{
		ne_dev9.rx_other++;
		return;
	}
	msr = lock();
	ne_dnsr_rx((u8 *)f, n);		/* L2: ne_wl.c's read buffer, already counted by ne64dns */
	if (smap_rx(&X->sd, f, n))
		ne_dev9.rx++;
	else
		ne_dev9.rx_drop++;
	unlock(msr);
}

int ne_dev9_on(void)
{
	return X != 0;
}

static volatile int polling;	/* ne66ns: one poll at a time (the timer's, the reader's): the loser skips this round */

void ne_dev9_poll(void)
{
	int n, lvl, locked;
	u64 msr;

	if (!X)
		return;
	locked = ne_ns_active;			/* the try-lock exists only for net mode: with ne_ns_active 0 this is tree65's function */
	if (locked && __sync_lock_test_and_set(&polling, 1))
		return;
	while (txq_r != txq_w && !ne_wl_up())	/* W7: on Wi-Fi ne_wl.c takes them (ne_dev9_wl_tx) */
	{
		u32 r = txq_r, len = X->txlen[r % TXQ_N];
		const u8 *f = X->txq[r % TXQ_N];

		__asm__ volatile("lwsync" ::: "memory");
		if (ne_net.vlan_tx >= 0 && len >= 14 && len + 4 <= sizeof(X->tag))
		{
			/* gelic_put_vlan_tag: dst, src, 0x8100, VID, then the rest */
			memcpy(X->tag, f, 12);
			X->tag[12] = 0x81;
			X->tag[13] = 0x00;
			X->tag[14] = (u8)(ne_net.vlan_tx >> 8);
			X->tag[15] = (u8)ne_net.vlan_tx;
			memcpy(X->tag + 16, f + 12, len - 12);
			f = X->tag;
			len += 4;
		}
		if (ne_net_tx(f, len) == 0)
			ne_dev9.tx++;
		else
			ne_dev9.tx_err++;
		txq_r = r + 1;
	}
	while ((n = ne_net_rx_poll(X->rx, sizeof(X->rx))) > 0)
	{
		const u8 *f = X->rx;		/* ne_net_rx_poll has dropped the card's 2 bytes already */

		if (ne_ns_active && ne_ns_rx(f, (u32)n))	/* ne66ns: ARP / IPv4 for nsip are the ps3netsrv client's, never the guest's */
			continue;
		if (n < 14 || !for_us(f) || ne_wl_up())
		{
			ne_dev9.rx_other++;
			continue;
		}
		msr = lock();
		ne_dnsr_rx(X->rx, (u32)n);	/* L2: after the ns demux and the filter */
		if (smap_rx(&X->sd, f, (u32)n))
			ne_dev9.rx++;
		else
			ne_dev9.rx_drop++;
		unlock(msr);
	}
	msr = lock();
	smap_tick(&X->sd);
	lvl = X->sd.irq_level;
	unlock(msr);
	/* 12-01 console (ne14, MGO): interrupts went out on rising edges only, so frames that came while the line was
	 * already high raised none and Sony's SMAP driver fell behind (77 RX drops). A level line keeps asking: signal
	 * again on every tick while it stays high. */
	if (lvl)
	{
		*(volatile u32 *)SPE0_SNR1 = IRQ_DEV9;
		ne_dev9.irq_again++;
	}
	if (locked)
		__sync_lock_release(&polling);
}

/* Arm timer 13 from a thread context (MECHA: netemu's own threads sleep through the same timer API, so they run on
 * hardware thread 0). 1 = armed now, 0 = already, -1 = no adapter, -2 = not on thread 0. */
int ne_dev9_arm(void)
{
	if (!X)
		return -1;
	if (armed)
		return 0;
	if (!on_thread0())
		return -2;
	armed = 1;
	arm();
	return 1;
}

/* netemu timer 13's callback (decrementer-interrupt context, hardware thread 0) */
u64 ne_dev9_timer(u64 a, u64 b)
{
	(void)a;
	(void)b;
	ne_dev9.ticks++;
	ne_dev9_poll();
	if (ne_dev9_live && !ne_wl_up() && ne_dev9.ticks % 500 == 0)
	{
		int n = lr_fmt(X->live, sizeof(X->live),
			"dev9 live: rd %u last %08x wr %u irq %u+%u tx %u/%u/%u rx %u/%u/%u dma %u ph %u/%u/%u chcr %08x "
			"| gelic tx %u/%u rx %u/%u re %u\n",
			ne_dev9.reads, ne_dev9.last_rd, ne_dev9.writes, ne_dev9.irqs, ne_dev9.irq_again, ne_dev9.tx,
			ne_dev9.tx_err, ne_dev9.tx_drop, ne_dev9.rx, ne_dev9.rx_drop, ne_dev9.rx_other, ne_dev9.dma, ne_dev9.ph[0],
			ne_dev9.ph[1], ne_dev9.ph[2], ne_dev9.ch8_chcr,
			ne_net.tx_ok, ne_net.tx_timeout, ne_net.rx_frames, ne_net.rx_err, ne_net.rx_restarts);
		if (n > 0 && ne_dev9.dir_guess)
			n += lr_fmt(X->live + n - 1, (int)sizeof(X->live) - n + 1, " dirguess %u\n", ne_dev9.dir_guess) - 1;

		ne_net_udp(X->live, n);
		n = ne_cht_live(X->live, (int)sizeof(X->live));	/* ne16: a second datagram, the patch engine's counters */
		if (n > 0)
			ne_net_udp(X->live, n);
		if (ne_usbh_on())
		{
			static char ub[256];	/* 12-04: the PS2 USB port's counters (longer than X->live) */

			n = ne_usbh_live(ub, (int)sizeof(ub));
			if (n > 0)
				ne_net_udp(ub, n);
		}
	}
	/* 12-01 console (ne10): netemu's dispatcher (0x4c378, lr-cf) takes the callback's RETURN as the next deadline,
	 * 0 = stop, a deadline in the past = panic. ne10 re-armed through the API and returned 0, so the dispatcher cancelled
	 * it after one tick. Return the next deadline, 2 ms from now; no API call from inside the dispatcher. */
	return lr_tb() + POLL_TB;
}

void ne_dev9_log(void)
{
	lr_log_tail("dev9: reads %u writes %u first %08x irqs %u tx %u err %u drop %u rx %u drop %u other %u ticks %u\n",
		ne_dev9.reads, ne_dev9.writes, ne_dev9.first_addr, ne_dev9.irqs, ne_dev9.tx, ne_dev9.tx_err, ne_dev9.tx_drop,
		ne_dev9.rx, ne_dev9.rx_drop, ne_dev9.rx_other, ne_dev9.ticks);
	lr_log_tail("dev9: dma %u big %u\n", ne_dev9.dma, ne_dev9.dma_big);
	ne_dnsr_log();
}
