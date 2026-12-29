/* NE ne23 (12-09): a real USB Audio Class 1 headset's microphone -> the virtual Logitech headset's mic ring (hs=usb).
 *
 * Route (re_notes/netemu_iso_hcd_2026-12-09.md "12-09 later"): netemu's usbd has its own isochronous entry (0x82c1c,
 * wrapper 0x853dc), which netemu itself uses; the HCD builds OHCI iso EDs / TDs. NE keeps NE_TB_REQS requests of
 * NE_TB_PKTS x 1 ms packets in flight on the mic endpoint, decodes each completed packet's actual bytes (LE s16, 1 or
 * 2 channels, stereo averaged) and hands the mono 48 kHz samples to the sink (ne_usbh: ne_mic_push48k).
 *
 * The E01's prism_hs (lr/opl/prism_hs) is the model: the same UAC1 parser (hs_uac.c, a byte-identical copy) and the
 * same bring-up (SET_CONFIGURATION, SET_INTERFACE mic alt, SET_CUR 48000 when the endpoint offers it). The speaker
 * stays at alt 0 here (mic first; PS2_USB_STAGE2_TB.md).
 *
 * Threads: probe / attach / detach on usbd's USB thread; every callback on usbd's delivery thread. Nothing here waits,
 * logs to the HDD or touches the guest. A stale callback (an older gen, or after detach) does nothing and is not
 * resubmitted. */
#include "ne_pm.h"
#include "ne.h"
#include "ne_libc.h"
#include "ne_api.h"
#include "lr.h"
#include "ne_usb.h"

#define TB_STREAMING	0x80

static ne_tb *tb;

void ne_tb_enable(ne_tb *t)
{
	tb = t;
	t->want = 1;
}

u32 ne_tb_state(void)
{
	if (!tb)
		return 0;
	return (tb->step & 0xff) | (tb->alive ? 1u : 0u) << 8 | ((u32)tb->slots & 0xf) << 12 | (tb->gen & 0xffff) << 16;
}

int ne_tb_ready(void)
{
	return tb && tb->alive && tb->slots > 0;
}

static const u8 *tb_config(int dev, const u8 **dd)
{
	const u8 *d = ne_usbd_scan(dev, NULL, USB_DT_DEVICE);

	if (dd)
		*dd = d;
	return d ? ne_usbd_scan(dev, d, USB_DT_CONFIG) : NULL;
}

static int tb_fits(const hs_uac_t *u)
{
	return u->mic.found && u->mic.ep_desc && (u->mic.ep & 0x80) && u->mic.mps > 0 && u->mic.mps <= NE_TB_PKT_MAX &&
	       (u->mic.nch == 1 || u->mic.nch == 2);
}

/* ne25: a speaker stream NE can feed: 16-bit, 1 or 2 channels, OUT, one 1 ms packet of 48 frames fits */
static int tb_spk_fits(const hs_uac_t *u)
{
	u32 pb = 48u * 2u * u->spk.nch;

	return u->spk.found && u->spk.ep_desc && !(u->spk.ep & 0x80) && (u->spk.nch == 1 || u->spk.nch == 2) &&
	       pb <= u->spk.mps && pb <= NE_TB_SPK_PKT;
}

/* ne79: a microphone alone is enough now, and a webcam has one too. It must not keep a headset out: a device with a speaker takes its place */
static int tb_taken(const hs_uac_t *u)
{
	return tb->alive && (tb_spk_fits(&tb->u) || !tb_spk_fits(u));
}

int ne_tb_probe(int dev)
{
	const u8 *c;
	hs_uac_t u;

	if (!tb || !tb->want)
		return 0;
	c = tb_config(dev, NULL);
	if (!c)
		return 0;
	memset(&u, 0, sizeof(u));
	return hs_uac_parse(c, (unsigned)(c[2] | c[3] << 8), &u) && tb_fits(&u) && !tb_taken(&u);
}

int ne_tb_wanted(void)
{
	return tb && tb->want;
}

/* 12-09 console (ne23, SOCOM II): the Turtle Beach never reached NE's device-level LDD. netemu's HidUsb, a per-interface
 * ("extra") LDD, claims its HID interface first, which sets dev+56 to the config value; device-level LDDs are then
 * never offered it. NE claims the mic AudioStreaming interface through its own extra LDD instead: this is the
 * descriptor its probe hands usbd (alt 0 of the mic interface, inside the device's config blob). */
const u8 *ne_tb_claim_desc(int dev)
{
	const u8 *c, *i = NULL;
	hs_uac_t u;

	if (!tb || !tb->want)
		return NULL;
	c = tb_config(dev, NULL);
	if (!c)
		return NULL;
	memset(&u, 0, sizeof(u));
	if (!hs_uac_parse(c, (unsigned)(c[2] | c[3] << 8), &u) || !tb_fits(&u) || tb_taken(&u))
		return NULL;
	while ((i = ne_usbd_scan(dev, i, USB_DT_INTERFACE)) != NULL)
		if (i[0] >= 9 && i[2] == u.mic.itf && i[3] == 0)
			return i;
	return NULL;
}

/* ------------------------------------------------------------------ the mic stream */

static void tb_iso_cb(int status, const ne_iso_req *res, void *arg);

static int tb_submit(int k)
{
	ne_iso_req *q = &tb->req[k];
	int i;

	q->data = (u64)(unsigned long)tb->buf[k];
	q->frame = 0;
	q->count = NE_TB_PKTS;
	for (i = 0; i < NE_TB_PKTS; i++)
		q->len[i] = (u16)(tb->mps << 4);
	return ne_usbd_iso(tb->pipe, q, tb_iso_cb, (void *)(((unsigned long)tb->gen << 2) | (unsigned long)k));
}

static void tb_slot_stop(void)
{
	if (--tb->slots <= 0)
		tb->alive = 0;		/* every slot stopped: the next headset to attach is taken */
}

static void tb_iso_cb(int status, const ne_iso_req *res, void *arg)
{
	unsigned long a = (unsigned long)arg;
	int k = (int)(a & 3), i, n = 0, cnt, nch, f, frames;
	const u8 *p;

	if (!tb || !tb->alive || (u32)(a >> 2) != tb->gen || k >= NE_TB_REQS)
		return;
	tb->xfers++;
	nch = tb->u.mic.nch;
	if (status)
	{
		tb->errs++;
		tb->last = (u32)status;
		if (++tb->run[k] >= NE_TB_ERR_RUN)
		{
			tb_slot_stop();	/* a stream that only fails: no endless resubmit loop on usbd's delivery thread */
			return;
		}
	}
	else
		tb->run[k] = 0;
	cnt = res ? res->count : 0;
	if (cnt < 0 || cnt > NE_TB_PKTS)
		cnt = 0;
	for (i = 0; i < cnt && !status; i++)
	{
		u16 v = res->len[i];
		u32 len = v >> 4, cc = v & 0xf;

		tb->pkts++;
		if ((cc != 0 && cc != 9) || len > tb->mps)	/* 9 = DATAUNDERRUN: a short packet, its bytes are good */
		{
			tb->pkt_bad++;
			continue;
		}
		tb->bytes += len;
		p = tb->buf[k] + i * tb->mps;
		frames = (int)(len / (2u * (u32)nch));
		for (f = 0; f < frames; f++, p += 2 * nch)
		{
			int s = (int16_t)(p[0] | p[1] << 8);

			if (nch == 2)
				s = (s + (int16_t)(p[2] | p[3] << 8)) >> 1;
			tb->mono[n++] = (int16_t)s;
		}
	}
	tb->samples += (u32)n;
	if (tb->sink && n)
		tb->sink(status, tb->mono, n);
	if (tb_submit(k))
	{
		tb->errs++;
		tb->fail |= 1u << 29;
		tb_slot_stop();
	}
}

/* ------------------------------------------------------------------ ne25: the speaker stream */

static void tb_spk_cb(int status, const ne_iso_req *res, void *arg);
static int ga_step(void);

#define NE_TB_CLICK	12000			/* ne44: a step this sharp between neighbouring frames counts as a click */

/* ne44: |x[n] - 2 x[n-1] + x[n-2]|, and the history moves on */
static inline int clk_d2(int *h, int x)
{
	int d = x - 2 * h[0] + h[1];

	h[1] = h[0];
	h[0] = x;
	return d < 0 ? -d : d;
}

/* one request's packets from the ring (silence when it runs dry), plus the start tone */
static void tb_spk_fill(int k)
{
	u8 *p = tb->sbuf[k];
	int i, f, nch = tb->u.spk.nch;
	int step = tb->ga_state == 1 ? ga_step() : 65536;

	for (i = 0; i < NE_TB_PKTS; i++)
		for (f = 0; f < 48; f++)
		{
			int l = 0, r = 0;
			u32 rd = tb->rd;

			if (tb->ga_state == 1)
			{
				u32 g = tb->gr;

				if (tb->gw - g >= 2 && tb->gw - g <= NE_TB_RING)
				{
					/* linear interpolation between frames g and g+1 at the fraction */
					const int16_t *a = &tb->gring[2 * (g & (NE_TB_RING - 1))];
					const int16_t *b = &tb->gring[2 * ((g + 1) & (NE_TB_RING - 1))];
					int fr = (int)(tb->ga_frac >> 1);	/* Q15 */
					u32 nf;

					l = a[0] + (((b[0] - a[0]) * fr) >> 15);
					r = a[1] + (((b[1] - a[1]) * fr) >> 15);
					if (clk_d2(tb->clk_o, l) > NE_TB_CLICK)
						tb->clk_out++;
					l = (l * (int)((tb->ga_gain * (u32)ne_pm_q12[NE_PM_GAME]) >> 12)) >> 12;	/* ne34: menu */
					r = (r * (int)((tb->ga_gain * (u32)ne_pm_q12[NE_PM_GAME]) >> 12)) >> 12;
					nf = tb->ga_frac + (u32)step;
					tb->gr = g + (nf >> 16);
					tb->ga_frac = nf & 0xffff;
				}
				else
				{
					tb->ga_under++;
					if (clk_d2(tb->clk_o, 0) > NE_TB_CLICK)
						tb->clk_out++;	/* ne44: the drop to silence is a click too */
				}
			}

			if (tb->wr - rd > 0 && tb->wr - rd <= NE_TB_RING)
			{
				l += tb->ring[2 * (rd & (NE_TB_RING - 1))];
				r += tb->ring[2 * (rd & (NE_TB_RING - 1)) + 1];
				tb->rd = rd + 1;
			}
			else
				tb->sunder++;
			if (tb->tone_left)
			{
				u32 t = tb->tone_left-- % 96;	/* 500 Hz triangle, +-6000 */
				int v = t < 48 ? (int)t * 250 - 6000 : (96 - (int)t) * 250 - 6000;

				l += v;
				r += v;
			}
			if (l > 32767) l = 32767; else if (l < -32768) l = -32768;
			if (r > 32767) r = 32767; else if (r < -32768) r = -32768;
			if (nch == 2)
			{
				p[0] = (u8)l; p[1] = (u8)((u32)l >> 8);
				p[2] = (u8)r; p[3] = (u8)((u32)r >> 8);
				p += 4;
			}
			else
			{
				int m = (l + r) >> 1;

				p[0] = (u8)m; p[1] = (u8)((u32)m >> 8);
				p += 2;
			}
		}
}

/* ---- ne25: the game's mix from the SPU2 SPE's local store (LS route: ESID 4, present on both hardware threads) */
#define GA_LS		0x40080000UL		/* SPE 1 (spu_spu2) LS window */
#define GA_BASE		(GA_LS + 0x1C000UL)	/* stream structs, 0x500 apart, k = 0..3 */
#define GA_IDX		(GA_BASE + 0x1400UL)	/* +1 after each buffer's 4 PUTs: struct (W - 1) & 3 just finished */
#define GA_TARGET	1024			/* ring fill aimed for: 21 ms (ne33; was 768) */

static u32 ga_rd32(unsigned long ea)
{
	u32 v = *(volatile u32 *)ea;

	__asm__ volatile("eieio" ::: "memory");
	return v;
}

/* ne39: the PCM region (re_notes/netemu_game_audio_2026-12-09.md sec 2, 5): the SPU2 PUTs each finished struct to SPU EA
 * 0xE000_0000 + 0x1000*k, which the PPU sees at EA 0x8_0000_0000 (segment "spu2_pcm", ESID 0x80) as ordinary RAM:
 * block b at +0x400*b, 64 L then 64 R s16 BE. Cheap cached loads instead of 128 MMIO loads of the SPE's LS per struct
 * (those held up usbd in SOCOM II's menus: 105 of 125 transfers/s). The segment is in hardware thread 0's SLB table
 * only; any other access is an LV1 panic, so each use checks the thread (CTRL bit 30) AND thread 0's table. */
#define GA_PCM		0x800000000UL
#define GA_SLBT		(0x1C30UL + 392)	/* ne40's guess at thread 0's table: EMPTY on the console (ne40 log) */
#define GA_TOCB		0x749318UL		/* ne41: TOC-0x7f68, the SLB-miss handler's table base (static 0x1C30, an RA) */
#define GA_ESID80	((0x80UL << 28) | 0x08000000UL)	/* slbmfee word: ESID 0x80, valid */

static inline u64 ga_slbmfee(u64 i)
{
	u64 e;

	__asm__ volatile("slbmfee %0,%1" : "=r"(e) : "r"(i));
	return e;
}

/* ne41: the ne40 console run: on hardware thread 0 every time (t1 0), and the table at EA 0x1C30+392 read EMPTY. The
 * SLB-miss handler (0x1165c) reads that table in REAL mode (base from TOC-0x7f68), so a translated read of the same
 * number is not the table. The truth is the hardware SLB itself: return 1 + the index of a valid ESID 0x80 entry in
 * THIS thread's SLB (slbmfee, 64 entries), else 0. The copy re-checks that index with EE off right before it reads. */
static int ga_pcm_ok(void)
{
	u64 ctrl;
	u32 i;

	if (tb->ga_pcm_off)
		return 0;
	__asm__ volatile("mfspr %0,136" : "=r"(ctrl));
	if ((ctrl >> 30) & 1)
	{
		tb->ga_why_t1++;
		return 0;			/* hardware thread 1: no spu2_pcm segment */
	}
	tb->ga_why_t0++;
	if (!tb->ga_slb_got)
	{
		/* once, read-only: the hardware SLB's valid entries, the handler's table base and what our EA view shows */
		u32 n = 0;

		for (i = 0; i < 64 && n < 16; i++)
		{
			u64 e = ga_slbmfee(i);

			if (e & 0x08000000UL)
			{
				tb->ga_slb[n][0] = e >> 28;
				tb->ga_slb[n][1] = i;
				n++;
			}
		}
		tb->ga_slb_n = n;
		tb->ga_tocb = *(volatile u64 *)GA_TOCB;
		tb->ga_tbln = *(volatile u32 *)(GA_SLBT + 4);
		tb->ga_save0 = *(volatile u64 *)0x1C40UL;
		tb->ga_save1 = *(volatile u64 *)0x1C48UL;
		tb->ga_slb_got = 1;
	}
	if (tb->ga_hw_idx && (ga_slbmfee(tb->ga_hw_idx - 1) & ~0xFFFUL) == GA_ESID80)
		return tb->ga_hw_idx;
	for (i = 0; i < 64; i++)
		if ((ga_slbmfee(i) & ~0xFFFUL) == GA_ESID80)
		{
			tb->ga_hw_idx = i + 1;
			return i + 1;
		}
	tb->ga_hw_idx = 0;
	if (tb->ga_touch_ok)
	{
		/* ne42: the logged first touch survived on thread 0 (netemu's table HAS ESID 0x80 there): a later miss is just
		 * the handler's replacement policy at work, so touch again and look once more */
		(void)*(volatile u64 *)GA_PCM;
		tb->ga_retouch++;
		for (i = 0; i < 64; i++)
			if ((ga_slbmfee(i) & ~0xFFFUL) == GA_ESID80)
			{
				tb->ga_hw_idx = i + 1;
				return i + 1;
			}
	}
	tb->ga_why_nf++;
	return 0;
}

/* ne42 (Bananafuzzbuddy 12-11: "yes", including the bad case): ESID 0x80 is never in the hardware SLB (ne41) because netemu fills
 * the SLB lazily and no PPU code touches spu2_pcm. One load from EA 0x8_0000_0000 on hardware thread 0 makes netemu's
 * own SLB-miss handler (0x1165c) look ESID 0x80 up in thread 0's table, which the static read says holds it (spu2_pcm
 * flags 0xa). If the static read is wrong, the handler panics LV1 = the console resets: the line before is flushed to
 * the HDD log first, so the log says which. Called from the state tick (pcmtouch=1), once, only while ESID 0x80 is absent. */
void ne_tb_ga_touch_first(void)
{
	u64 ctrl, v;
	u32 i;

	__asm__ volatile("mfspr %0,136" : "=r"(ctrl));
	if ((ctrl >> 30) & 1)
	{
		tb->ga_touch_t1++;	/* thread 1 has no ESID 0x80 at all: a touch here IS the panic. Next tick. */
		return;
	}
	lr_log("usb ga touch: thread 0, ONE load from EA 8_0000_0000 now (a reset here = no ESID 0x80 in thread 0's table)\n");
	lr_log_flush();
	v = *(volatile u64 *)GA_PCM;
	tb->ga_touch_val = v;
	tb->ga_touch_ok = 1;
	for (i = 0; i < 64; i++)
		if ((ga_slbmfee(i) & ~0xFFFUL) == GA_ESID80)
		{
			tb->ga_hw_idx = i + 1;
			break;
		}
	lr_log("usb ga touch: survived, word %lx, ESID 0x80 at hw idx %u (0 = not seen after the load)\n",
	       (unsigned long)v, tb->ga_hw_idx);
	lr_log_flush();
}

/* one finished struct (256 frames: 4 blocks of 64 L then 64 R, s16 BE) into the game ring. ne29: copied whole; the
 * rate match is the reader's fractional step (tb_spk_fill), not dropped / repeated frames (ne28: audible crackle).
 * ne39: from the PCM region when pcm (see above), else from the LS.
 * ne41: pcm = 1 + the hardware SLB index of ESID 0x80. The PCM struct is snapshotted into tb->ga_snap with EE off, right
 * after slbmfee shows that index still holds ESID 0x80 valid: with EE off nothing else runs, and the only other
 * memory touched (code, tb, stack) was touched just before, so no SLB miss can evict it between check and loads. */
static void ga_copy(u32 s, int pcm)
{
	unsigned long base, pitch;
	int b, i, j;

	if (pcm)
	{
		u64 msr;
		int k;

		__asm__ volatile("mfmsr %0" : "=r"(msr));
		__asm__ volatile("mtmsrd %0,1" :: "r"(msr & ~0x8000ULL) : "memory");	/* EE off (L=1: EE/RI only) */
		if ((ga_slbmfee((u64)(pcm - 1)) & ~0xFFFUL) == GA_ESID80)
		{
			const volatile u64 *src = (const volatile u64 *)(GA_PCM + 0x1000UL * s);

			for (k = 0; k < 4; k++)
				for (i = 0; i < 32; i++)
					tb->ga_snap[32 * k + i] = src[0x80 * k + i];	/* block k at +0x400*k: 64 L then 64 R */
		}
		else
			pcm = 0;
		__asm__ volatile("mtmsrd %0,1" :: "r"(msr) : "memory");
		if (!pcm)
		{
			tb->ga_why_lost++;	/* ESID 0x80 left the SLB since ga_pcm_ok: the LS this time */
			tb->ga_hw_idx = 0;
		}
	}
	base = pcm ? (unsigned long)tb->ga_snap : GA_BASE + 0x500UL * s;
	pitch = 0x100UL;	/* the snapshot has the LS's layout */
	if (pcm)
	{
		tb->ga_pcm++;
		if (tb->ga_cmp_ok + tb->ga_cmp_bad < 64)
		{
			/* the first 64: the PCM copy must equal the LS struct (still intact: it is refilled 2 buffers later) */
			const volatile u64 *a = (const volatile u64 *)(base + 0x108), *c = (const volatile u64 *)(GA_BASE + 0x500UL * s + 0x108);

			if (a[0] == c[0] && a[5] == c[5] && a[17] == c[17])
				tb->ga_cmp_ok++;
			else if (++tb->ga_cmp_bad >= 8 && tb->ga_cmp_bad > tb->ga_cmp_ok)
				tb->ga_pcm_off = 1;	/* not the same audio: the LS only from now on */
		}
	}
	else
		tb->ga_lsr++;
	for (b = 0; b < 4; b++)
	{
		volatile u64 *pl = (volatile u64 *)(base + pitch * b), *pr = pl + 16;

		for (i = 0; i < 16; i++)
		{
			u64 l = pl[i], r = pr[i];

			for (j = 0; j < 4; j++)
			{
				u32 w = tb->gw;
				int d = clk_d2(tb->clk_s, (int16_t)(l >> (48 - 16 * j)));

				if (d > NE_TB_CLICK)
				{
					if (i == 0 && j < 2)
						tb->clk_edge++;
					else
						tb->clk_in++;
					if ((u32)d > tb->clk_max)
						tb->clk_max = (u32)d;
				}

				if (w - tb->gr >= NE_TB_RING - 2)
				{
					tb->ga_drops++;	/* ne31: full: the frame goes (gr is the reader's alone now) */
					continue;
				}
				tb->gring[2 * (w & (NE_TB_RING - 1))] = (int16_t)(l >> (48 - 16 * j));
				tb->gring[2 * (w & (NE_TB_RING - 1)) + 1] = (int16_t)(r >> (48 - 16 * j));
				tb->gw = w + 1;
			}
		}
	}
	tb->ga_structs++;
}

/* ne29: the step for one request's frames, Q16 around 1.0: PI on the averaged fill (the fill itself jumps by 256 at
 * each struct, so it is averaged over ~0.5 s); at most +-1 % (the SPU2 runs 48.01 kHz +-0.6 % against the dongle) */
static int ga_step(void)
{
	int fill = (int)(tb->gw - tb->gr), err, adj;

	tb->ga_favg += ((fill << 8) - tb->ga_favg) >> 6;
	err = (tb->ga_favg >> 8) - GA_TARGET;
	tb->ga_int += err;
	if (tb->ga_int > 1 << 18) tb->ga_int = 1 << 18; else if (tb->ga_int < -(1 << 18)) tb->ga_int = -(1 << 18);
	adj = err + (tb->ga_int >> 8);	/* per 8 ms request: P 0.73 /s, I 0.49 /s^2 on the fill: settles in ~5 s */
	if (adj > 655) adj = 655; else if (adj < -655) adj = -655;
	tb->ga_adj = adj;
	return 65536 + adj;
}

static void ga_poll(void)
{
	u32 w, k;
	int pcm;

	if (!tb->ga_want || tb->ga_state == 2)
		return;
	if (tb->ga_state == 0)
	{
		for (k = 0; k < 4; k++)	/* identity: each struct's PCM EA (SPU side) and DMA tag */
		{
			u32 ea = ga_rd32(GA_BASE + 0x500UL * k + 0x440), tag = ga_rd32(GA_BASE + 0x500UL * k + 0x450);

			if (ea != 0xE0000000u + 0x1000u * k || tag != k + 4)
			{
				/* ne28: not yet (ne27 on the console: zeros at the speaker's start, before the game's SPU2
				 * thread had run, and refused for good). Keep looking; now and then search the LS for it. */
				tb->ga_bad = ea;
				tb->ga_tag = (k << 28) | (tag & 0xfffffff);
				tb->ga_checks++;
				if ((tb->ga_checks & 2047) == 0)
				{
					unsigned long o;

					tb->ga_scan = 0xffffffffu;
					for (o = 0; o < 0x40000UL; o += 16)
						if (ga_rd32(GA_LS + o) == 0xE0000000u)
						{
							tb->ga_scan = (u32)o;
							break;
						}
				}
				return;
			}
		}
		tb->ga_last = ga_rd32(GA_IDX);
		tb->gr = 0;
		tb->gw = GA_TARGET;	/* prefill: silence */
		tb->ga_frac = 0;
		tb->ga_favg = GA_TARGET << 8;
		tb->ga_int = 0;
		for (k = 0; k < GA_TARGET * 2; k++)
			tb->gring[k] = 0;
		__asm__ volatile("sync" ::: "memory");
		tb->ga_state = 1;
		return;
	}
	w = ga_rd32(GA_IDX);
	if (w - tb->ga_last > 3)
	{
		/* ne43: struct ga_last is being refilled (it is w & 3): it is lost, but w-3 .. w-1 are complete (in the LS; in
		 * the PCM region w-3 and w-2, w-1 a buffer later). ne42 jumped to w-1 and threw 2 good ones away each time
		 * (143 resyncs in SOCOM II's intro once the PCM path's one-buffer-shorter window made them common). */
		tb->ga_resync++;
		tb->ga_last = w - 3;
	}
	pcm = ga_pcm_ok();
	/* ne39: the PCM region holds struct (w-1)&3 only once its 4th PUT lands (~20 us after w moves): from there, copy up
	 * to w-2 (one buffer later, 5.3 ms; the region's buffer is rewritten 4 buffers after its own PUTs) */
	/* signed: right after the prefill ga_last == w, which is AHEAD of the PCM target w - 1 (ne39 H22: a 2^32 loop) */
	for (; (int32_t)((pcm ? w - 1 : w) - tb->ga_last) > 0; tb->ga_last++)
	{
		/* ne33: no +0x400 check (ne31 skip / ne32 wait both lost structs: 176 / 153 per s of 187.5) */
		ga_copy(tb->ga_last & 3, pcm);
		if (ga_rd32(GA_IDX) - tb->ga_last >= 4)
			tb->ga_tear++;	/* ne30: the SPU2 may have started refilling it while it was copied */
	}
}

/* ne31: one ga_poll at a time (the pass and the speaker completion both call it) */
static void ga_try(void)
{
	if (__sync_lock_test_and_set(&tb->ga_busy, 1))
		return;
	ga_poll();
	__sync_lock_release(&tb->ga_busy);
}

void ne_tb_ga_tick(void)
{
	u64 ctrl;

	if (!tb || !tb->alive || !tb->spk_ok || tb->step != TB_STREAMING)
		return;
	/* ne43: from the USB pass again, but ONLY on the cheap path: the PCM region engaged (hw idx), hardware thread 0, and
	 * the ring not past twice its target. ne31 polled here with the LS route (128 MMIO loads a struct ~1000/s) and,
	 * with the speaker stalled, overfilled the ring; ne32 removed it. The PCM route never reads a struct still being
	 * filled (it stops at w-2), and the fill cap leaves a stalled speaker's ring alone. */
	if (!tb->ga_hw_idx || (int)(tb->gw - tb->gr) > 2 * GA_TARGET)
		return;
	__asm__ volatile("mfspr %0,136" : "=r"(ctrl));
	if ((ctrl >> 30) & 1)
		return;
	tb->ga_passpolls++;
	ga_try();
}

static int tb_spk_submit(int k)
{
	ne_iso_req *q = &tb->sreq[k];
	int i;

	ga_try();
	tb_spk_fill(k);
	q->data = (u64)(unsigned long)tb->sbuf[k];
	q->frame = 0;
	q->count = NE_TB_PKTS;
	for (i = 0; i < NE_TB_PKTS; i++)
		q->len[i] = (u16)(tb->spb << 4);
	__asm__ volatile("sync" ::: "memory");
	return ne_usbd_iso(tb->spipe, q, tb_spk_cb, (void *)(((unsigned long)tb->gen << 3) | (unsigned long)k));
}

static void tb_spk_cb(int status, const ne_iso_req *res, void *arg)
{
	unsigned long a = (unsigned long)arg;
	int k = (int)(a & 7);

	if (!tb || !tb->alive || !tb->spk_ok || (u32)(a >> 3) != tb->gen || k >= NE_TB_SREQS)
		return;
	tb->sxfers++;
	{
		/* ne30: the crackle hunt: a packet the controller did not send (cc != 0), or completions far apart */
		u64 now = lr_tb();
		int i;

		if (res)
			for (i = 0; i < res->count && i < 8; i++)
				if (res->len[i] & 0xf)
				{
					tb->scc_bad++;
					tb->scc_last = res->len[i] & 0xf;
				}
		if (tb->cb_prev)
		{
			u32 gap = (u32)((now - tb->cb_prev) * 10 / 798);

			if (gap > tb->cb_gap_max)
				tb->cb_gap_max = gap;
			if (gap > 12000)
				tb->cb_late++;
		}
		tb->cb_prev = now;
	}
	if (status)
	{
		tb->serrs++;
		tb->slast = (u32)status;
		if (++tb->srun[k] >= NE_TB_ERR_RUN)
		{
			if (--tb->sslots <= 0)
				tb->spk_ok = 0;
			return;
		}
	}
	else
		tb->srun[k] = 0;
	if (tb_spk_submit(k))
	{
		tb->serrs++;
		tb->sfail |= 1u << 29;
		if (--tb->sslots <= 0)
			tb->spk_ok = 0;
	}
}

/* the guest's chat -> 48 kHz stereo, linear interpolation, into the ring (the oldest frames go when it is full) */
void ne_tb_spk_push(const u8 *buf, int len, int nch, unsigned rate, int gain_q12)
{
	int i, n;

	if (!tb || !tb->alive || !tb->spk_ok || tb->step != TB_STREAMING || !buf || len <= 0 || rate < 4000 ||
	    rate > 48000 || (nch != 1 && nch != 2))
		return;
	if (rate != tb->rs_rate)
	{
		tb->rs_rate = rate;
		tb->rs_phase = 0;
		tb->rs_prev[0] = tb->rs_prev[1] = 0;
	}
	n = len / (2 * nch);
	for (i = 0; i < n; i++, buf += 2 * nch)
	{
		int l = (int16_t)(buf[0] | buf[1] << 8), r = nch == 2 ? (int16_t)(buf[2] | buf[3] << 8) : l;

		l = (int)(((s64)l * gain_q12 * ne_pm_q12[NE_PM_CHAT]) >> 24);	/* ne34: the menu's Chat level */
		r = (int)(((s64)r * gain_q12 * ne_pm_q12[NE_PM_CHAT]) >> 24);
		if (l > 32767) l = 32767; else if (l < -32768) l = -32768;
		if (r > 32767) r = 32767; else if (r < -32768) r = -32768;
		while (tb->rs_phase < 48000)
		{
			u32 w = tb->wr, ph = tb->rs_phase;
			int ol = tb->rs_prev[0] + (int)(((s64)(l - tb->rs_prev[0]) * ph) / 48000);
			int orr = tb->rs_prev[1] + (int)(((s64)(r - tb->rs_prev[1]) * ph) / 48000);

			if (ol > 32767) ol = 32767; else if (ol < -32768) ol = -32768;
			if (orr > 32767) orr = 32767; else if (orr < -32768) orr = -32768;
			if (w - tb->rd >= NE_TB_RING)
			{
				tb->sover++;	/* full: the consumer stalled; drop this frame */
			}
			else
			{
				tb->ring[2 * (w & (NE_TB_RING - 1))] = (int16_t)ol;
				tb->ring[2 * (w & (NE_TB_RING - 1)) + 1] = (int16_t)orr;
				__asm__ volatile("lwsync" ::: "memory");
				tb->wr = w + 1;
				tb->spushed++;
			}
			tb->rs_phase += rate;
		}
		tb->rs_phase -= 48000;
		tb->rs_prev[0] = (int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
		tb->rs_prev[1] = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
	}
}

/* ------------------------------------------------------------------ bring-up: a control chain on callbacks */


static void tb_ctl_cb(int result, int count, void *arg);

static int tb_ctl(u8 rt, u8 r, u16 val, u16 idx, u16 len, void *buf)
{
	tb->ctl_req.bmRequestType = rt;
	tb->ctl_req.bRequest = r;
	tb->ctl_req.wValue = val;
	tb->ctl_req.wIndex = idx;
	tb->ctl_req.wLength = len;
	return ne_usbd_ctrl(tb->ctl, &tb->ctl_req, buf, (ne_usb_cb)(void *)tb_ctl_cb, (void *)(unsigned long)tb->gen);
}

/* step 0 SET_CONFIGURATION, 1 SET_INTERFACE (mic alt), 2 SET_CUR 48000 on the mic endpoint (skipped when it has one
 * rate or no control), ne25: 3 SET_INTERFACE (speaker alt), 4 SET_CUR 48000 on the speaker endpoint (both skipped
 * without a usable speaker), 5 start the streams. A refused SET_CUR is recorded (fail bit 2 / 4) and passed over; a
 * refused speaker alt (fail bit 3) leaves the mic streaming alone. */
static int tb_next(void)
{
	int k;

	for (;;)
	{
		switch (tb->step)
		{
		case 0:
			return tb_ctl(0x00, 0x09, tb->u.cfg_value, 0, 0, NULL);
		case 1:
			return tb_ctl(0x01, 0x0b, tb->u.mic.alt, tb->u.mic.itf, 0, NULL);
		case 2:
			if (tb->u.mic.freq_ctl && !tb->u.mic.one_rate)
			{
				tb->rate[0] = 0x80;	/* 48000, 3 bytes LE */
				tb->rate[1] = 0xbb;
				tb->rate[2] = 0x00;
				return tb_ctl(0x22, 0x01, 0x0100, tb->u.mic.ep, 3, tb->rate);
			}
			tb->step = 3;
			continue;
		case 3:
			if (tb->spk_ok && tb->spipe < 0)
			{
				int sp = ne_usbd_open_pipe(tb->dev, tb->u.spk.ep_desc);

				if (sp >= 0)
					tb->spipe = sp;
				else
				{
					tb->sfail |= 1u << 30;
					tb->slast = (u32)sp;
					tb->spk_ok = 0;
				}
			}
			if (tb->spk_ok)
				return tb_ctl(0x01, 0x0b, tb->u.spk.alt, tb->u.spk.itf, 0, NULL);
			tb->step = 5;
			continue;
		case 4:
			if (tb->spk_ok && tb->u.spk.freq_ctl && !tb->u.spk.one_rate)
			{
				tb->srate[0] = 0x80;
				tb->srate[1] = 0xbb;
				tb->srate[2] = 0x00;
				return tb_ctl(0x22, 0x01, 0x0100, tb->u.spk.ep, 3, tb->srate);
			}
			tb->step = 5;
			continue;
		default:
			tb->step = TB_STREAMING;
			tb->slots = 0;
			for (k = 0; k < NE_TB_REQS; k++)
			{
				tb->run[k] = 0;
				if (tb_submit(k))
				{
					tb->errs++;
					tb->fail |= 1u << (24 + k);
				}
				else
					tb->slots++;
			}
			if (!tb->slots)
				tb->alive = 0;
			tb->sslots = 0;
			if (tb->alive && tb->spk_ok)
			{
				tb->tone_left = 0;	/* ne54rel (Bananafuzzbuddy 12-13): no start beep; was NE_TB_TONE (1.5 s of 500 Hz) */
				for (k = 0; k < NE_TB_SREQS; k++)
				{
					tb->srun[k] = 0;
					if (tb_spk_submit(k))
					{
						tb->serrs++;
						tb->sfail |= 1u << (24 + k);
					}
					else
						tb->sslots++;
				}
				if (!tb->sslots)
					tb->spk_ok = 0;
			}
			return 0;
		}
	}
}

static void tb_ctl_cb(int result, int count, void *arg)
{
	(void)count;
	if (!tb || !tb->alive || (u32)(unsigned long)arg != tb->gen || tb->step >= TB_STREAMING)
		return;
	if (result)
	{
		tb->fail |= 1u << tb->step;
		tb->last = (u32)result;
		if (tb->step == 1 && !tb->retry)
		{
			/* ne27: the 0E6F:0232 stalled the mic SET_INTERFACE on ne25/ne26 (result 4) where ne24 got it:
			 * once, SET_CONFIGURATION again (all alts back to 0), then the mic alt again */
			tb->retry++;
			tb->step = 0;
			if (tb_next())
			{
				tb->fail |= 1u << 28;
				tb->alive = 0;
			}
			return;
		}
		if (tb->step < 2)
		{
			tb->alive = 0;	/* not configured / no mic alt: free for the next attach */
			return;
		}
		if (tb->step == 3)
		{
			tb->sfail |= 1u << 3;
			tb->spk_ok = 0;	/* no speaker alt: the mic streams alone */
		}
	}
	tb->step++;
	if (tb_next())
	{
		tb->fail |= 1u << 28;
		tb->alive = 0;
	}
}

int ne_tb_attach(int dev, int extra)
{
	const u8 *d, *c = tb_config(dev, &d);
	int ctl, pipe;

	if (!tb || !tb->want || !c || !d)
		return -1;
	if (tb->alive && tb->dev == dev)
		return -1;
	if (tb->alive)
	{
		/* ne30: a headset arrives while the old one still looks alive (its detach never came): the newest wins */
		tb->alive = 0;
		tb->gen++;
		tb->takeovers++;
		__asm__ volatile("sync" ::: "memory");
	}
	memset(&tb->u, 0, sizeof(tb->u));
	if (!hs_uac_parse(c, (unsigned)(c[2] | c[3] << 8), &tb->u) || !tb_fits(&tb->u))
		return -1;
	ctl = ne_usbd_open_pipe(dev, NULL);
	pipe = ne_usbd_open_pipe(dev, tb->u.mic.ep_desc);
	if (ctl < 0 || pipe < 0)
	{
		tb->fail |= 1u << 30;
		tb->last = (u32)(ctl < 0 ? ctl : pipe);
		return -1;
	}
	tb->spk_ok = 0;
	tb->spipe = -1;
	if (tb_spk_fits(&tb->u))
	{
		tb->spk_ok = 1;	/* ne26: its pipe opens at step 3, after the mic alt (ne25 opened it here; 0E6F:0232
				 * then stalled the mic SET_INTERFACE, result 4, and neither stream started) */
		tb->spb = 48 * 2 * tb->u.spk.nch;
	}
	tb->wr = tb->rd = 0;
	tb->rs_rate = 0;
	if (tb->ga_state != 2)
		tb->ga_state = 0;	/* re-check and re-prefill on each attach */
	if (!tb->ga_gain)
		tb->ga_gain = 4096;
	tb->gen++;
	tb->dev = dev;
	tb->ctl = ctl;
	tb->pipe = pipe;
	tb->vid = (u16)(d[8] | d[9] << 8);
	tb->pid = (u16)(d[10] | d[11] << 8);
	tb->mps = tb->u.mic.mps;
	tb->step = extra ? 1 : 0;	/* extra: usbd configured the device for the first interface claim (HidUsb's) */
	tb->extra = (u32)extra;
	tb->retry = 0;
	tb->slots = 0;
	tb->cb_prev = 0;
	tb->attaches++;
	__asm__ volatile("sync" ::: "memory");
	tb->alive = 1;
	if (tb_next())
	{
		tb->fail |= 1u << 28;
		tb->alive = 0;
	}
	return 0;
}

void ne_tb_detach(int dev)
{
	if (tb && tb->alive && tb->dev == dev)
	{
		tb->alive = 0;
		tb->gen++;	/* completions still in flight are stale */
	}
}

/* ------------------------------------------------------------------ 12-09 the per-interface ("extra") LDD
 * Registered after NE's device-level LDD, only with hs=usb. usbd offers it every device that is unclaimed or claimed
 * only by extra LDDs (the Turtle Beach after HidUsb took its HID interface). probe stores the mic AudioStreaming
 * interface descriptor; usbd claims that interface for NE and calls attach. */
static int tb_xprobe(int dev, u64 *out)
{
	const u8 *i;

	if (tb)
		tb->xprobes++;
	i = ne_tb_claim_desc(dev);
	if (!i || !out)
		return -1;
	*out = (u64)(unsigned long)i;
	tb->xaccepts++;
	return 0;
}

static int tb_xattach(int dev)
{
	return ne_tb_attach(dev, 1);
}

static int tb_xdetach(int dev)
{
	ne_tb_detach(dev);
	return 0;
}

static const char tb_xname[] = "prismau";
static ne_ldd_ops tb_xops;

int ne_tb_register_extra(void)
{
	int r;

	if (!ne_tb_wanted())
		return 0;
	tb_xops.name = (u64)(unsigned long)tb_xname;
	tb_xops.probe = (u64)(void *)tb_xprobe;
	tb_xops.attach = (u64)(void *)tb_xattach;
	tb_xops.detach = (u64)(void *)tb_xdetach;
	r = ne_usbd_register_extra(&tb_xops);
	tb->xreg = (u32)r;
	return r;
}
