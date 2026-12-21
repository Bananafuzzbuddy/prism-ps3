/* PlayStation Prism NE loader, in the flash file (ps2_netemu.self) at NE_LDR_BASE.
 *
 * It fronts Cobra's seven netemu hooks. The first time netemu opens its disc image (open_iso), it checks the
 * module image that ne_patch.py put into the flash file at NE_MOD_BASE: magic, ABI, size, hook ranges, CRC-32,
 * and that its .data / .bss lie in the data window. A module that passes is set up (.data copied, .bss zeroed in
 * netemu's data area) and called once (init). From then on each hook the module names is called instead of
 * Cobra's, and the module calls Cobra's itself for whatever it does not handle. No module, or one that fails a
 * check: every hook goes straight to Cobra's code, exactly as the stock file does.
 *
 * ABI 2 (11-30). netemu maps its code segment READ-ONLY at run time (boot map, ne.h); v1's first store, into its
 * slots at 0x291F00, was a fatal DSI and powered the mule off. So nothing here writes below 0x800000: the slots and
 * the loader's bss are in NE_DATA_BASE.. (ldr.ld), the module's code is in flash, never read from the HDD.
 * No log, no allocation, no USB. It writes only NE_SLOTS, its bss, the module's data window and the marker file. */
#include "ne.h"
#include "ne_entry.h"

#define LDR_VERSION	7	/* 3: ABI 2, module in flash, data in netemu's data area; stage markers (11-30);
				 * 4: info.diag, 3 words read at the first open_iso (11-30);
				 * 5: ABI 3, ne_tr_jit on netemu's JIT translator (ne16, 12-01);
				 * 6: ABI 4, ne_tr_usleep on the USB code's sleeps (ne17, 12-01);
				 * 7: ABI 5, ne_tr_pmkey / ne_tr_pmlabel on the PS-button menu (ne34, 12-10) */
#define NE_EE_PATCHER	0x122A4CULL	/* netemu's own CONFIG 0x0A EE patcher; 0x17f0d4 calls it at 0x17f148 */
#define NE_PAD_READ	0xD0BACULL	/* netemu's pad read, called once by its poll 0xBC168 at 0xBC240 (ne58pad) */
#define NE_USLEEP	0xB8F8CULL	/* netemu's usleep(us): a timer, then sc 7 (it yields); reads r3 only */

typedef int (*f_open)(int, char *);
typedef int (*f_fstat)(int, void *);
typedef int (*f_rd)(int, u64, void *, u64);
typedef int (*f_close)(int);
typedef int (*f_init)(const ne_ldr_info *);
typedef s64 (*f_wr)(int, u64, const void *, u64);

/* Stage markers (11-30). The first console run powered off with nothing on disk. So each stage of the loader
 * leaves a 32-byte record { "NEMK", stage, value hi, value lo, LDR_VERSION, 0, 0, ~"NEMK" } in the pre-made
 * /dev_hdd0/tmp/prism_ne.mark, at offset stage * 64 (ne_bench.py makes the file and reads it back).
 * mark() touches NOTHING of the loader's own data and nothing from page 0x291000 up, whose run-time mapping is
 * unproven: only page 0x290000 is known to execute (kozarovv's code runs there). Its descriptors and the file
 * name are built on the stack from immediates, and it sits right after the entry stubs (ldr.ld).
 * tools/ne_patch.py checks that its code has no r2-relative access. No file = no record, nothing else. */
#define MK_MAGIC	0x4E454D4Bu

static void __attribute__((noinline, section(".text.0mark"))) mark(u32 stage, u64 value)
{
	volatile ne_fdesc dop, dwr, dcl, dsl;
	volatile u32 path[5], rec[8];
	int fd;

	dop.addr = NE_UFS_OPEN;
	dop.toc = NE_TOC;
	dwr.addr = NE_UFS_WRITE;
	dwr.toc = NE_TOC;
	dcl.addr = NE_UFS_CLOSE;
	dcl.toc = NE_TOC;
	path[0] = 0x2f746d70u;		/* "/tmp" */
	path[1] = 0x2f707269u;		/* "/pri" */
	path[2] = 0x736d5f6eu;		/* "sm_n" */
	path[3] = 0x652e6d61u;		/* "e.ma" */
	path[4] = 0x726b0000u;		/* "rk"   */
	rec[0] = MK_MAGIC;
	rec[1] = stage;
	rec[2] = (u32)(value >> 32);
	rec[3] = (u32)value;
	rec[4] = 3;			/* LDR_VERSION, as an immediate */
	rec[5] = 0;
	rec[6] = 0;
	rec[7] = ~MK_MAGIC;
	fd = ((f_open)(void *)(u64)&dop)(0, (char *)(u64)path);
	if (fd < 0)
		return;
	((f_wr)(void *)(u64)&dwr)(fd, (u64)stage * 64, (const void *)(u64)rec, 32);
	((f_close)(void *)(u64)&dcl)(fd);
	/* netemu's UFS cache is WRITE-BACK: a write reaches the disk ~1 s later, from a flush thread woken by a
	 * timer, or at quit (the OPL session's read, 11-30). So sleep past that before the next risky step, or a
	 * crash right after this record would lose it. Only when a record was written: no file, no delay. */
	dsl.addr = NE_USLEEP;
	dsl.toc = NE_TOC;
	((int (*)(u64))(void *)(u64)&dsl)(1200000);
}

/* Cobra's entry points. Their bodies set their own toc, BUT Cobra's wrapper (PS2EMU_CONTEXT) saves
 * the r2 it was entered with into the CALLER's toc slot (40(r1)) and returns with it. So a
 * descriptor that carries netemu's toc leaves the caller running on netemu's toc after the call
 * (found by the PC stand-in, 11-29: the module's fstat hook read its globals through netemu's
 * toc). cobra(k) below hands out a descriptor carrying the CALLER's own r2. d_cobra (netemu's toc)
 * is only an address table for the module. */
static const ne_fdesc d_cobra[NE_HOOKS] = {
	{ COBRA_OPEN_ISO, NE_TOC },
	{ COBRA_FSTAT_ISO, NE_TOC },
	{ COBRA_READ_ISO_SIZE, NE_TOC },
	{ COBRA_OPEN_CONFIG, NE_TOC },
	{ COBRA_READ_CONFIG_SIZE, NE_TOC },
	{ COBRA_DECRYPT_CONFIG, NE_TOC },
	{ COBRA_CDVD_READ, NE_TOC },
};

#define S	((volatile ne_slots *)NE_SLOTS)

static ne_ldr_info info;		/* bss: NE_LDR_DATA.. (ldr.ld) */

static u32 crc32_img(const u8 *p, u32 n)
{
	u32 c = 0xFFFFFFFFu, i;
	int k;

	for (i = 0; i < n; i++)
	{
		/* the header's crc field (bytes 16..19) counts as zero */
		u8 b = (i >= 16 && i < 20) ? 0 : p[i];

		c ^= b;
		for (k = 0; k < 8; k++)
			c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
	}
	return ~c;
}

static s64 load(void)
{
	const ne_mod_hdr *h = (const ne_mod_hdr *)NE_MOD_BASE;
	u64 size, i;
	int r;

	mark(10, h->magic);
	if (h->magic != NE_MOD_MAGIC)
		return NE_LDR_E_MAGIC;		/* no module in the flash image: stock */
	size = h->size;
	S->file_size = size;
	mark(11, size);
	if (h->abi != NE_ABI || size < sizeof(ne_mod_hdr) || size > NE_MOD_MAX || h->init < NE_MOD_BASE ||
		h->init >= NE_MOD_BASE + size)
		return NE_LDR_E_HDR;
	for (i = 0; i < NE_HOOKS; i++)
		if (h->hook[i] && (h->hook[i] < NE_MOD_BASE || h->hook[i] >= NE_MOD_BASE + size))
			return NE_LDR_E_HDR;
	if (h->jit && (h->jit < NE_MOD_BASE || h->jit >= NE_MOD_BASE + size))
		return NE_LDR_E_HDR;
	if (h->usl && (h->usl < NE_MOD_BASE || h->usl >= NE_MOD_BASE + size))
		return NE_LDR_E_HDR;
	if ((h->pmk && (h->pmk < NE_MOD_BASE || h->pmk >= NE_MOD_BASE + size)) ||
		(h->pml && (h->pml < NE_MOD_BASE || h->pml >= NE_MOD_BASE + size)))
		return NE_LDR_E_HDR;

	S->crc_want = h->crc;
	S->crc_found = crc32_img((const u8 *)NE_MOD_BASE, (u32)size);
	mark(13, S->crc_found);
	if (S->crc_found != h->crc)
		return NE_LDR_E_CRC;

	/* .data's load copy inside the image; .data and .bss inside the data window */
	if (h->data_lma < NE_MOD_BASE || h->data_lma + h->data_size > NE_MOD_BASE + size ||
		h->data_vma < NE_MOD_DATA || h->data_vma + h->data_size > NE_DATA_END ||
		h->bss_vma < NE_MOD_DATA || h->bss_vma + h->bss > NE_DATA_END)
		return NE_LDR_E_BSS;
	for (i = 0; i < h->data_size; i++)
		((volatile u8 *)h->data_vma)[i] = ((const volatile u8 *)h->data_lma)[i];
	for (i = 0; i < h->bss; i++)
		((volatile u8 *)h->bss_vma)[i] = 0;
	mark(12, h->data_size + h->bss);

	info.abi = NE_ABI;
	info.ldr_version = LDR_VERSION;
	for (i = 0; i < NE_HOOKS; i++)
		info.cobra[i] = (u64)&d_cobra[i];

	mark(14, h->init);
	r = ((f_init)(void *)(u64)h->init)(&info);
	mark(15, (u64)(s64)r);
	if (r != 0)
		return NE_LDR_E_INIT;

	for (i = 0; i < NE_HOOKS; i++)
		S->hook[i] = h->hook[i];
	S->jit = h->jit;
	S->usl = h->usl;
	S->pmk = h->pmk;
	S->pml = h->pml;
	S->magic = NE_SLOT_MAGIC;
	return 1;
}

/* Called on every open_iso; a verdict other than "not tried" sticks for the session. */
static void ensure(void)
{
	s64 st = S->state;

	if (st == 1 || st == NE_LDR_E_BUSY || st == NE_LDR_E_INIT || st == NE_LDR_E_CRC || st == NE_LDR_E_MAGIC ||
		st == NE_LDR_E_HDR || st == NE_LDR_E_BSS)
		return;		/* loaded, loading, or a file that will not get better this session */
	S->state = NE_LDR_E_BUSY;
	info.tries++;
	S->state = load();
}

static inline u64 hook(int k)
{
	return S->state == 1 ? S->hook[k] : 0;
}

static ne_fdesc d_cobra_rt[NE_HOOKS];

static void *cobra(int k)
{
	u64 toc;

	__asm__ volatile("mr %0,2" : "=r"(toc));
	d_cobra_rt[k].addr = d_cobra[k].addr;
	d_cobra_rt[k].toc = toc;
	return &d_cobra_rt[k];
}

#define VIA(k)		(hook(k) ? (void *)hook(k) : cobra(k))

NE_ENTRY(int, ne_tr_open_iso, (int unk, char *path))
{
	int r;

	if (!info.tries && !info.diag[2])
	{
		info.diag[0] = *(volatile u64 *)0x934158ULL;
		info.diag[1] = *(volatile u64 *)0x931798ULL;
		info.diag[2] = 0x100000000ULL | *(volatile u32 *)0x930F04ULL;	/* bit 32: taken */
	}
	mark(1, 0);			/* the loader runs: page 0x290000 executes, ufs writes from our code work */
	mark(2, S->state);		/* page 0x291000 is readable (the slots at 0x291F00) */
	ensure();
	mark(3, S->state);		/* page 0x291000 took ensure()'s stores (11-30 suspect: segment 0 not writable) */
	r = ((f_open)VIA(NE_H_OPEN_ISO))(unk, path);
	mark(4, (u64)(s64)r);
	return r;
}

NE_ENTRY(int, ne_tr_fstat_iso, (int fd, void *st))
{
	return ((f_fstat)VIA(NE_H_FSTAT_ISO))(fd, st);
}

NE_ENTRY(int, ne_tr_read_iso_size, (int fd, u64 off, void *out, u64 size))
{
	return ((f_rd)VIA(NE_H_READ_ISO_SIZE))(fd, off, out, size);
}

NE_ENTRY(int, ne_tr_open_config, (int unk, char *path))
{
	return ((f_open)VIA(NE_H_OPEN_CONFIG))(unk, path);
}

NE_ENTRY(int, ne_tr_read_config_size, (int fd, u64 off, void *out, u64 size))
{
	return ((f_rd)VIA(NE_H_READ_CONFIG_SIZE))(fd, off, out, size);
}

NE_ENTRY(int, ne_tr_decrypt_config, (int fd, u64 off, void *buf, u64 size))
{
	return ((f_rd)VIA(NE_H_DECRYPT_CONFIG))(fd, off, buf, size);
}

/* ABI 3 (ne16): site 0x17f148 in netemu's JIT translator 0x17f0d4 was `bl 0x122a4c` (netemu's own EE patcher, run
 * right before each new EE block is translated). The module's jit hook runs first, then netemu's patcher as before.
 * SYS's thread, under the JIT's lock. No module: netemu's patcher only, as stock. */
typedef void (*f_jit)(u64);
typedef void (*f_void)(void);
/* static, not NE_FN's compound literal: at -O2 gcc dropped the literal's stores (a call through a descriptor reads
 * memory gcc does not see) and ne_tr_jit branched through stack garbage; the PC stand-in caught it (ne16, 12-01) */
static const ne_fdesc d_patcher = { NE_EE_PATCHER, NE_TOC };

NE_ENTRY(void, ne_tr_jit, (u64 pc))
{
	u64 h = S->state == 1 ? S->jit : 0;

	if (h)
		((f_jit)(void *)h)(pc);
	((f_void)(void *)&d_patcher)();
}

/* ABI 4 (ne17): every `bl 0xb8f8c` (netemu's usleep) in netemu's USB code, 62 sites from 0x54e04 to 0x83bbc, comes here
 * with the site's return address in r4. ~14 s pass between usbd's start and the first device reaching us (ne5/ne6
 * console), in hub/port sequencing with fixed 0.1-0.5 s waits (re_notes D2). The module counts each wait by site and may
 * shorten it (cfg usbms= / usbsite=). The USB threads' own context. No module: netemu's usleep, as stock. */
typedef u64 (*f_usl)(u64, u64);
typedef int (*f_us)(u64);
static const ne_fdesc d_usleep = { NE_USLEEP, NE_TOC };

NE_ENTRY_LR(int, ne_tr_usleep, (u64 us, u64 lr))
{
	u64 h = S->state == 1 ? S->usl : 0;

	if (h)
		us = ((f_usl)(void *)h)(us, lr);
	return ((f_us)(void *)&d_usleep)(us);
}

/* ABI 5 (ne34): netemu's PS-button menu (re_notes/netemu_ps_menu_2026-12-09.md). Site 0x275a88 `bl 0x2795b8` (the key
 * dispatcher: listener, mgr, press, repeat): the module sees the keys first, then the dispatcher runs unchanged. The
 * footer drawer's 7 `bl 0x27e538` (draw text id, varargs): the module may draw its own string for the battery label
 * ids (15/16/17/19); anything else, or ~0 back, goes to 0x27e538 with every argument register as it came. The emulator
 * main loop's thread. No module: stock. */
typedef void (*f_pmk)(u64, u64, u64, u64);
typedef u64 (*f_4)(u64, u64, u64, u64);
typedef u64 (*f_pml)(u64, u64);
typedef u64 (*f_8)(u64, u64, u64, u64, u64, u64, u64, u64);
static const ne_fdesc d_pm_disp = { NE_PM_DISPATCH, NE_TOC };
static const ne_fdesc d_pm_draw = { NE_PM_DRAW_ID, NE_TOC };

NE_ENTRY(u64, ne_tr_pmkey, (u64 listener, u64 mgr, u64 press, u64 repeat))
{
	u64 h = S->state == 1 ? S->pmk : 0;

	if (h)
		((f_pmk)(void *)h)(listener, mgr, press, repeat);
	return ((f_4)(void *)&d_pm_disp)(listener, mgr, press, repeat);
}

NE_ENTRY(u64, ne_tr_pmlabel, (u64 tm, u64 id, u64 a5, u64 a6, u64 a7, u64 a8, u64 a9, u64 a10))
{
	u64 h = S->state == 1 ? S->pml : 0;

	if (h)
	{
		u64 v = ((f_pml)(void *)h)(tm, id);

		if (v != ~0ULL)
			return v;
	}
	return ((f_8)(void *)&d_pm_draw)(tm, id, a5, a6, a7, a8, a9, a10);
}

/* ne58pad (MODULE_SPEC part C2): netemu's poll 0xBC168 reads the pad once, `bl 0xD0BAC` at 0xBC240 (its only call):
 * r3 port, r4 the 0xE9 byte, r5 the 0x80-byte buffer, r6 0x80; back r3 = bytes copied, <= 0 = none. The buffer is big-endian
 * halfwords: +2 = 0x70 + words (0x74 = no pressure, length 0x10; 0x7A / 0x7C = with pressure), +4 digital 1, +6 digital 2, +8..+0xE
 * sticks, +0x10..+0x26 the 12 pressures. When the game wants pressure the poll copies +0x10..+0x26 WITHOUT looking at the length, so
 * after a 0x74 read those 24 bytes are whatever the buffer held before. Here: after the stock read, a 0x74 record of >= 0x10 bytes
 * gets all 12 pressure halfwords written: 0x00FF if the button's bit is set, else 0. Anything else (another header, r3 < 0x10 or
 * negative) is left alone, and r3 goes back unchanged. No state, no log, no module, no cfg: it works before the module is loaded. */
typedef u64 (*f_padrd)(u64, u64, u64, u64);
static const ne_fdesc d_padread = { NE_PAD_READ, NE_TOC };

/* order of the PS2 report bytes 9..20 (and of the halfwords at +0x10): right left up down triangle circle cross square L1 R1 L2 R2.
 * Each entry: byte offset of the digital halfword's low byte (+5 = digital 1, +7 = digital 2) and the bit */
static const u8 padp_off[12] = { 5, 5, 5, 5, 7, 7, 7, 7, 7, 7, 7, 7 };
static const u8 padp_bit[12] = { 0x20, 0x80, 0x10, 0x40, 0x10, 0x20, 0x40, 0x80, 0x04, 0x08, 0x01, 0x02 };

NE_ENTRY(u64, ne_tr_padread, (u64 port, u64 b, u64 buf, u64 len))
{
	u64 r = ((f_padrd)(void *)&d_padread)(port, b, buf, len);
	volatile u8 *p = (volatile u8 *)buf;
	int i;

	if ((int)r >= 0x10 && p[2] == 0x00 && p[3] == 0x74)
		for (i = 0; i < 12; i++)
		{
			p[0x10 + 2 * i] = 0;
			p[0x11 + 2 * i] = (p[padp_off[i]] & padp_bit[i]) ? 0xFF : 0;
		}
	return r;
}

NE_ENTRY(int, ne_tr_cdvd_read, (int fd, u64 lba, void *buf, u64 size))
{
	return ((f_rd)VIA(NE_H_CDVD_READ))(fd, lba, buf, size);
}

/* ne65bt (MODULE_SPEC B2a): netemu's pad bring-up calls this at site 0xBAAA0 instead of `bl 0xBB6B8` (the register-the-PS3's-pads loop). The body is in
 * the module IMAGE (src/ne_btpad.c, header field btp): it uses no .data / .bss, so it can run before load() on this thread. The loader only checks the
 * header as load() does (not the CRC: load() does that) and calls it with the pad file's buffer in its bss. Every other case: the stock call. Exactly one
 * stock call on every path. This touches neither S->state, info nor anything ensure() uses: another thread may be inside load() right now. */
static u8 pd_buf[NE_BTP_BUF] __attribute__((aligned(8)));
static const ne_fdesc d_btsetup = { NE_BT_SETUP, NE_TOC };
typedef u64 (*f_btp)(u64, u8 *, volatile ne_slots *);

NE_ENTRY(u64, ne_tr_padreg, (u64 obj))
{
	const ne_mod_hdr *h = (const ne_mod_hdr *)NE_MOD_BASE;
	u64 size = h->size, d = h->btp;

	if (h->magic == NE_MOD_MAGIC && h->abi == NE_ABI && size >= sizeof(ne_mod_hdr) && size <= NE_MOD_MAX && (d & 7) == 0 &&
		d >= NE_MOD_BASE && d <= NE_MOD_BASE + size - 16 && *(const u64 *)d >= NE_MOD_BASE && *(const u64 *)d < NE_MOD_BASE + size)
		return ((f_btp)(void *)d)(obj, pd_buf, S);
	return ((u64 (*)(u64))(void *)&d_btsetup)(obj);
}
