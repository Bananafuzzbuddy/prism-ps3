/* USB census for the OPL helpers (2026-12-01, a session; Bananafuzzbuddy: "make sure your logs detect the usb stuff so our A01 guy
 * can dump his controllers so we know what we need to look for").
 *
 * READ-ONLY: every USB device the PS3's PS2 emulator knows, read out of the emulator's own tables into this helper's
 * log (prism_lr.log / prism_a01.log, which Prism's log tool already copies). Per live device:
 *   usb <tag> <o|e><id> st <state> ad <addr> own <driver> rec <id> par <hub id> hp <hub port> ty <type> att <attached> ps2 <port>
 *   usd <tag> <o|e><id> <n> <the first n cached descriptor bytes, hex: device descriptor, then config / interface / ...>
 * Read st 8 = live, 1 = gone (a record outlives its device: judge by st and the descriptor, never by ty alone). The
 * descriptor's 16-bit fields read big-endian (idVendor = bytes 8..9), as the emulator's own classifier reads them.
 * own: hub / usbpad (the emulator's own PS2 pad: DS3) / bluetooth / ps3compatible (wheels, sticks) / sio3 (passed to the
 * PS2 side, where OPL's PADEMU or the game can see it) / none / other. ps2: the PS2 USB port the classifier gave it.
 *
 * Ported from lr/tree_g8's lr_g8.c census (the G8 probe, E01, console PASS 2026-12-01 20:29, a session), cut to what a
 * shipped helper can carry. Addresses: lr/re_notes/ps2emu_usb_device_records_2026-12-01.md. Every code word and TOC slot
 * the addresses come from is checked first (the sig table) and every pointer read from the emulator is range-checked
 * (ea_ok) before it is followed; any doubt turns the census off with one log line. No store outside this stage2's own
 * statics and its log, no malloc, no USB register access.
 *
 * When (on the disc-command thread, lr_poll): a full list at disc command 64 (devices plugged in before the start: ask a
 * tester to plug everything in first); then, every 32 commands, the devices whose record changed (appeared, gone, moved).
 * At most CEN_MAX_LINES lines in all: the helper's RAM log is LR_LOG_SZ = 12 KB and holds OPL's own diagnostics too
 * (a first version allowed 160 lines, ~25 KB: test_cen.py showed the log filling and dropping everything after it). */
#include <ps2emu/ps2emu.h>
#include <ps2emu/libc.h>
#include <ps2emu/io.h>
#include "lr.h"
#if defined(LR_GA) || defined(LR_GXA2) || defined(LR_GXHOLD)
#include <ps2emu/patch.h>	/* hook_function (the game-audio copier) */
#endif

#define CEN_MAX_LINES	32		/* usb + usd lines in all: ~3.5 KB of the 12 KB RAM log at most */
#define CEN_DESC	64		/* descriptor bytes logged per device */
#define CEN_DESC_BUF	0x200		/* each device's descriptor buffer */
#define CEN_DEV_SZ	0x170		/* device struct: +0 id, +0x28 owning LDD, +0x30 state, +0x31 address, +0x48 non-zero
					 * = present, +0x128 descriptor bytes, +0x130 their end */
#define CEN_REC_SZ	0x50		/* classifier record: +0 id (on acceptance), +0x20 parent, +0x24 hub port, +0x28 type,
					 * +0x29 state */
#define CEN_NID		32

#define RD8(a)		(*(volatile const u8 *)(u64)(a))
#define RD32(a)		(*(volatile const u32 *)(u64)(a))
#define RD64(a)		(*(volatile const u64 *)(u64)(a))

/* 12-03 night: LR_HS_ONLY=1 (the headset diagnostic helper) keeps only the prism_hs watcher below: the census
 * no longer fits beside it in the 64 KB window, and its lines filled the log before the game ran */
/* 12-09: LR_HUBFIX=1 (lr_hubfix.h) needs the sig check, the regions and R from here even in a release (LR_HS_ONLY) build;
 * the census itself stays out of those (#if !defined(LR_HS_ONLY) around it below) */
#if !defined(LR_HS_ONLY) || defined(LR_HUBFIX)
#if defined(PS2GXEMU)
/* ---- ps2_gxemu (E01, 4.93): lr_g8.c's constants and sig table (lr/g8/tools/g8_sigwords.py, 28 words, 7 slots) ---- */
#define CEN_HCCA_PTR	0x17752A8ULL	/* u64: EA of dev0 dma0; +0x170 holds the OHCI-side device array */
#define CEN_HCCA_ARR	0x170
#define CEN_EROOT_PTR	0x1775180ULL	/* u64: the EHCI side's root device (60); +0x38 its list (61, 62), next at +8 */
#define CEN_R		0x1779238ULL	/* the classifier's static struct R: NOT a pointer */
#define CEN_IMAGE_END	0x2BBAB28ULL
#define CEN_ID_LO	1
#define CEN_ID_HI	28		/* 29 OHCI-side structs (0..28) */
static const u32 cen_sig_at[] = {
	0x073030, 0x073034, 0x073040, 0x073048, 0x0758A8, 0x0758EC, 0x0758C0, 0x07576C, 0x0757A4, 0x0757B4,
	0x07579C, 0x0412E4, 0x07761C, 0x077E30, 0x077E84, 0x06DBD4, 0x06DBE0, 0x06DC08, 0x081FF0, 0x082014,
	0x082144, 0x082150, 0x082160, 0x082194, 0x082260, 0x0828A0, 0x082960, 0x1E48B0,
};
static const u32 cen_sig_is[] = {
	0x38000170, 0xe9429f38, 0xe9690170, 0xe9230048, 0x3800001d, 0xf8a90128, 0xf93d0170, 0xe9229f88, 0xeba29f38, 0xf81d0000,
	0xe9629f70, 0xe9660028, 0x2f800008, 0xe8630130, 0xe8830128, 0xe9229d70, 0xe86b0038, 0xe8630008, 0xe962a1b0, 0x39290090,
	0x987d0028, 0x800a349c, 0x801d0020, 0x981d0029, 0x801d0024, 0x38a03610, 0x90a93498, 0xe922e0b8,
};
static const u32 cen_slot_at[] = { 0x672480, 0x6724D0, 0x6724B8, 0x6722B8, 0x6726F8, 0x676600, 0x6765F8 };
static const u32 cen_slot_is[] = { 0x17752A8, 0x0677920, 0x1774EB0, 0x1775180, 0x1779238, 0x1774E88, 0x2B386F8 };
static const u64 cen_ldd[5] = { 0x32E1B8, 0x32A7A0, 0x33A6C8, 0x32A860, 0x32A800 };
#else
#include "lr_usbcen_hw.h"		/* ps2_emu (A01): constants, sig table, regions (lr/re_notes/... section 8) */
#endif
typedef char cen_sig_tables_match[(sizeof cen_sig_at == sizeof cen_sig_is && sizeof cen_slot_at == sizeof cen_slot_is) ? 1 : -1];
/* names in place, not a pointer table: start.S relocates only its reloc range, so a table of string pointers would keep
 * link-time addresses (0x0BADCAFE...) on the console. run_tests_opl's reloc audit caught the first version (12-01). */
static const char cen_ldd_n[5][14] = { "hub", "usbpad", "bluetooth", "ps3compatible", "sio3" };

static u8 cen_state;			/* 0 = not checked yet, 1 = on, 2 = off */
static u16 cen_lines;
static u32 cen_last[CEN_NID + 8];	/* per device: a hash of what its lines would say (0 = not seen) */

/* ------------------------------------------------------------------ checks */

static int cen_sig(void)
{
	unsigned i;

	for (i = 0; i < sizeof cen_sig_at / sizeof cen_sig_at[0]; i++)
		if (RD32(cen_sig_at[i]) != cen_sig_is[i])
		{
			lr_log("usb census off: code %x is %08x, 4.93 has %08x\n", cen_sig_at[i], RD32(cen_sig_at[i]), cen_sig_is[i]);
			return 0;
		}
	for (i = 0; i < sizeof cen_slot_at / sizeof cen_slot_at[0]; i++)
		if (RD64(cen_slot_at[i]) != cen_slot_is[i])
		{
			lr_log("usb census off: slot %x is %lx, 4.93 has %x\n", cen_slot_at[i], (unsigned long)RD64(cen_slot_at[i]),
				cen_slot_is[i]);
			return 0;
		}
	return 1;
}

typedef struct
{
	u64 lo, hi;
} cen_rng_t;

static cen_rng_t cen_rng[8];
static int cen_nrng;

static void rng_add(u64 lo, u64 size)
{
	if (cen_nrng >= 8 || !lo || !size || size > 0x1000000 || lo >= 0x100000000ULL)
		return;
	cen_rng[cen_nrng].lo = lo;
	cen_rng[cen_nrng].hi = lo + size;
	cen_nrng++;
}

#if defined(PS2GXEMU)
/* lr_g8.c's rule: the SB_USB DMA regions whose lpar the emulator itself uses as an EA (dev0 dma0..2, dev1 dma1..2), taken
 * from the device table each time (static, in the image) */
static void rng_build(void)
{
	lr_gx_usbdev *d = LR_DEVTAB;
	int i, j;

	cen_nrng = 0;
	for (i = 0; i < 2; i++)
	{
		u64 t = d[i].dma_desc;
		lr_gx_dma *m = (lr_gx_dma *)t;

		if (t < 0x10000 || t + d[i].n_dma * sizeof(lr_gx_dma) > CEN_IMAGE_END || d[i].n_dma > 8)
			continue;
		for (j = i ? 1 : 0; j < 3 && j < (int)d[i].n_dma; j++)
			rng_add(m[j].lpar, m[j].size);
	}
}
#else
/* the A01: the regions established in the RE note (lr_usbcen_hw.h) */
static void rng_build(void)
{
	unsigned i;

	cen_nrng = 0;
	for (i = 0; i < sizeof cen_hw_rng / sizeof cen_hw_rng[0] && cen_hw_rng[i][1]; i++)
		rng_add(cen_hw_rng[i][0], cen_hw_rng[i][1]);
}
#endif

static int ea_ok(u64 p, u64 n)
{
	int i;

	if (p + n < p)
		return 0;
	for (i = 0; i < cen_nrng; i++)
		if (p >= cen_rng[i].lo && p + n <= cen_rng[i].hi)
			return 1;
	return 0;
}

/* ------------------------------------------------------------------ the census */

#if defined(PS2GXEMU)
static u64 cen_r(void)
{
	return CEN_R;
}

#if !defined(LR_HS_ONLY)
static u64 cen_devs(void)
{
	u64 h = RD64(CEN_HCCA_PTR), b;

	if (!ea_ok(h, CEN_HCCA_ARR + 8))
		return 0;
	b = RD64(h + CEN_HCCA_ARR);
	return ea_ok(b, (CEN_ID_HI + 1) * CEN_DEV_SZ) ? b : 0;
}
#endif
#else
/* the A01 gate (RE note 8): the three values the inits write; until then the census waits. Never a value it read is
 * followed: the constants are used once the gate holds. */
static int cen_gate(void)
{
	return RD64(CEN_GATE_U) == 0x30000000ULL && RD64(CEN_GATE_R) == CEN_R_VALUE && RD64(CEN_GATE_DEVS) == CEN_DEVS_VALUE;
}

static u64 cen_r(void)
{
	return cen_gate() ? CEN_R_VALUE : 0;
}

#if !defined(LR_HS_ONLY)
static u64 cen_devs(void)
{
	return cen_gate() && ea_ok(CEN_DEVS_VALUE, (CEN_ID_HI + 1) * CEN_DEV_SZ) ? CEN_DEVS_VALUE : 0;
}
#endif
#endif

#if defined(LR_HUBFIX)
/* ---- 12-09: two hub devices on the PS2 side (lr_hubfix.h: why, what, and the only stores into the emulator's state).
 * Runs once per disc command after the sig check passed. The ED window = the model's IOP RAM as the hub model itself
 * maps a guest INT ED (re_notes/hwemu_usb_passthrough section 11.10): E01 4_0000_0000, A01 1_0000_0000, 2 MB each. */
#if defined(PS2GXEMU)
#define HF_ED_LO	0x400000000ULL
#else
#define HF_ED_LO	0x100000000ULL
#endif
#define HF_RD8(a)	RD8(a)
#define HF_RD32(a)	RD32(a)
#define HF_RD64(a)	RD64(a)
#define HF_WR8(a, v)	(*(volatile u8 *)(u64)(a) = (u8)(v))
#define HF_NOW()	lr_tb()
#define HF_HOLD		(70 * LR_TB_PER_MS)
#define HF_ED_OK(ea)	((ea) >= HF_ED_LO && (ea) + 16 <= HF_ED_LO + 0x200000ULL)
#define HF_LE32(w)	((((w) & 0xFFu) << 24) | (((w) & 0xFF00u) << 8) | (((w) >> 8) & 0xFF00u) | ((w) >> 24))
#define HF_WR64(a, v)	(*(volatile u64 *)(u64)(a) = (u64)(v))
#if defined(PS2GXEMU)
static u32 hf_nlog;		/* one line per store into the emulator's state ("hf a|d|e <n>"), at most 64 */
#define HF_LOG1(f, v)	do { if (hf_nlog < 64) { hf_nlog++; lr_log(f, v); } } while (0)
#else
#define HF_LOG1(f, v)	((void)0)	/* A01: no room (the census's own "chg" lines show the recs' states) */
#endif
#include "lr_hubfix.h"

#if defined(LR_DIAG_SLIM) && defined(PS2GXEMU)
/* 12-09 11:4x (a session), diagnostic only: trace the hub model's attach state per poll, BEFORE the fix acts. Logs only
 * what changed since the last poll: "x <ms> s<step> b<busy>" when anything changed, then one "  r<id> t<type> s<state>
 * p<parent> m<bitmap> a<n>" row per changed rec (a = hf_armed + 3 for a hub with an INT ED: 4 armed, 3 not armed,
 * 2 not a hub ED, 1 bad ED pointer; 0 = not a hub or no ED). Read only. Empty recs match the zeroed shadow: no row. Flushed to the file at most every 500 ms. Run 4 (11:33) showed the census stops at its 32-line
 * cap while the hubs are still at state 1, so where the second DS4's attach stops was not visible. */
static u8 tr_v[HF_IDMAX + 1][5];
static u8 tr_step = 0xFF;
static u32 tr_busy = 0xFFFFFFFFu, tr_lines;
static u64 tr_flush;
static u8 tr_dirty;	/* logged since the last flush: hubfix_poll flushes once 500 ms passed (run 6 lost a burst's end) */
static u8 dn_due;	/* hf_trace saw a type-6 rec change: hubfix_poll dumps the shadow state (dn_dump) */

static void hf_trace(u64 R)
{
	u32 i, hdr = 0, ms = (u32)(lr_tb() / LR_TB_PER_MS);
	u8 st = HF_RD8(R + HF_STEP);
	u32 b = HF_RD32(R + HF_BUSY);

	if (tr_lines >= 300)
		return;
	if (st != tr_step || b != tr_busy)
	{
		lr_log("x %u s%u b%u\n", ms, st, b);
		tr_step = st;
		tr_busy = b;
		tr_lines++;
		hdr = 1;
	}
	for (i = 1; i <= HF_IDMAX && tr_lines < 300; i++)
	{
		u64 r = HF_REC(R, i);
		u8 v[5];

		v[0] = HF_RD8(r + 0x28);
		v[1] = HF_RD8(r + 0x29);
		v[2] = (u8)HF_RD32(r + 0x20);
		v[3] = HF_RD8(r + 0x2C);
		v[4] = (u8)(v[0] == 1 && HF_RD64(r + 0x18) ? hf_armed(R, i) + 3 : 0);
		if (v[0] == tr_v[i][0] && v[1] == tr_v[i][1] && v[2] == tr_v[i][2] && v[3] == tr_v[i][3] && v[4] == tr_v[i][4])
			continue;
		if (!hdr)
		{
			lr_log("x %u s%u b%u\n", ms, st, b);
			tr_lines++;
			hdr = 1;
		}
		lr_log("  r%u t%u s%u p%u m%x a%u\n", i, v[0], v[1], v[2], v[3], v[4]);
		tr_lines++;
		tr_v[i][0] = v[0];
		tr_v[i][1] = v[1];
		tr_v[i][2] = v[2];
		tr_v[i][3] = v[3];
		tr_v[i][4] = v[4];
		if (v[0] == 6 && v[1] == 3)
			dn_due = 1;	/* a pass-through device was addressed: dump the shadow state below */
	}
	if (hdr)
		tr_dirty = 1;
}

/* 12-09 12:3x (a session), diagnostic only: the pass-through's shadow state, to see what breaks when the second pad runs
 * (run 7: every DS4 read rc 5 from about then on). "dn <ms> <why> h<head> f<free> eb<dma0 EA> ed<dma0 bus>", then one
 * "  n<node> k<key> i<id> v<+0x10> t<+0x14 | +0x15 << 8>" per used node (the list at R+0xA9C up to the free head
 * R+0x35D8, at most 8; RE 0x86B08 / 0x86D00: key = the guest ED's EA, +8 the rec id), per pass-through rec (type 6;
 * 14:5x: its raw "  r" line dropped for room) its current ED "  e<id> <ptr> <4 words>" when the
 * pointer is in R, a known region or the IOP window, that ED's head TD "  t" and up to 2 next EDs "  >". Words raw.
 * Read only. THE RAM LOG IS 12 KB FOR THE WHOLE SESSION (run 7 used 10.7 KB, ~5.3 KB before PADEMU ran) and a dump is
 * ~0.9 KB: so only in the game (PADEMU's record found, called at least once), at most 3 when a pass-through rec
 * reaches state 3 ("a"; 14:5x: was 2 + 1 'e' on a pad's first read error), each followed by an "rs" line. */
static u32 dn_na;
static u64 dn_t;
static u8 pd_seen;	/* pd_watch_slim has found PADEMU's record (the game, not OPL's menu) */

static int dn_okp(u64 R, u64 p, u64 n)
{
	return (p >= R && p + n <= R + 0x3700) || ea_ok(p, n) || HF_ED_OK(p);
}

/* a descriptor's bus address -> its EA: the walker's own translation (0x86ED0: bus = EA - *(u64)0x1774EB8 +
 * *(u64)0x1774ED8) on the little-endian word (14:40 run: the shadow descriptors are LE); see rs_ea */
#define DN_EB	0x1774EB8ULL
#define DN_ED	0x1774ED8ULL

/* 12-09 14:5x (a session), diagnostic only: the REAL controller's periodic schedule. E01HQ (14:40 run) showed the
 * second DS4's shadow IN ED (FA 6 EP 4) linked ahead of the first pad's EDs, not halted, not skipped, its head TD never
 * touched (CC 0xE), while its OUT ED's one TD completed. Is that IN ED reachable from the real HCCA, and is anything
 * else polling the same endpoint? OHCI0's MMIO base is the u64 at 0x17752B0 (MEASURED: init 0x75774 stores
 * 0x60000000; G8 note); HcRevision must read 0x10. The REGISTERS read big-endian with a plain load (lr.h lr_rd;
 * MEASURED 12-01 g8probe on this E01: "O0 rev 00000010 ... hcca c0000000"). Byte order in DMA memory (16:44 run
 * hf8_e01hq3: the LE-only walk found nothing): the HCCA and gxemu's static EDs sit in dev0 dma0 (lpar 0x80000000,
 * mapping flag 1) in the PPU's own order (gxemu stores a static's NextED with a plain stw at 0x86EE0; the end static
 * 0x80002280 reads 0x00004000 = the skip bit); the shadow EDs / TDs in dma2 (flag 2) are byte-swapped (0x86D44..).
 * So dma0 is read as is, the rest swapped; a pointer that fails in that order is tried in the other one, counted
 * in "x". Every one of the 32 interrupt slots is walked (at most 40 EDs
 * each); logs "rs <ms> <why> h<HcHCCA> c<HcPeriodCurrentED> f<HcFmNumber> x<swapped pointers> |" then, per distinct ED with FA != 0 (at
 * most 8, first seen first), " <FA>.<EP><c|o|i>@<EA low 16 bits>:<slots that reach it><q<CC of the head TD> | -0 empty>
 * <H halted | .><K skip bit | .>". A bad base / revision: "h0 c0 f<the base> |" and nothing walked. Read only.
 * At most 8 lines (trpd5). */
#define RS_BASE	0x17752B0ULL
static u32 rs_lines;

static u32 rs_x;

static __attribute__((noinline)) u32 rs_rd(u64 a)
{
	u32 w = HF_RD32(a);

	return (a >> 16) == 0x8000 ? w : HF_LE32(w);	/* dev0 dma0 as is, the rest swapped */
}

/* a bus pointer read in its region's byte order -> EA; if that fails, the other byte order (counted in rs_x) */
static __attribute__((noinline)) u64 rs_ea(u64 R, u32 le)
{
	u32 k;

	for (k = 0; k < 2; k++, le = HF_LE32(le))
	{
		u64 a = (u64)(le & ~0xFu) - HF_RD64(DN_ED) + HF_RD64(DN_EB);

		if (le && dn_okp(R, a, 16))
		{
			rs_x += k;
			return a;
		}
	}
	return 0;
}

static __attribute__((noinline, optimize("O1"))) void rs_walk(u64 R, char why)
{
	u64 b = HF_RD64(RS_BASE), h, e, ea[8];
	u32 s, k, j, n = 0, w, cnt[8];

	if (rs_lines >= 8)	/* 12-10 trpd5: 8 (was 12; hf9 used 11.7 of the 12 KB log) */
		return;
	rs_lines++;
	w = b == 0x60000000ULL && (HF_RD32(b) & 0xFF) == 0x10 ? HF_RD32(b + 0x18) : 0;	/* registers: big-endian */
	h = rs_ea(R, w);
	rs_x = 0;
	for (s = 0; s < 32 && h && dn_okp(R, h, 0x80); s++)
		for (k = 0, e = rs_ea(R, rs_rd(h + 4 * s)); k < 40 && e; k++, e = rs_ea(R, rs_rd(e + 12)))
		{
			if (!(rs_rd(e) & 0x7F))
				continue;	/* a static (FA 0) */
			for (j = 0; j < n && ea[j] != e; j++)
				;
			if (j == n && n < 8)
			{
				ea[n++] = e;
				cnt[j] = 0;
			}
			if (j < n)
				cnt[j]++;
		}
	lr_log("rs %u %c h%x c%x f%x x%u |", (u32)(lr_tb() / LR_TB_PER_MS), why, w, w ? HF_RD32(b + 0x1C) : 0,
		w ? HF_RD32(b + 0x3C) & 0xFFFF : (u32)b, rs_x);
	for (k = 0; k < n; k++)
	{
		u32 d0 = rs_rd(ea[k]), tp = rs_rd(ea[k] + 4), hp = rs_rd(ea[k] + 8);
		u64 t = (hp & ~0xFu) != (tp & ~0xFu) ? rs_ea(R, hp) : 0;

		lr_log(" %u.%u%c@%x:%u%c%x%c%c", d0 & 0x7F, (d0 >> 7) & 0xF, "coic"[(d0 >> 11) & 3], (u32)ea[k] & 0xFFFF, cnt[k],
			t ? 'q' : '-', t ? rs_rd(t) >> 28 : 0, hp & 1 ? 'H' : '.', d0 & 0x4000 ? 'K' : '.');
	}
	lr_log("\n");
}

static __attribute__((noinline, optimize("O1"))) void dn_dump(u64 R, char why)
{
	u64 p, fr;
	u32 i, k;

	if (dn_na >= 3)	/* 14:5x: 3 'a' (game boot, the game's IOP reboot x2), no 'e' (an unplug's errors are expected) */
		return;
	dn_na++;
	dn_t = lr_tb();
	p = HF_RD32(R + 0xA9C);
	fr = HF_RD64(R + 0x35D8);
	lr_log("dn %u %c h%x f%x\n", (u32)(lr_tb() / LR_TB_PER_MS), why, (u32)p, (u32)fr);	/* eb/ed dropped (trpd4, room):
													 * 16:44 run: 80000000 / c0000000 */
	for (k = 0; k < 8 && p && p != fr && dn_okp(R, p, 0x18); k++)
	{
		lr_log("  n%x k%x i%u v%x t%x\n", (u32)p, (u32)HF_RD64(p), HF_RD32(p + 8), HF_RD32(p + 0x10),
			(u32)HF_RD8(p + 0x14) | (u32)HF_RD8(p + 0x15) << 8);
		p = HF_RD32(p + 0xC);
	}
	for (i = 1; i <= HF_IDMAX; i++)
	{
		u64 r = HF_REC(R, i), e;

		if (HF_RD8(r + 0x28) != 6)
			continue;
		e = HF_RD64(r + 8);
		if (!dn_okp(R, e, 16))
		{
			lr_log("  e%u %lx -\n", i, (unsigned long)e);
			continue;
		}
		lr_log("  e%u %lx %x %x %x %x\n", i, (unsigned long)e, HF_RD32(e), HF_RD32(e + 4), HF_RD32(e + 8), HF_RD32(e + 12));
		p = rs_ea(R, rs_rd(e + 8));	/* the ED's head TD: its CC is in word 0 */
		if (p)
			lr_log("  t %lx %x %x %x %x\n", (unsigned long)p, HF_RD32(p), HF_RD32(p + 4), HF_RD32(p + 8), HF_RD32(p + 12));
		for (k = 0; k < 2 && (p = rs_ea(R, rs_rd(e + 12))) != 0 && p != e; k++)	/* the next EDs in its list */
		{
			e = p;
			lr_log("  > %lx %x %x %x %x\n", (unsigned long)e, HF_RD32(e), HF_RD32(e + 4), HF_RD32(e + 8), HF_RD32(e + 12));
		}
	}
	rs_walk(R, why);
	tr_dirty = 1;
}

/* 12-09 11:5x (a session), diagnostic only: PADEMU's own record "PRISMPD1" (apply_prism.py p5/p7; the E01H carrier's
 * PADEMU has it) read out of IOP RAM: did PADEMU take the second DS4? Scans 256 KB of the 2 MB IOP RAM per poll for
 * copies (live + stale), keeps up to 4, follows the one with the highest call count. Logs
 * "pd <ms> c<calls> f<flags> st<status> rx<reports> e<rxerr> sw<hand-overs>" when flags / status / rxerr / sw change,
 * else every 3 s while rx moves. flags = en0 en1 on0 on1 inited mtap (bits 0-5) | cfg0 << 8 | cfg1 << 16; status =
 * ds34pad[0].status | ds34pad[1].status << 8. Read only, at most 120 lines. */
#define PD_MAG(a)	(RD32(a) == 0x50524953 && RD32((a) + 4) == 0x4d504431)	/* "PRIS" "MPD1" */
#ifndef PD_SCAN
#define PD_SCAN	0x40000		/* IOP-RAM bytes scanned per poll (LR_PD_SCAN: PC tests only) */
#endif
static u64 pd_a[4], pd_pos, pd_tlog;
static int pd_n;
static u32 pd_v[5], pd_lines, pd_pp[8];

static u32 pd_rd(u64 a)
{
	u32 w = RD32(a);

	return HF_LE32(w);
}

/* 12-09 12:3x: the E01HQ carrier's record adds per pad, at +0x58: rx[2], err[2] (count | rc << 16), tx[2] (LED / rumble
 * OUT completions | rc << 16), rearm[2]; logged after "|" as "<rx0>/<rx1> e<err0>/<err1> t<tx0>/<tx1> a<re0>/<re1>"
 * (an older carrier's record is shorter: those words are then whatever follows it). A line now comes when flags /
 * status / sw / an error code change or a pad's first report or error arrives, else at most every 2 s while counts
 * move (run 7's rc 5 stream used 97 lines in 30 s; 14:5x: every 8 s). A line with a change is followed by an "rs"
 * line (rs_walk). At most 32 lines. */
static void pd_watch_slim(u64 R)
{
	u64 a, end = pd_pos + PD_SCAN, at = 0;
	u32 v[5], c, best = 0, rx, pp[8];
	int k, ch;

	for (a = pd_pos; a < end; a += 4)
		if (PD_MAG(HF_ED_LO + a))
		{
			for (k = 0; k < pd_n && pd_a[k] != HF_ED_LO + a; k++)
				;
			if (k == pd_n && pd_n < 4)
				pd_a[pd_n++] = HF_ED_LO + a;
		}
	pd_pos = end >= 0x200000 ? 0 : end;
	if (!pd_pos)	/* a full pass done: forget copies that are gone (an IOP reboot reloads PADEMU elsewhere) */
	{
		for (k = 0; k < pd_n; )
		{
			if (PD_MAG(pd_a[k]))
				k++;
			else
				pd_a[k] = pd_a[--pd_n];
		}
	}
	for (k = 0; k < pd_n; k++)
		if (PD_MAG(pd_a[k]) && (!at || pd_rd(pd_a[k] + 8) > best))
			at = pd_a[k], best = pd_rd(pd_a[k] + 8);
	if (!at || pd_lines >= 40)	/* 12-10 trpd5: 40 lines ~3.8 KB (hf9: the 32 ran out at the replug; E01HS's heal outcomes are st changes) */
		return;
	c = pd_rd(at + 0x08);
	if (c && !pd_seen)	/* 14:5x: only a record PADEMU has called (run 14:40: a stale c0 copy at OPL's menu spent a dump) */
	{
		pd_seen = 1;
		dn_due = 0;	/* a menu-time state 3 is stale now: the game's own attaches trigger the dumps */
	}
	v[0] = pd_rd(at + 0x20);	/* flags */
	v[1] = pd_rd(at + 0x4C);	/* st */
	v[2] = pd_rd(at + 0x54);	/* rxerr */
	v[3] = pd_rd(at + 0x2C);	/* sw[4] */
	rx = pd_rd(at + 0x50);
	for (k = 0; k < 8; k++)
		pp[k] = pd_rd(at + 0x58 + 4 * (u64)k);
	ch = v[0] != pd_v[0] || v[1] != pd_v[1] || v[3] != pd_v[3] || (v[2] >> 16) != (pd_v[2] >> 16) || !v[2] != !pd_v[2];
	for (k = 0; k < 6; k++)
		if (k < 2 ? !pp[k] != !pd_pp[k] : (pp[k] >> 16) != (pd_pp[k] >> 16) || !pp[k] != !pd_pp[k])
			ch = 1;
	if (!ch && ((rx == pd_v[4] && v[2] == pd_v[2] && pp[2] == pd_pp[2] && pp[3] == pd_pp[3]) ||
		lr_tb() - pd_tlog < 20000 * LR_TB_PER_MS))	/* 12-10 trpd5: 20 s (8 s spent 15 of hf9's 32 on counts) */
		return;
	pd_tlog = lr_tb();
	lr_log("pd %u c%u f%x st%x rx%u e%x sw%x | %u/%u e%x/%x t%x/%x a%u/%u\n", (u32)(lr_tb() / LR_TB_PER_MS), c, v[0], v[1],
		rx, v[2], v[3], pp[0], pp[1], pp[2], pp[3], pp[4], pp[5], pp[6], pp[7]);
	pd_lines++;
#if !defined(LR_GXA2) && !defined(LR_GXHOLD)	/* the hold builds: no room for the schedule walk ("rs" lines) */
	if (R && ch && pd_seen)
		rs_walk(R, 'p');
#endif
	for (k = 0; k < 4; k++)
		pd_v[k] = v[k];
	pd_v[4] = rx;
	for (k = 0; k < 8; k++)
		pd_pp[k] = pp[k];
	tr_dirty = 1;
}
#if defined(LR_GXPROBE)
/* 12-11 (gxprobe, lr/opl/gxprobe/README.md), diagnostic only, read only: the DS4 freeze at OPL's launch reset (5 of 5 with the
 * DS4 in before the pick) hangs while gxemu's child-attach script runs (busy R+0x35F4 = the DS4's rec id), and the helper
 * gets no poll after the IOP stops issuing disc commands. So at EVERY poll while busy != 0 one line, when anything but the
 * pause counter changed since the last one, flushed at once:
 *   "g <ms> s<step R+0x3603> b<busy> c<countdown R+0x35F0> n<R+0x34B0..B3 bytes> i<R+0x3604> r<R+0x40> k<pause count
 *    u64 0x6EB520, low 32> h<parent rec +8 low 32>/<+0x18 low 32>/<+0x29>/<+0x2C>"
 * (parent = the busy rec's +0x20; RE: lr/re_notes/gxemu_intdis_cleanup_2026-12-11.md). At most 48 lines. */
#if !defined(LR_GXA1)
#define GP_PAUSE_CNT	0x6EB520ULL
static u32 gp_lines, gp_last[8];

static __attribute__((noinline)) void gp_poll(u64 R)
{
	u32 v[8], i, d = 0;
	u32 b = HF_RD32(R + HF_BUSY);
	u64 pr;

	if (!b || b > HF_IDMAX || gp_lines >= 48)
		return;
	i = HF_RD32(HF_REC(R, b) + 0x20);
	pr = HF_REC(R, i <= HF_IDMAX ? i : 0);
	v[0] = HF_RD8(R + HF_STEP) | b << 8;
	v[1] = HF_RD32(R + 0x35F0);
	v[2] = HF_RD32(R + 0x34B0);
	v[3] = HF_RD8(R + 0x3604) | HF_RD32(R + 0x40) << 8;
	v[4] = (u32)HF_RD64(pr + 8);
	v[5] = (u32)HF_RD64(pr + 0x18);
	v[6] = HF_RD8(pr + 0x29) | HF_RD8(pr + 0x2C) << 8;
	for (i = 0; i < 7; i++)
		if (v[i] != gp_last[i])
			d = 1, gp_last[i] = v[i];
	if (!d)
		return;
	lr_log("g %u s%u b%u c%u n%x i%u r%x k%x h%x/%x/%u/%x\n", (u32)(lr_tb() / LR_TB_PER_MS), v[0] & 0xFF, b, v[1], v[2],
		v[3] & 0xFF, v[3] >> 8, (u32)RD64(GP_PAUSE_CNT), v[4], v[5], v[6] & 0xFF, v[6] >> 8);
	gp_lines++;
	lr_log_flush();
}
#endif /* !LR_GXA1 */
#endif /* LR_GXPROBE */
#endif /* LR_DIAG_SLIM && PS2GXEMU */
/* 12-12 LR_GXHOLD = the hold alone, for release: no "a2" / "g" lines, only "a2: hooked" at entry. LR_GXA2 = hold + lines
 * (helper gxa3: the console pass 2026-12-12_103953_freeze_A3). */
#if defined(LR_GXA2) || defined(LR_GXHOLD)
#if defined(LR_GA) && (defined(LR_GXA2) || defined(LR_PB_DIAG))
#error "with LR_GA the hold runs in the copier's own hook of 0x87A60 (ga_walker): LR_GXHOLD only, not LR_PB_DIAG"
#endif
#if defined(LR_GXA2) && defined(LR_GXHOLD)
#error "LR_GXA2 already holds: use one of LR_GXA2, LR_GXHOLD"
#endif
/* 12-12 (A2, lr/opl/gxprobe/A1_DESIGN.md): A1 polled from disc commands and never saw R+0x34B1 > 0 (run A1). The pass
 * 0x87A60 itself is hooked instead, at stage2 entry (the LR_GA copier's hook point, proven on the E01 12-04). Its tail
 * (0x88040) re-attaches only with B1 > 0, busy 0 and the countdown R+0x35F0 at 0; the tail is the countdown's only
 * reader. So from poll 513 on the countdown is put back to 0x32 (gxemu's own value) BEFORE every pass, on the thread that
 * runs the tail: no re-attach can start, a cleanup in mid-pass included. 15 s after the first pass that sees B1 > 0
 * with busy 0 the stores stop: gxemu counts its 50 passes down and re-attaches by itself.
 * The hook only sets words (no log call on that thread); the polls print them, flushed at once, on a state change and
 * once a second while holding:
 *   "a2 <ms> s<state 0 armed, 1 holding, 2 released> t<ms since the hold began> w<stores> n<R+0x34B0..B3> b<busy> p<polls>
 *    q<all passes> r<R+0x40> i<R+0x3604> c<countdown>"
 * 12-12 (A3 = A2 + this): also after the release, every 5 s, 12 lines: r 0 = the game has no USB driver running (PADEMU off);
 * i stuck at 1 = its interrupt is never acknowledged: either way the pass leaves before the tail. */
#define A2_PASS		0x87A60
#define A2_HOLD_MS	15000
#define A2_COUNT	0x32
#if !defined(LR_GA)
typedef u64 (*a2_h_t)(u64, u64, u64, u64);
static const u32 a2_head[5] = { 0xf821ff61, 0x7c0802a6, 0xfbc10090, 0xebc2a1b0, 0xf80100b0 };
static f_desc_t a2_o;
#endif
#if defined(LR_GXA2)
static volatile u32 a2_armed, a2_state, a2_w, a2_q;	/* armed: the polls; state, w, t0: the hook */
static volatile u64 a2_t0;
static u32 a2_said = 9, a2_post;
static u64 a2_last;
#else
static volatile u32 a2_armed, a2_state;	/* armed: the polls; state, t0: the hook */
static volatile u64 a2_t0;
#endif

/* before every pass, on gxemu's own thread: from a2_pass, or from ga_walker in an LR_GA (release) build */
static __inline__ __attribute__((always_inline)) void a2_hold(void)
{
#if defined(LR_GXA2)
	a2_q++;
#endif
	if (a2_armed && a2_state != 2)
	{
		if (a2_state == 0 && HF_RD8(CEN_R + 0x34B1) && !HF_RD32(CEN_R + HF_BUSY))
		{
			a2_t0 = lr_tb();
			a2_state = 1;
		}
		if (a2_state == 1 && lr_tb() - a2_t0 >= A2_HOLD_MS * LR_TB_PER_MS)
			a2_state = 2;
		else
		{
			*(volatile u32 *)(u64)(CEN_R + 0x35F0) = A2_COUNT;
#if defined(LR_GXA2)
			a2_w++;
#endif
		}
	}
}

#if !defined(LR_GA)
PS2EMU_HOOKED_FUNCTION(u64, a2_pass, (u64 a, u64 b, u64 c, u64 d))
{
	a2_hold();
	return ((a2_h_t)(void *)&a2_o)(a, b, c, d);
}

void lr_a2_install(void)
{
	int k;

	for (k = 0; k < 5; k++)
		if (((u32 *)(u64)A2_PASS)[k] != a2_head[k])
		{
			lr_log("a2: word %d differs, not hooked\n", k);
			return;
		}
	hook_function(A2_PASS, a2_pass, &a2_o);
	lr_log("a2: hooked\n");
}
#endif /* !LR_GA */

#if defined(LR_GXA2)
static __attribute__((noinline)) void a2_poll(u64 R, u32 polls)
{
	u32 st;
	u64 now = lr_tb();

	if (polls <= 512)
		return;
	a2_armed = 1;
	st = a2_state;
	if (st == a2_said && (st == 0 || (st == 2 && a2_post >= 12) || now - a2_last < (st == 1 ? 1000 : 5000) * LR_TB_PER_MS))
		return;
	if (st == 2)
		a2_post++;
	a2_said = st;
	a2_last = now;
	lr_log("a2 %u s%u t%u w%u n%x b%u p%u q%u r%x i%u c%u\n", (u32)(now / LR_TB_PER_MS), st, st ? (u32)((now - a2_t0) / LR_TB_PER_MS) : 0,
		a2_w, HF_RD32(R + 0x34B0), HF_RD32(R + HF_BUSY), polls, a2_q, HF_RD32(R + 0x40), HF_RD8(R + 0x3604), HF_RD32(R + 0x35F0));
	lr_log_flush();
}
#endif /* LR_GXA2 */
#endif /* LR_GXA2 || LR_GXHOLD */
#if defined(LR_DIAG_SLIM) && defined(PS2GXEMU)
#if defined(LR_GXPROBE)
#if defined(LR_GXA1)
/* 12-11 (A1 H-pend, lr/opl/gxprobe/A1_DESIGN.md): the freeze needs the DS4 re-attached to the booting game IOP (gxemu's
 * pass tail 0x88040 starts it when R+0x34B1 > 0, busy 0, countdown 0); a DS4 plugged later is fine. So after p512, at
 * every poll with busy 0 and B1 > 0, B1 is stored here and written 0 (only the IntDisable cleanup sets it, only the tail
 * consumes it); 15 s after the first such poll, with busy 0, B1 = the recs still marked +0x29 == 1. Lines:
 *   "a1 see <ms> p<polls> n<B0..B3> b<busy>"  the first 4 polls that see B1 > 0 (held or not)
 *   "a1 hold <ms> p<polls> n<B0..B3>"         the window opens (first write)
 *   "a1 go <ms> p<polls> w<writes> r<restored>"  release */
#define A1_HOLD_MS	15000
static u32 a1_polls, a1_writes, a1_see;
static u8 a1_state;	/* 0 armed (after p512), 1 holding, 2 done */
static u64 a1_t0;

static __attribute__((noinline)) void a1_poll(u64 R)
{
	u32 b = HF_RD32(R + HF_BUSY), n = HF_RD32(R + 0x34B0), i, k = 0;
	u8 p = HF_RD8(R + 0x34B1);

	if (a1_polls <= 512 || a1_state == 2)
		return;
	if (p && a1_see < 4)
	{
		a1_see++;
		lr_log("a1 see %u p%u n%x b%u\n", (u32)(lr_tb() / LR_TB_PER_MS), a1_polls, n, b);
		lr_log_flush();
	}
	if (b)
		return;
	if (p)
	{
		if (!a1_state)
		{
			a1_state = 1;
			a1_t0 = lr_tb();
			lr_log("a1 hold %u p%u n%x\n", (u32)(a1_t0 / LR_TB_PER_MS), a1_polls, n);
			lr_log_flush();
		}
		if (HF_RD32(R + HF_BUSY) == 0)	/* re-checked just before the store */
		{
			HF_WR8(R + 0x34B1, 0);
			a1_writes++;
		}
	}
	if (a1_state == 1 && lr_tb() - a1_t0 >= A1_HOLD_MS * LR_TB_PER_MS)
	{
		for (i = 1; i <= HF_IDMAX; i++)
			if (HF_RD32(HF_REC(R, i)) && HF_RD8(HF_REC(R, i) + 0x29) == 1)
				k++;
		if (k && !HF_RD8(R + 0x34B1))
			HF_WR8(R + 0x34B1, k);
		a1_state = 2;
		lr_log("a1 go %u p%u w%u r%u\n", (u32)(lr_tb() / LR_TB_PER_MS), a1_polls, a1_writes, k);
		lr_log_flush();
	}
}
#endif /* LR_GXA1 */
#endif /* LR_GXPROBE */
#endif

static void hubfix_poll(void)
{
	u64 R = cen_r();

#if defined(PS2HWEMU)
	rng_build();
	if (!ea_ok(R, 0x3700))	/* as the census: the A01's R is only touched inside a known region */
		return;
#endif
#if defined(LR_DIAG_SLIM) && defined(PS2GXEMU)
	if (R)
		hf_trace(R);
	pd_watch_slim(R);
#if defined(LR_GXPROBE)
#if !defined(LR_GXA1)	/* the A1 build: no room for both; its own "a1" lines and the x / r rows show the script */
	if (R)
		gp_poll(R);
#endif
#if defined(LR_GXA1)
	if (R)
		a1_poll(R);
#endif
#elif !defined(LR_GXHOLD)	/* (the hold build: no room for dn_dump either) */
	if (R && dn_due && pd_seen)	/* held until the game's PADEMU is found: a menu-time state 3 dumps at game start */
	{
		dn_due = 0;
		dn_dump(R, 'a');
	}
#endif
	if (tr_dirty && lr_tb() - tr_flush > 500 * LR_TB_PER_MS)
	{
		tr_flush = lr_tb();
		tr_dirty = 0;
		lr_log_flush();
	}
#endif
	if (R)
		hubfix(R);
}
#endif

#if !defined(LR_HS_ONLY)
static void hexs(char *out, u64 a, u32 n)
{
	u32 i;

	for (i = 0; i < n; i++)
	{
		u8 v = RD8(a + i);
		int hi = v >> 4, lo = v & 15;

		out[2 * i] = (char)(hi < 10 ? '0' + hi : 'a' + hi - 10);
		out[2 * i + 1] = (char)(lo < 10 ? '0' + lo : 'a' + lo - 10);
	}
	out[2 * n] = 0;
}

/* One device: its two lines when `all` or when what they would say changed. slot: its cen_last index. */
static void cen_dev(const char *tag, char side, u32 id, u64 p, u64 R, int slot, int all)
{
	char hx[2 * CEN_DESC + 1];
	u64 own = RD64(p + 0x28), buf = RD64(p + 0x128), end = RD64(p + 0x130), rec = 0;
	u32 n = 0, h = 0x811c9dc5, i, ps2 = 0;
	int k = -1;

	if (R && id < 128)
		rec = R + 0x90 + (u64)id * CEN_REC_SZ;
	if (end > buf && end - buf <= CEN_DESC_BUF)
		n = (u32)(end - buf);
	if (n > CEN_DESC)
		n = CEN_DESC;
	if (n && !ea_ok(buf, n))
		n = 0;
	for (i = 0; i < 5; i++)
		if (own == cen_ldd[i])
			k = (int)i;
	if (R && RD32(R + 0x34A0) == id)
		ps2 = 1;
	else if (R && RD32(R + 0x34A4) == id)
		ps2 = 2;

	h = (h ^ RD8(p + 0x30) ^ ((u32)RD8(p + 0x31) << 8) ^ ((u32)(k + 1) << 16) ^ (ps2 << 20)) * 0x01000193;
	if (rec)
		h = (h ^ RD32(rec) ^ (RD32(rec + 0x24) << 8) ^ ((u32)RD8(rec + 0x28) << 16) ^ ((u32)RD8(rec + 0x29) << 24)) * 0x01000193;
	for (i = 0; i < n; i++)
		h = (h ^ RD8(buf + i)) * 0x01000193;
	h |= 1;
	if (!all && cen_last[slot] == h)
		return;
	cen_last[slot] = h;
	if (cen_lines + 2 > CEN_MAX_LINES)
		return;
	cen_lines += 2;

	if (rec)
		lr_log("usb %s %c%u st %u ad %u own %s rec %u par %u hp %u ty %u att %u ps2 %u\n", tag, side, id, RD8(p + 0x30),
			RD8(p + 0x31), k >= 0 ? cen_ldd_n[k] : own ? "other" : "none", RD32(rec), RD32(rec + 0x20), RD32(rec + 0x24),
			RD8(rec + 0x28), RD8(rec + 0x29), ps2);
	else
		lr_log("usb %s %c%u st %u ad %u own %s rec - ps2 %u\n", tag, side, id, RD8(p + 0x30), RD8(p + 0x31),
			k >= 0 ? cen_ldd_n[k] : own ? "other" : "none", ps2);
	if (n)
	{
		hexs(hx, buf, n);
		lr_log("usd %s %c%u %u %s\n", tag, side, id, n, hx);
	}
	else
		lr_log("usd %s %c%u 0 - (%lx..%lx)\n", tag, side, id, (unsigned long)buf, (unsigned long)end);
}

static void census(const char *tag, int all)
{
	u64 R = cen_r(), b;
	u32 id;
	int seen = 0;

	rng_build();
#if defined(PS2HWEMU)
	if (!ea_ok(R, 0x3700))	/* the A01's R is a fixed mapping, not in the image: only read inside a known region */
		R = 0;
#endif
	b = cen_devs();
	if (!b)
	{
		if (all)
			lr_log("usb %s: the device array is not in a known region, not read\n", tag);
		return;
	}
	for (id = CEN_ID_LO; id <= CEN_ID_HI; id++)
	{
		u64 p = b + (u64)id * CEN_DEV_SZ;

		/* listed when used at all: +0x30 state (8 live, 1 gone; the A01 note: +0x48 alone is not safe, detach zeroes
		 * it and its id 29 never gets one), +0x48 (lr_g8.c's console-proven E01 test), or seen before (a departure) */
		if (RD8(p + 0x30) > 1 || RD64(p + 0x48) || cen_last[id])	/* 1 = idle: an init may set it on every slot */
		{
			cen_dev(tag, 'o', id, p, R, (int)id, all);
			seen++;
		}
	}
#if defined(CEN_EROOT_PTR)
	{
		u64 r = RD64(CEN_EROOT_PTR), nd;
		int k;

		if (ea_ok(r, CEN_DEV_SZ))
		{
			nd = RD64(r + 0x38);
			for (k = 0; k < 6 && nd && ea_ok(nd, CEN_DEV_SZ); k++, nd = RD64(nd + 8))
			{
				cen_dev(tag, 'e', RD32(nd), nd, R, CEN_NID + k, all);
				seen++;
			}
		}
	}
#endif
	if (all)
		lr_log("usb %s: %d devices, %u lines so far, %d regions\n", tag, seen, cen_lines, cen_nrng);
}
#endif /* !LR_HS_ONLY: the census */
#endif /* !LR_HS_ONLY || LR_HUBFIX */

/* 12-09: LR_DIAG_SLIM leaves out the headset watcher (the IOP scan for PRISMHS1 and its "hs" lines): a two-hub USB pad
 * diagnostic needs none of it, and it is most of what keeps census + LR_HUBFIX out of the 64 KB window */
#if defined(PS2GXEMU) && !defined(LR_DIAG_SLIM)
/* ---- prism_hs counters (12-03, a session): OPL's headset module (lr/opl/prism_hs) keeps a struct in IOP RAM behind the
 * magic "PRISMHS1" (lr/opl/prism_hs/hs_stats.h: 19 u32 after it, little-endian). The E01 maps IOP RAM at EA
 * 0x4_0000_0000 (re_notes/headset_in_emulator 1.1). Read-only: a word-aligned scan of the 2 MB for the magic until one
 * is found (every 512 disc commands), then every 128 a line when an event counter moved (a cycle of the dongle or of
 * the game's driver, an error, a rate), or every 1024 anyway; at most HS_MAX_LINES lines.
 * 12-04 (a session), watch build (LR_HS_ONLY) only: PADEMU's freeze record "PRISMPD1" (apply_prism.py "p5", 20 words)
 * is found by the same scan and goes into the same ring ("pd#" records), every 5 s. prism_bd_ig's heartbeat
 * (PRISM_BD_HEARTBEAT) reads a sector about every 1.5 s while the game reads nothing, so the ring keeps going through a
 * freeze (this runs only on disc commands). */
#define HS_IOP		0x400000000ULL
#define HS_IOP_SZ	0x200000ULL
#define HS_STEP		0x40000ULL	/* scanned per call: 64K words, so a disc command waits well under a millisecond */
#define HS_NAT		3		/* live record plus stale copies left by the IOP loader */
#if defined(LR_REL)
static u64 ga_scan_pos, ga_scan_tb;
#else
#define HS_NW		31		/* "PRISMHS2" (12-03 night): 31 words; "PRISMHS1": the first 19 */
#if defined(LR_HS_ONLY)
#define HS_READ		HS_NW
#define PD_NW		20		/* "PRISMPD1" (12-04) */
#else
#define HS_STEP_NOW(p)	(!((p) & 63))
#define HS_READ		19		/* the full build (census + watcher) has no room for more: 19 words of either */
#endif
#define HS_MAX_LINES	30
/* 12-03 night: the log filled before SOCOM's mission (the census and snapshots take the 12 KB), so the hs lines
 * never reached the part that mattered. A ring of records in the log FILE's unused span (the RAM log is 0..0x3000,
 * the tail record 0xF000): every 5 s while a copy is found, whatever the line cap, so the last ~7 minutes survive. */
#define HS_RING_OFF	0x4000
#define HS_RING_REC	0x200
#define HS_RING_N	88		/* 0x4000 + 88 * 0x200 = 0xF000 */
#define HS_RING_MS	5000		/* a file write on the disc-command path: rare (the opl tail is once a minute) */
static u64 hs_at[HS_NAT], hs_pos;
static int hs_nat;
static u32 hs_prev[HS_NW], hs_lastlog;
#if defined(LR_HS_ONLY)
/* 12-04: a scan step every 64 commands OR every 0.5 s (a frozen game reads ~1 sector a second: the heartbeat) */
#define HS_STEP_NOW(p)	(!((p) & 63) || lr_tb() - hs_scan_tb >= 500ULL * LR_TB_PER_MS)
#if defined(LR_GA)
#define GA_MISSING	(ga_cn == 0)
#else
#define GA_MISSING	0
#endif
static u64 hs_scan_tb;
static u64 hs_ring_tb, pd_at[HS_NAT];
static u32 hs_ring_seq;
static int pd_nat;
#endif
static u16 hs_lines;

static u32 hs_rd(u64 a)
{
	u32 w = RD32(a);

	return (w >> 24) | ((w >> 8) & 0xff00) | ((w << 8) & 0xff0000) | (w << 24);
}

/* 0: not a copy, else its word count */
static int hs_magic(u64 a)
{
	if (RD32(a) != 0x50524953)			/* "PRIS" */
		return 0;
	return RD32(a + 4) == 0x4d485331 ? 19 : RD32(a + 4) == 0x4d485332 ? HS_READ : 0;	/* "MHS1" / "MHS2" */
}

#if defined(LR_HS_ONLY)
#if defined(LR_GA)
#define pd_magic(a)	0	/* the game-audio build has no room for PADEMU's record (headset games) */
#else
static int pd_magic(u64 a)
{
	return RD32(a) == 0x50524953 && RD32(a + 4) == 0x4d504431;	/* "PRIS" "MPD1" */
}
#endif

#endif /* LR_HS_ONLY */
#endif /* !LR_REL */

#if defined(LR_HS_ONLY)
/* keep a newly found copy unless it is already listed (a rescan finds the old ones again) */
static int ws_add(u64 *at, int *nat, u64 a)
{
	int k;

	for (k = 0; k < *nat; k++)
		if (at[k] == a)
			return 0;
	if (*nat >= HS_NAT)
		return 0;
	at[(*nat)++] = a;
	return 1;
}

#if !defined(LR_REL)
/* static: a 512-byte record is not put on the disc-command caller's stack. tag 'h' = prism_hs, 'p' = PADEMU */
static void hs_ring(const char *tag, u32 polls, const u32 *v, int nw)
{
	static char rec[HS_RING_REC];
	int n, i, fd;

	memset(rec, 0, sizeof(rec));
	n = lr_fmt(rec, sizeof(rec) - 1, "%s#%u t%u p%u w%d:", tag, hs_ring_seq, (u32)(lr_tb() / LR_TB_PER_MS),
		polls, nw);
	for (i = 0; i < nw && n < (int)sizeof(rec) - 12; i++)
		n += lr_fmt(rec + n, sizeof(rec) - 1 - n, " %x", v[i]);
	rec[n < (int)sizeof(rec) - 1 ? n : (int)sizeof(rec) - 2] = '\n';
	fd = ufs_open(0, LR_LOG_FILE);
	if (fd < 0)
		return;
	if (hs_ring_seq == 0 && lr_file_size(fd) >= HS_RING_OFF + HS_RING_N * HS_RING_REC)
	{
		/* 12-04: the first record of this start clears the ring, so no record of an earlier run is left in it (run 2's
		 * log still held run 1's four records) */
		static char zero[HS_RING_REC];

		for (i = 1; i < HS_RING_N; i++)
			ufs_write(fd, HS_RING_OFF + (u64)i * HS_RING_REC, zero, HS_RING_REC);
	}
	if (lr_file_size(fd) >= HS_RING_OFF + HS_RING_N * HS_RING_REC)
		ufs_write(fd, HS_RING_OFF + (u64)(hs_ring_seq % HS_RING_N) * HS_RING_REC, rec, HS_RING_REC);
	ufs_close(fd);
	hs_ring_seq++;
}

#if !defined(LR_GA)
/* PADEMU's record: the copy whose call counter is highest (the live one moves, a load buffer's stays 0) */
static void pd_watch(u32 polls)
{
	u32 v[PD_NW], best = 0;
	u64 at = 0;
	int i, k;

	for (k = 0; k < pd_nat; k++)
		if (!at || hs_rd(pd_at[k] + 8) > best)
			at = pd_at[k], best = hs_rd(pd_at[k] + 8);
	if (!at || !pd_magic(at))
		return;
	for (i = 0; i < PD_NW; i++)
		v[i] = hs_rd(at + 8 + 4 * i);
#if defined(LR_PD_PROBE)
	{
		/* 12-04 night, lr/re_notes/gxemu_usb_passthrough_stall_2026-12-04.md section 7, probes 1-3: plain reads of
		 * words the emulator's own PPU code reads (no device registers). Splits the Bully freeze's explanations: a stale
		 * shadow ED (A: the HCCA EA), the IRQ-in-flight flag stuck (B: R+0x3604), the PPU holding the IOP's SPU
		 * paused (C: the pause counter's rate, the state word) */
		u32 w[PD_NW + 11];
		u64 p1, p2;
		u32 nz = 0, last = 0;

		for (i = 0; i < PD_NW; i++)
			w[i] = v[i];
		w[PD_NW + 0] = RD32(0x6EB524);			/* pause counter (u64 at 0x6EB520), low word */
		p1 = *(volatile const u64 *)0x6EB580ULL;
		p2 = (p1 >= 0x10000 && p1 < 0x2BD0000 && !(p1 & 7)) ? *(volatile const u64 *)p1 : 0;
		if (p2 >= 0x40000000ULL && p2 < 0x40400000ULL)
			for (k = 0; k < 64; k++)
				if ((last = RD32(p2 + 0x2D0D0)) != 0)
					nz++;
		w[PD_NW + 1] = nz | last << 16 | (p2 ? 0 : 0x80000000u);	/* nonzero of 64 samples | last << 16 | no LS */
		w[PD_NW + 2] = RD32(0x1779238 + 0x3600);	/* R: CLF/BLF counts at +1/+2, then +0x3604 IRQ in flight */
		w[PD_NW + 3] = RD32(0x1779238 + 0x3604);
		w[PD_NW + 4] = RD32(0x1779238 + 0x40);		/* run flag */
		w[PD_NW + 5] = RD32(0x1779238 + 0x34B0);	/* device count (+0x34B3 inside), then disabled */
		w[PD_NW + 6] = RD32(0x1779238 + 0x34B4);
		w[PD_NW + 7] = RD32(0x1779238 + 0xC);		/* IntStatus, IntEnable (the model's) */
		w[PD_NW + 8] = RD32(0x1779238 + 0x10);
		w[PD_NW + 9] = RD32(0x1779238 + 0x34CC);	/* HCCA EA (u64 at +0x34C8), low word */
		w[PD_NW + 10] = RD32(0x1779238 + 0x35F0);	/* attach serialiser */
		hs_ring("pd", polls, w, PD_NW + 11);
		return;
	}
#endif
	hs_ring("pd", polls, v, PD_NW);
}
#endif
#endif /* !LR_REL */
#endif /* LR_HS_ONLY */

/* 12-04 11:3x: OFF unless LR_AU_PROBE. On the E01 the first P1 read of EA 0x10_0000_0000 (the old probe) coincided with
 * the whole emulator stopping (run pd1_bully_run1: game healthy at 5450.8 s, P1 due ~5451 s, no ring record or heartbeat
 * after, the DS3 could not reach the PS menu). The second static pass (re_notes/gxemu_game_audio_source_2026-12-04.md)
 * finds "spu2 pcm" mapped exactly like "iop ram", so the cause is OPEN.
 *
 * 12-04 afternoon (a session), the probes R0..R5 of that note, in time order after the helper's first call (au_t0):
 *   R0-R2 at once: data words of the emulator's own tables (region entries, software SLB, SPU2 descriptor) into the log.
 *   R3 at 120 s: SPE 1's LOCAL STORE through the window the emulator's own PPU code uses (0x4000_0000 + spe << 19:
 *       the loader 0x544B8 stores the SPU image there, 0x54468 / 0x5447C write NPC / RunCntl at +0x40000, 0x54380 loads
 *       SPU_Status): the current staging-struct index (LS 0x1D680) and struct 0's state word (LS 0x1C400).
 *   R4 at 125..150 s, every 5 s: the 4 state words and the first words of the newest finished struct's L and R planes.
 *   R5 at 210 s: ONE word of "spu2 pcm" (EA 0x10_0000_0000), the old suspect, last so it cannot cost the R3 / R4 data.
 * A crash must say which read did it: each risky read has an "armed" record written to the log FILE 30 s before (so it
 * is flushed by then) and an "ok" record right after (au_rec: 16 records of 0x100 at 0x3000, the span the RAM log never
 * reaches). Read only; no store anywhere but this helper's statics and its log file. */
#if defined(LR_HS_ONLY) && defined(LR_AU_PROBE)
#define AU_LS		0x40080000ULL	/* SPE 1 (spu2) local store, PPU window */
#define AU_REC_SZ	0x100
static u8 au_stage;
static u64 au_t0;
static char au_buf[AU_REC_SZ];

/* au_buf (formatted, NUL padded) -> record slot k of the log file, and the RAM log */
static void au_rec(int k)
{
	int fd = ufs_open(0, LR_LOG_FILE);

	lr_log("%s\n", au_buf);
	if (fd < 0)
		return;
	if (lr_file_size(fd) >= 0x4000)
		ufs_write(fd, 0x3000 + (u64)(k & 15) * AU_REC_SZ, au_buf, AU_REC_SZ);
	ufs_close(fd);
}

static void au_fmt(const char *fmt, u32 a, u32 b, u32 c, u32 d)
{
	memset(au_buf, 0, sizeof(au_buf));
	lr_fmt(au_buf, sizeof(au_buf) - 1, fmt, a, b, c, d);
}

static void au_probe(u32 polls)
{
	u64 now = lr_tb();
	u32 dt, idx, k, st[4], nw = 0;
	int n;

	if (!au_t0)
		au_t0 = now;
	dt = (u32)((now - au_t0) / LR_TB_PER_MS);
	if (au_stage == 0)
	{
		/* R0: region entries iop ram / spu2 pcm (+0x18, +0x1C, +0x20) and their ra entries (+8 RA low word, +0x10 size) */
		au_fmt("au R0 iop %x %x %x ra %x", RD32(0x32D6C0), RD32(0x32D6C4), RD32(0x32D6C8), RD32(0x32DCB4));
		au_rec(0);
		au_fmt("au R0 pcm %x %x %x ra %x", RD32(0x32D7B0), RD32(0x32D7B4), RD32(0x32D7B8), RD32(0x32DC54));
		au_rec(1);
		/* R1: software SLB entries (RS, RB; ESID = RB >> 28) for ESIDs 4..7, 0x40, 0x60, 0x100 */
		for (k = 0; k < 0x22; k++)
		{
			u64 rb = RD64(0x2A60 + 0x10 * k + 8), es = rb >> 28;

			if (es == 0x40 || es == 0x60 || es == 0x100 || (es >= 4 && es <= 7))
			{
				au_fmt("au R1 slb %u esid %x rs %x rb %x", k, (u32)es, (u32)RD64(0x2A60 + 0x10 * k), (u32)rb);
				lr_log("%s\n", au_buf);
			}
		}
		/* (R2, the SPU2 descriptor, dropped for room: it only re-checks the static reading) */
		au_stage = 1;
		return;
	}
	if (au_stage == 1 && dt >= 90000)
	{
		au_fmt("au R3 armed %u ms p%u: SPE1 LS load next", dt, polls, 0, 0);
		au_rec(3);
		au_stage = 2;
		return;
	}
	if (au_stage == 2 && dt >= 120000)
	{
		idx = RD32(AU_LS + 0x1D680);
		au_fmt("au R3 ok %u ms: idx %x st0 %x", dt, idx, RD32(AU_LS + 0x1C400), 0);
		au_rec(4);
		au_stage = 3;
		return;
	}
	if (au_stage >= 3 && au_stage < 9 && dt >= 120000 + 5000 * (u32)(au_stage - 2))
	{
		u64 b;

		idx = RD32(AU_LS + 0x1D680);
		for (k = 0; k < 4; k++)
			st[k] = RD32(AU_LS + 0x1C000 + 0x480 * k + 0x400);
		for (k = 0; k < 4; k++)	/* the newest finished struct before the current one */
			if (st[(idx + 3 - k) & 3] >= 2)
			{
				nw = (idx + 3 - k) & 3;
				break;
			}
		b = AU_LS + 0x1C000 + 0x480 * nw;
		au_fmt("au R4 %u ms idx %x st %x s%x L", dt, idx, st[0] | st[1] << 8 | st[2] << 16 | st[3] << 24, nw);
		n = 0;
		while (au_buf[n])
			n++;
		for (k = 0; k < 6; k++)
			n += lr_fmt(au_buf + n, AU_REC_SZ - 1 - n, " %08x", RD32(b + 4 * k));
		lr_fmt(au_buf + n, AU_REC_SZ - 1 - n, " R %08x %08x", RD32(b + 0x80), RD32(b + 0x84));
		au_rec(2 + au_stage);
		au_stage++;
		return;
	}
	if (au_stage == 9 && dt >= 180000)
	{
		au_fmt("au R5 armed %u ms: pcm load next", dt, 0, 0, 0);
		au_rec(12);
		au_stage = 10;
		return;
	}
	if (au_stage == 10 && dt >= 210000)
	{
		au_fmt("au R5 ok %u ms: pcm %08x", dt, RD32(0x1000000000ULL), 0, 0);
		au_rec(13);
		au_stage = 11;
	}
}
#endif

#if defined(LR_GA)
/* ---- 12-04 (a session; Bananafuzzbuddy: "let's move on to getting all audio now"): GAME AUDIO into the headset. ----
 * Source: the SPU2 SPU's staging structs in SPE 1's local store, read through the window the emulator's own PPU code
 * uses (0x4000_0000 + spe << 19; MEASURED on the E01 12-04 13:2x, probe R3 / R4: loads work, data smooth s16 BE).
 * Struct k (k = 0..3) at LS 0x1C000 + k * 0x480: 4 blocks of 0x100 = 64 L samples then 64 R samples, s16 big-endian;
 * LS 0x1D680 = the struct being filled (re_notes/gxemu_game_audio_source_2026-12-04.md). NEVER EA 0x10_0000_0000 (no
 * segment: it stopped the emulator twice).
 * Sink: prism_hs's "PRISMGA1" ring in IOP RAM (lr/opl/prism_hs/hs_ga.h), found by the disc-command scan; little-endian.
 * Clock: the OHCI frame walker 0x87A60 (OPD 0x64EC18, ~1 kHz; its only bl caller 0x76CE8 is in the OHCI0 handler) is
 * hooked at stage2 entry (lr_opl.c, LR_GA). Each tick: when the index moves, the finished struct is copied, ONE block
 * (64 frames) per tick, so no tick does more than ~128 loads; the hs_ga.h rules: magic and self, beat must move
 * (prism_hs's speaker requests; quiet 20 ms -> not ours, stop), samples first, then wr. Fill servo on the last block:
 * one frame dropped or repeated per struct (5.33 ms) outside TARGET +- 512. */
#define GA_LS		0x40080000ULL
#define GA_WALKER	0x87A60
#define GA_N		2048		/* hs_ga.h HS_GA_N */
#define GA_TARGET	768		/* hs_ga.h HS_GA_TARGET */
#define GA_BUF		64		/* hs_ga.h: buf after the magic and 14 words */
static const u32 ga_head[5] = { 0xf821ff61, 0x7c0802a6, 0xfbc10090, 0xebc2a1b0, 0xf80100b0 };
static f_desc_t ga_o;
static u64 ga_at, ga_c[HS_NAT];	/* the live ring; the candidates the disc-command scan found (an IOP reboot leaves old ones) */
static int ga_cn;
static u32 ga_cb[HS_NAT], ga_idx = 0xffffffffu, ga_quiet, ga_wr, ga_src, ga_blk = 4;
static int ga_favg = 16 * GA_TARGET;	/* the smoothed fill x 16 */
#if !defined(LR_REL)
static u32 ga_n[6];		/* structs copied, frames dropped, frames repeated, structs skipped, quiet ticks, max tick (tb) */
#endif

static u32 ga_le(u32 w)
{
	return (w >> 24) | ((w >> 8) & 0xff00) | ((w << 8) & 0xff0000) | (w << 24);
}

#define GA_W(a, v)	(*(volatile u32 *)(u64)(a) = (v))

static int ga_magic(u64 a)
{
	return RD32(a) == 0x50524953 && RD32(a + 4) == 0x4d474131 && ga_le(RD32(a + 8)) == (u32)(a - HS_IOP);	/* "PRISMGA1", self */
}

/* frames [ga_wr, ga_wr + n) of the ring: block b of struct s (n < 64: its last frames dropped; > 64: the last one
 * repeated). 12-04 ga3: the console's ga2 read every LS word twice with 32-bit loads (128 per block) and its ticks cost
 * up to 266 us, which slowed the game in title screens and cutscenes: now 32 doubleword loads per block, each word once */
static void ga_block(u64 g, u32 s, u32 b, u32 n)
{
	u64 src = GA_LS + 0x1C000 + 0x480 * s + 0x100 * b;
	u16 l[64], r[64];
	u32 i;

	for (i = 0; i < 16; i++)
	{
		u64 a = RD64(src + 8 * i), c = RD64(src + 0x80 + 8 * i);	/* 4 L / 4 R samples, big-endian */

		l[4 * i] = (u16)(a >> 48), l[4 * i + 1] = (u16)(a >> 32), l[4 * i + 2] = (u16)(a >> 16), l[4 * i + 3] = (u16)a;
		r[4 * i] = (u16)(c >> 48), r[4 * i + 1] = (u16)(c >> 32), r[4 * i + 2] = (u16)(c >> 16), r[4 * i + 3] = (u16)c;
	}
	for (i = 0; i < n; i++)
	{
		u32 j = i < 64 ? i : 63;

		/* the IOP reads s16 little-endian L, R: bytes Llo Lhi Rlo Rhi */
		GA_W(g + GA_BUF + 4 * ((ga_wr + i) % GA_N),
			((u32)(l[j] & 0xff) << 24) | ((u32)(l[j] >> 8) << 16) | ((u32)(r[j] & 0xff) << 8) | (r[j] >> 8));
	}
	ga_wr += n;
	__asm__ volatile("sync");
	GA_W(g + 16, ga_le(ga_wr));		/* wr after the samples */
}

#if defined(LR_MV)
/* 12-04 (Bananafuzzbuddy: "when i push the ps button and that menu screen that pulls up, let's add a setting that let's me adjust
 * the volume for mic in, audio in, and adjust mic out"): headset levels in the emulator's own PS-button menu, route F of
 * lr/re_notes/gxemu_ps_menu_2026-12-04.md (Bananafuzzbuddy chose it 12-04 21:2x: "footer line for now then a real headset page
 * later"). The menu's footer label "Charge Level" (string id 15: not one of the 29 baked labels, so it is drawn through
 * the getter 0x156FA8) shows "Mic 8". While the menu's top page is open (page word 0x235C0B4 == 1, which reads none of
 * these keys: they belong to the Software Manual page), L1 / R1 pick Mic / Chat / Game and Left / Right change it, 0..10,
 * 8 = as is. ga_tick writes the levels into prism_hs's live record: mic_gain +52, chat_gain +32, gain +28 (hs_ga.h).
 * Button words (pad poll 0x15669C, per PS3 pad 0..6, the PS2 pad bit layout active-high: d-pad in the low byte, L1 0x400,
 * R1 0x800, PS 0x10000): 0x231AEDC = pressed this frame. The menu's owning pad is the word at 0x235C0BC (0xFF = any). */
#define MV_GETTER	0x156FA8
#define MV_TICK		0x168434
#define MV_PAGE		0x235C0B4
#define MV_PORT		0x235C0BC
#define MV_PRESS	0x231AEDC
static const u32 mv_ghead[5] = { 0xe942c3c8, 0xe902c3c0, 0x812a0000, 0x552b103a, 0x55203032 };
static const u32 mv_thead[5] = { 0xe962c7d8, 0x7c0802a6, 0xf821ff41, 0xdbc100b0, 0xdbe100b8 };
static const u16 mv_q12[11] = { 0, 512, 1024, 1536, 2048, 2560, 3072, 3584, 4096, 6144, 8192 };
static const char mv_nm[3][5] = { "Mic", "Chat", "Game" };	/* chars, not pointers: stage2 relocation */
static f_desc_t mv_go, mv_to;
static u8 mv_lv[3] = { 8, 8, 8 };	/* Mic, Chat, Game */
static u8 mv_sel;
static char mv_txt[8];
#if !defined(LR_REL)
static u32 mv_n[2];			/* getter calls for id 15; key steps */
#endif

static void mv_text(void)
{
	const char *n = mv_nm[mv_sel];
	int i = 0, v = mv_lv[mv_sel];

	while (*n)
		mv_txt[i++] = *n++;
	mv_txt[i++] = ' ';
	if (v >= 10)
	{
		mv_txt[i++] = '1';
		v -= 10;
	}
	mv_txt[i++] = (char)('0' + v);
	mv_txt[i] = 0;
}

/* the live record: the three levels (stores only, every tick: a new prism_hs after an IOP reboot gets them too) */
static void mv_put(u64 g)
{
	GA_W(g + 52, ga_le(mv_q12[mv_lv[0]]));
	GA_W(g + 32, ga_le(mv_q12[mv_lv[1]]));
	GA_W(g + 28, ga_le(mv_q12[mv_lv[2]]));
}

typedef u64 (*mv_g_t)(u64);
typedef u64 (*mv_t_t)(u64, u64, u64, u64);

PS2EMU_HOOKED_FUNCTION(u64, mv_getter, (u64 id))
{
	u32 i = (u32)id;

	/* 12-08: the footer (0x15C150) shows 15 "Charge Level", or 16 "Charging" / 19 "Charge Complete" / 17 "Charging
	 * Failed" by the pad's status byte (0xEE / 0xEF / 0xF1): all four become the line, so a charging pad keeps it.
	 * Only the footer asks for these ids (its getter 0xA1E34 -> 0x156FA8; no other getter call passes 16, 17, 19). */
	if (i == 15 || i == 16 || i == 17 || i == 19)
	{
#if !defined(LR_REL)
		mv_n[0]++;
#endif
		return (u64)mv_txt;
	}
	return ((mv_g_t)(void *)&mv_go)(id);
}

PS2EMU_HOOKED_FUNCTION(u64, mv_tick, (u64 a, u64 b, u64 c, u64 d))
{
	u64 r = ((mv_t_t)(void *)&mv_to)(a, b, c, d);
	u32 f, p = 0, k;

	if (RD32(MV_PAGE) != 1)
		return r;
	f = RD32(MV_PORT);
	for (k = 0; k < 7; k++)
		if (f > 6 || k == f)
			p |= RD32(MV_PRESS + 4 * k);
	if (!(p & 0xCA0) || (p & 0x10000))
		return r;
	if (p & 0x400)
		mv_sel = mv_sel ? mv_sel - 1 : 2;
	if (p & 0x800)
		mv_sel = mv_sel < 2 ? mv_sel + 1 : 0;
	if ((p & 0x80) && mv_lv[mv_sel])
		mv_lv[mv_sel]--;
	if ((p & 0x20) && mv_lv[mv_sel] < 10)
		mv_lv[mv_sel]++;
#if !defined(LR_REL)
	mv_n[1]++;
#endif
	mv_text();
	return r;
}

#if defined(LR_PB)
/* 12-08 (Bananafuzzbuddy: "fix the volume line and ds4 ps button"): the DS4's PS button under PADEMU (Todoist 6j6vMfVx9VXhMF8V).
 * PADEMU passes the DS4 to the PS2 side, so the emulator never sees its PS button. OPL's PADEMU publishes it, with the
 * DS4's buttons in the PS2 layout, in "PRISMPS2" (opl_patch/apply_prism.py); this wraps the emulator's pad reader
 * 0x7ECA8(port, buf) (only caller: the per-frame poll 0x15669C, display thread; re_notes/gxemu_ps_button_2026-12-03.md).
 * For port 0, while a DS4 reports: the port reads connected (an empty port already holds the stock idle record from
 * 0x7F0A8, so the poll's 3-frame connect history is met), buf[0x1A] = 0xFF while PS is held (the poll makes it 0x10000
 * and the stock menu code opens on the release), and while the menu is open the DS4's buttons are ANDed into buf[3..4]
 * (active low), so a DS4-only console can drive the menu. A record counts only while its words move (the DS4 report
 * counter): a stale copy from an earlier IOP session never does. */
#define PB_READ		0x7ECA8
#define PB_MENU2	0x235C0B0
static const u32 pb_head[5] = { 0xf821ff81, 0x7c0802a6, 0xe922a068, 0xf8010090, 0x78602ea4 };
static f_desc_t pb_o;
static u64 pb_c[HS_NAT];
static int pb_cn;
static u32 pb_last[HS_NAT];
static u8 pb_quiet[HS_NAT];
static u8 pb_live;
/* m12 (E01 12-08 m11d trace: the menu opened, then on its first top-page frame the tick closed it from 0x1691D4,
 * because 0x15622C(F) = bit F of the pad driver's connected mask (0x79B80) was 0: port 0 has no real pad). The menu's
 * own check is hooked (callers: 0x166BD4 and 0x1689D8, menu code only): port 0 counts while the DS4 reports. */
#define PB_CONN		0x15622C
static const u32 pc_head[5] = { 0xf821ff71, 0x7c0802a6, 0xfba10078, 0x7c7d1b78, 0xf80100a0 };
static f_desc_t pc_o;
typedef u64 (*pc_t)(u64);

PS2EMU_HOOKED_FUNCTION(u64, pb_conn, (u64 port))
{
	if ((u32)port == 0 && pb_live)
		return 1;
	return ((pc_t)(void *)&pc_o)(port);
}

static int pb_magic(u64 a)
{
	return RD32(a) == 0x50524953 && RD32(a + 4) == 0x4d505332 && ga_le(RD32(a + 8)) == (u32)(a - HS_IOP);	/* "PRISMPS2", self */
}

/* the sum of a record's four words (it moves with every report); *or = the OR of its valid ones */
static u32 pb_sum(u64 a, u32 *or)
{
	u32 w, sum = 0, o = 0;
	int s;

	for (s = 0; s < 4; s++)
	{
		w = ga_le(RD32(a + 12 + 4 * s));
		sum += w;
		if (w & 2)
			o |= w;
	}
	*or = o;
	return sum;
}

/* a new record starts as not moving */
static void pb_new(int k)
{
	u32 o;

	pb_last[k] = pb_sum(pb_c[k], &o);
	pb_quiet[k] = 255;
}

/* bit 1: a DS4 reports; bit 0: PS held; bits 8..23: its buttons (PS2 layout, pressed = 1) */
static u32 pb_state(void)
{
	u32 st = 0, o, sum;
	int k;

	for (k = 0; k < pb_cn; k++)
	{
		if (!pb_magic(pb_c[k]))
		{
			pb_cn = 0;		/* an IOP reboot: ga_scan finds the new one */
			return 0;
		}
		sum = pb_sum(pb_c[k], &o);
		if (sum != pb_last[k])
		{
			pb_last[k] = sum;
			pb_quiet[k] = 0;
		}
		else if (pb_quiet[k] < 255)
			pb_quiet[k]++;
		if (pb_quiet[k] < 30)		/* about half a second without a report: not live */
			st |= o;
	}
	return st & 0xFFFF03u;
}

typedef u64 (*pb_t)(u64, u64);

#if defined(LR_PB_DIAG)
/* 12-08 diag (m10 on the E01: DS4 PS opens the menu, it closes at once): every menu page change with its caller, and
 * port 0's state whenever it changes, into the RAM log; lr_usbcen_poll flushes it to the file */
#define PD_SETPAGE	0x1652D0
static const u32 pd_head[5] = { 0xe942caf0, 0x7c0802a6, 0xf821ff71, 0xfbc10080, 0x7c9e2378 };
static f_desc_t pd_o;
static u32 pd_n, pd_fr, pd_v[4];
static u8 pd_dirty;
typedef u64 (*pd_t)(u64, u64);

PS2EMU_HOOKED_FUNCTION(u64, pd_page, (u64 page, u64 b))
{
	u64 lr = *(u64 *)(*(u64 *)__builtin_frame_address(0) + 32);

	if (pd_n < 400)
	{
		pd_n++;
		pd_dirty = 1;
		lr_log("pg f%u %x,%x from %x C%x E%x\n", pd_fr, (u32)page, (u32)b, (u32)lr, RD32(MV_PAGE), RD32(PB_MENU2));
	}
	return ((pd_t)(void *)&pd_o)(page, b);
}

static void pd_frame(u32 st, u64 r, const u8 *b)
{
	u32 v[4];
	int k, ch = 0;

	pd_fr++;
	v[0] = RD32(MV_PAGE) | RD32(PB_MENU2) << 8 | RD32(MV_PORT) << 16;
	v[1] = RD32(0x231AEF8);
	v[2] = st;
	v[3] = (u32)r | (u32)b[0x1A] << 24;
	for (k = 0; k < 4; k++)
		if (v[k] != pd_v[k])
		{
			pd_v[k] = v[k];
			ch = 1;
		}
	if (ch && pd_n < 400)
	{
		pd_n++;
		pd_dirty = 1;
		lr_log("pb f%u CEF %x cur0 %x st %x r/h/m/1A %x b34 %02x%02x\n", pd_fr, v[0], v[1], v[2], v[3], b[3], b[4]);
	}
}
#define PD_FRAME(st, r, b)	pd_frame(st, r, b)
#else
#define PD_FRAME(st, r, b)
#endif

PS2EMU_HOOKED_FUNCTION(u64, pb_read, (u64 port, u64 buf))
{
	u64 r = ((pb_t)(void *)&pb_o)(port, buf);
	u8 *b = (u8 *)buf;
	u32 st, open;

	if ((u32)port != 0 || !pb_cn)
		return r;
	st = pb_state();
	pb_live = (u8)((st >> 1) & 1);
	open = RD32(MV_PAGE) || RD32(PB_MENU2);
	if (!(st & 2))
	{
		PD_FRAME(st, r, b);
		return r;
	}
	if (!(u32)r)
	{
		b[0x1E] = 1;
		r = 1;
	}
	if (open)
	{
		b[3] &= (u8)~(st >> 8);
		b[4] &= (u8)~(st >> 16);
	}
	if (st & 1)
		b[0x1A] = 0xFF;
	PD_FRAME(st, r, b);
	return r;
}
#endif
#endif

static void ga_tick(void)
{
#if defined(LR_PB_DIAG)
	return;		/* 12-08 diag build: no game audio copier (room for the menu trace) */
#endif
	u64 g = 0;
	u32 b, idx, fill, i;
	int k;

	for (k = 0; k < ga_cn; k++)		/* the live ring = the candidate whose beat moves */
	{
		if (!ga_magic(ga_c[k]))
		{
			ga_cn = 0;		/* an IOP reboot: the scan looks again */
			ga_at = 0;
			ga_idx = 0xffffffffu;
			ga_blk = 4;
			return;
		}
		b = RD32(ga_c[k] + 12);
		if (b != ga_cb[k])
		{
			ga_cb[k] = b;
			if (!g)
				g = ga_c[k];
		}
	}
	if (g)
	{
		if (g != ga_at)
		{
			ga_at = g;
			ga_idx = 0xffffffffu;
			ga_blk = 4;
		}
		ga_quiet = 0;
	}
	else if (!ga_at || ++ga_quiet > 20)
	{
#if !defined(LR_REL)
		ga_n[4]++;			/* no speaker request for 20 ms: not streaming, or not ours any more */
#endif
		ga_idx = 0xffffffffu;
		ga_blk = 4;
		return;
	}
	g = ga_at;
#if defined(LR_MV)
	mv_put(g);
#endif
	if (ga_blk < 4)
	{
		u32 nf = 64;

		fill = ga_wr - ga_le(RD32(g + 20));
		if (ga_blk == 3)
		{
			/* ga3: the struct's last block steers. The fill swings +-384 with prism_hs's 8 ms requests, so it is
			 * smoothed (1/16 per struct, ~85 ms) and up to 4 frames (1.6 %) are dropped or repeated per struct */
			int k;

			ga_favg += (int)fill - ga_favg / 16;
			k = (ga_favg / 16 - GA_TARGET) / 96;
			if (k > 4)
				k = 4;
			if (k < -4)
				k = -4;
			nf = (u32)(64 - k);
#if !defined(LR_REL)
			if (k > 0)
				ga_n[1] += (u32)k;
			else
				ga_n[2] += (u32)-k;
#endif
		}
		ga_block(g, ga_src, ga_blk, nf);
		ga_blk++;
		return;
	}
	idx = RD32(GA_LS + 0x1D680) & 3;
	if (ga_idx > 3)
	{
		/* (re)start: GA_TARGET frames of silence ahead of the reader, then follow the index */
		ga_wr = ga_le(RD32(g + 20));
		for (i = 0; i < GA_TARGET; i++)
			GA_W(g + GA_BUF + 4 * ((ga_wr + i) % GA_N), 0);
		ga_wr += GA_TARGET;
		__asm__ volatile("sync");
		GA_W(g + 16, ga_le(ga_wr));
		ga_idx = idx;
		return;
	}
	if (idx == ga_idx)
		return;
	fill = ga_wr - ga_le(RD32(g + 20));
	ga_src = ga_idx;			/* the struct the SPU just finished */
	ga_idx = (ga_idx + 1) & 3;
	if (fill > GA_N - 512)
	{
#if !defined(LR_REL)
		ga_n[3]++;
#endif
		return;				/* the reader is far behind: skip this struct */
	}
#if !defined(LR_REL)
	ga_n[0]++;
#endif
	ga_blk = 1;				/* block 0 now, 1..3 on the next ticks */
	ga_block(g, ga_src, 0, 64);
}

typedef u64 (*ga_h_t)(u64, u64, u64, u64);

PS2EMU_HOOKED_FUNCTION(u64, ga_walker, (u64 a, u64 b, u64 c, u64 d))
{
	u64 r;

#if defined(LR_GXHOLD)
	a2_hold();	/* 12-12: the DS4's launch re-attach, held before the pass (its tail starts it) */
#endif
	r = ((ga_h_t)(void *)&ga_o)(a, b, c, d);
#if !defined(LR_REL)
	u64 t = lr_tb();
#endif

	ga_tick();
#if !defined(LR_REL)
	t = lr_tb() - t;
	if (t > ga_n[5])
		ga_n[5] = (u32)t;
#endif
	return r;
}

/* lr_opl.c at stage2 entry (LR_GA builds only): the walker hooked if it is the code this was written for */
int lr_usbcen_install(void)
{
	int k;

	for (k = 0; k < 5; k++)
		if (((u32 *)(u64)GA_WALKER)[k] != ga_head[k])
		{
#if !defined(LR_REL)
			lr_log("ga: walker word %d is %08x, not %08x: nothing hooked\n", k, ((u32 *)(u64)GA_WALKER)[k], ga_head[k]);
#endif
			return -1;
		}
#if !defined(LR_PB_DIAG)
	hook_function(GA_WALKER, ga_walker, &ga_o);
#endif
#if !defined(LR_REL)
	lr_log("ga: walker hooked\n");
#endif
#if defined(LR_MV)
	{
		/* the emulator addresses go through a register the compiler cannot see into: written plainly, ppu-gcc folded
		 * them into ONE TOC constant &mv_ghead - 0x156FA8 (0x0BADCAFD...), which start.S does not relocate (it fixes
		 * only 0x0BADCAFE-tagged quads), and the model faulted. harness.reloc_audit now flags such constants. */
		const u32 *eg = (const u32 *)(u64)MV_GETTER, *et = (const u32 *)(u64)MV_TICK;

		__asm__ volatile("" : "+r"(eg), "+r"(et));
		for (k = 0; k < 5; k++)
			if (eg[k] != mv_ghead[k] || et[k] != mv_thead[k])
				return 0;	/* not the code this was written for: no menu line, the copier stays */
	}
	mv_text();
	hook_function(MV_GETTER, mv_getter, &mv_go);
	hook_function(MV_TICK, mv_tick, &mv_to);
#if defined(LR_PB)
	{
		const u32 *er = (const u32 *)(u64)PB_READ;

		__asm__ volatile("" : "+r"(er));
		for (k = 0; k < 5; k++)
			if (er[k] != pb_head[k])
				return 0;	/* not the code this was written for: no DS4 PS button */
	}
	{
		const u32 *ec = (const u32 *)(u64)PB_CONN;

		__asm__ volatile("" : "+r"(ec));
		for (k = 0; k < 5; k++)
			if (ec[k] != pc_head[k])
				return 0;
	}
	hook_function(PB_READ, pb_read, &pb_o);
	hook_function(PB_CONN, pb_conn, &pc_o);
#if defined(LR_PB_DIAG)
	{
		const u32 *ep = (const u32 *)(u64)PD_SETPAGE;

		__asm__ volatile("" : "+r"(ep));
		for (k = 0; k < 5; k++)
			if (ep[k] != pd_head[k])
				return 0;
	}
	hook_function(PD_SETPAGE, pd_page, &pd_o);
	lr_log("pb diag: hooks in\n");
	pd_dirty = 1;
#endif
#endif
#endif
	return 0;
}
#endif

#if defined(LR_REL)
/* Find only PRISMGA1, which the copier needs to locate the live IOP ring. */
static void ga_scan(u32 polls)
{
	u64 now = lr_tb();
	u64 a, end;

	if (ga_scan_pos >= HS_IOP_SZ)
	{
		if (now - ga_scan_tb < 5000ULL * LR_TB_PER_MS)
			return;
		ga_scan_pos = 0;
	}
	if ((polls & 63) && now - ga_scan_tb < 500ULL * LR_TB_PER_MS)
		return;
	end = ga_scan_pos + HS_STEP;
	a = HS_IOP + (ga_scan_pos ? ga_scan_pos : 0x1000);
	for (; a < HS_IOP + end && a < HS_IOP + HS_IOP_SZ - 0x60; a += 4)
		if (ga_magic(a))
			ws_add(ga_c, &ga_cn, a);
#if defined(LR_PB)
		else if (pb_magic(a) && ws_add(pb_c, &pb_cn, a))
			pb_new(pb_cn - 1);
#endif
	ga_scan_pos = end;
	ga_scan_tb = lr_tb();
}
#else
static void hs_watch(u32 polls)
{
	u32 v[HS_NW], best = 0, sum;
	u64 at = 0;
	int i, k, ev = 0, nw = 19;

#if defined(LR_HS_ONLY) && defined(LR_AU_PROBE)
	au_probe(polls);
#endif

	for (k = 0; k < hs_nat; k++)			/* the IOP rebooted: a copy is gone, look again */
		if (!hs_magic(hs_at[k]))
			hs_nat = 0;
#if defined(LR_HS_ONLY)
	for (k = 0; k < pd_nat; k++)
		if (!pd_magic(pd_at[k]))
			pd_nat = 0;
#endif
	if (hs_pos < HS_IOP_SZ && HS_STEP_NOW(polls))	/* one step of the scan, every 64 commands, until the whole 2 MB */
	{
		u64 a, end = hs_pos + HS_STEP;

		if (hs_nat == 0 && hs_pos == 0)
			hs_pos = 0x1000;
		for (a = HS_IOP + hs_pos; a < HS_IOP + end && a < HS_IOP + HS_IOP_SZ - 0x60; a += 4)
		{
#if defined(LR_GA)
			if (ga_magic(a) && ws_add(ga_c, &ga_cn, a))
				lr_log("ga: ring at iop %x\n", (u32)(a - HS_IOP));
#endif
#if defined(LR_HS_ONLY)
			if (hs_magic(a) ? ws_add(hs_at, &hs_nat, a) : pd_magic(a) ? ws_add(pd_at, &pd_nat, a) : 0)
				if (hs_lines < HS_MAX_LINES)
				{
					lr_log("%s: copy at iop %x (%d words)\n", pd_magic(a) ? "pd" : "hs", (u32)(a - HS_IOP),
						pd_magic(a) ? PD_NW : hs_magic(a));
					hs_lines++;
				}
#else
			if (hs_magic(a) && hs_nat < HS_NAT)
			{
				hs_at[hs_nat++] = a;
				if (hs_lines < HS_MAX_LINES)
				{
					lr_log("hs: copy %d at iop %x (%d words)\n", hs_nat, (u32)(a - HS_IOP), hs_magic(a));
					hs_lines++;
				}
			}
#endif
		}
		hs_pos = end;
#if defined(LR_HS_ONLY)
		hs_scan_tb = lr_tb();
#endif
	}
#if defined(LR_HS_ONLY)
	u64 now = lr_tb();
	int due = now - hs_ring_tb >= HS_RING_MS * LR_TB_PER_MS;

	/* scan again while either record is missing (prism_hs and PADEMU load with the game, maybe after the other): 5 s
	 * after the last pass, by TIME (12-04 run 2: by command count a frozen game, ~1 command a second from the
	 * heartbeat, would have waited ~7 minutes, and PADEMU was never found) */
	if ((hs_nat == 0 || pd_nat == 0 || GA_MISSING) && hs_pos >= HS_IOP_SZ && now - hs_scan_tb >= 5000ULL * LR_TB_PER_MS)
		hs_pos = 0;
#if defined(LR_MV)
	/* 12-04 night: copier + menu line came to .opd end 0x105E0 (> 0x10000, the 64 KB window); -Os is an internal
	 * compiler error here. A menu-line build keeps no record ring (hs_ring and its two 512-byte buffers): the copier
	 * needs only the scan above, and the menu shows its own result on the screen */
	(void)due;
	return;
#endif
	if (hs_nat == 0 && pd_nat == 0)
	{
		if (due)	/* nothing found yet: a "wd" record every 5 s still says the helper runs, and how fast */
		{
			hs_ring_tb = now;
			hs_ring("wd", polls, (const u32 *)0, 0);
		}
		return;
	}

	if ((polls & 127) && !due)
		return;
	if (due)
	{
		hs_ring_tb = now;
#if defined(LR_GA)
		if (ga_at)
		{
			u32 gv[14];

			for (i = 0; i < 6; i++)
				gv[i] = ga_n[i];
			gv[6] = ga_le(RD32(ga_at + 36));	/* hs_ga mixed, under, resync, wr, rd */
			gv[7] = ga_le(RD32(ga_at + 40));
			gv[8] = ga_le(RD32(ga_at + 44));
			gv[9] = ga_le(RD32(ga_at + 16));
			gv[10] = ga_le(RD32(ga_at + 20));
#if defined(LR_MV)
			gv[11] = mv_n[0];		/* the menu line: getter calls for id 15, key steps, levels | sel << 24 */
			gv[12] = mv_n[1];
			gv[13] = mv_lv[0] | mv_lv[1] << 8 | mv_lv[2] << 16 | (u32)mv_sel << 24;
			hs_ring("ga", polls, gv, 14);
#else
			hs_ring("ga", polls, gv, 11);
#endif
		}
#endif
#if !defined(LR_GA)
		if (pd_nat)
			pd_watch(polls);
#endif
	}
	if (hs_nat == 0)
		return;
#else
	if (hs_nat == 0)
	{
		if (hs_pos >= HS_IOP_SZ && !(polls & 1023))
			hs_pos = 0;			/* nothing yet (the module loads with the game): scan again */
		return;
	}
	if (polls & 127)
		return;
#endif
	for (k = 0; k < hs_nat; k++)			/* the copy that moves: the most driver / frame / control activity */
	{
		sum = hs_rd(hs_at[k] + 8) + hs_rd(hs_at[k] + 8 + 4 * 3) + hs_rd(hs_at[k] + 8 + 4 * 10);
		if (!at || sum > best)
			at = hs_at[k], best = sum;
	}
	nw = hs_magic(at);
	if (!nw)
		return;
	for (i = 0; i < HS_NW; i++)
		v[i] = i < nw ? hs_rd(at + 8 + 4 * i) : 0;
#if defined(LR_HS_ONLY)
	if (due)
		hs_ring("hs", polls, v, nw);
#endif
#if defined(LR_AU_PROBE) || defined(LR_GA)
	return;	/* the probe / game-audio builds have no room for the text lines: the ring records carry the same words */
#endif
	if ((polls & 127) || hs_lines >= HS_MAX_LINES)
		return;
	/* hs_stats.h order: ldds offers accepted ctl ctl_stall miso_spk miso_mic xfer_iso aborted dongle_on dongle_frames
	 * dongle_errs mic_under spk_starved game_mic_rate game_spk_rate spk_alt mic_alt last_err; HS2: dongle_off
	 * mic_short mic_zero mic_drop mic_peak mic_avg mic_gain mic_q game_peak d_fu d_vol d_vol2. Events: everything but
	 * the running counters ctl, miso_spk, miso_mic, xfer_iso, dongle_frames, mic_under, spk_starved and HS2's
	 * short / zero / drop / peak / avg / q / game peak */
	for (i = 0; i < nw; i++)
		if (i != 3 && i != 5 && i != 6 && i != 7 && i != 10 && i != 12 && i != 13 && !(i >= 20 && i <= 24) &&
		    i != 26 && i != 27 && v[i] != hs_prev[i])
			ev = 1;
	if (!ev && polls - hs_lastlog < 1024)
		return;
	lr_log("hs p%u @%x: ldd %u off %u acc %u ctl %u/%u miso %u/%u ab %u on %u fr %u err %u un %u st %u rate %u/%u alt %u/%u e %x\n",
		polls, (u32)(at - HS_IOP), v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[8], v[9], v[10], v[11], v[12], v[13],
		v[14], v[15], v[16], v[17], v[18]);
	hs_lines++;
#if defined(LR_HS_ONLY)
	if (nw > 19 && hs_lines < HS_MAX_LINES)
	{
		lr_log("hs2 p%u: doff %u short %u zero %u drop %u pk %u/%u avg %u/%u gain %u q %u gpk %u fu %x vol %x %x\n",
			polls, v[19], v[20], v[21], v[22], v[23] >> 16, v[23] & 0xffff, v[24] >> 16, v[24] & 0xffff, v[25],
			v[26], v[27], v[28], v[29], v[30]);
		hs_lines++;
	}
#endif
	hs_lastlog = polls;
	for (i = 0; i < HS_NW; i++)
		hs_prev[i] = v[i];
}
#endif /* LR_REL */
#endif

/* From lr_poll, once per disc command. */
void lr_usbcen_poll(u32 polls)
{
#if defined(LR_REL)
	ga_scan(polls);
#if defined(LR_PB_DIAG)
	if (pd_dirty && !(polls & 7))
	{
		pd_dirty = 0;
		lr_log_flush();
	}
#endif
#elif defined(PS2GXEMU) && !defined(LR_DIAG_SLIM)
	hs_watch(polls);	/* independent of the census's own state: it reads only IOP RAM */
#endif
#if defined(LR_HUBFIX)
	/* the hub fix (lr_hubfix.h): only behind the census's own sig check (an emulator build it was not read from: off) */
	if (cen_state == 0 && polls >= 64)
		cen_state = cen_sig() ? 1 : 2;
#if defined(LR_GXA1)
	a1_polls = polls;
#endif
#if defined(LR_GXA2)
	if (cen_state == 1)
		a2_poll(CEN_R, polls);
#endif
#if defined(LR_GXHOLD)
	if (cen_state == 1 && polls > 512)
		a2_armed = 1;	/* OPL's own start is over: hold the launch's re-attach (a2_pass) */
#endif
	if (cen_state == 1)
		hubfix_poll();
#endif
#if defined(LR_HS_ONLY)
	return;
#else
	if (cen_state == 2)
		return;
	if (cen_state == 0)
	{
		if (polls < 64)
			return;
		cen_state = cen_sig() ? 1 : 2;
		if (cen_state == 2)
			return;
	}
	if (polls == 64)
		census("p64", 1);
	else if ((polls & 31) == 0)
		census("chg", 0);
#endif
}
