/* btfix: fix B, RELEASE CANDIDATE. A DS4 whose address VSH also keeps as a DS3 (our PS2-mode Bluetooth, BT8 .. 0.95) is
 * marked as a DS3 in lv2 at every start and gives no input. This clears the mark and has VSH send its saved record again,
 * for EVERY hid slot that holds a DS4. Loaded once per XMB start. Writes no registry. Made by mkrel.py from btfixb.c.
 * Spec: lr/re_notes/vsh_lv2_bt_fixB_proof_run_spec_2026-12-15.md. NEVER log an address, a name or raw buffers.
 * A pad that is already connected keeps its dead service until it is turned off and on once (lv2 0xf1a6c).
 * 0.98 (rel_fw, 2026-12-21): before anything else the module reads Prism's fw_row.bin and checks every guard word against
 * the live XMB (fwguard.h = lr/app/src/fwguard.h, the same file). No file, a damaged file or one wrong word: one log
 * line and nothing else. So after a change of system software it stays off until Prism has started once there. */
#define PLUGIN_NAME "btfix"
#define PLUGIN_WORKER_STACK 0x8000
#include "plugin.h"
#include "calldesc.h"

extern u64 GetCurrentRunningMode(void);
extern u64 xsetting_5FB90B89(void);
extern u64 cellFsRead(s32 fd, void *buf, u64 nbytes, u64 *nread);

#define FWG_PEEK(a) (*(const volatile u32 *)(u64)(a))
#include "fwguard.h"

#define A32(p) ((u64)(u32)(u64)(p))
#define SC_BT_CTL  635
#define SC_BT_INFO 638
#define SC_BOOT_TYPE 380                /* four u64 out; a plain read once VSH made it at its start (lv2 0xa798) */
#define TYPE_HID   2
#define SLOT_GET   0x48                 /* (type, entry, idx): 0 = used; the entry's first 8 bytes = the address */
#define SLOT_PUSH  0x50                 /* (type, idx): VSH sends its saved record again */
#define CLASS_NONE ((u32)-1)
#define CLASS_DS3  3u                   /* bit 0 set = the dead state */
#define CLASS_HID  5u
#define NOT_LISTED 0xEEEEEEEEu

static unsigned char g_entry[0x200] __attribute__((aligned(16)));      /* VSH fills 0x124 */
static unsigned char g_rec[0x280] __attribute__((aligned(16)));        /* lv2 fills 0x26e */
static u32 g_tab[0x200 / 4] __attribute__((aligned(16)));
static u32 g_addr[2] __attribute__((aligned(8)));
static u32 g_cmd[3] __attribute__((aligned(8)));
static u64 g_boot[4];
static u32 g_quiet;                     /* 1 = a later pass: say nothing until there is something to repair */
#define PASSES     13                   /* one at once, then every 5 s for a minute: VSH's own init may not be over yet */
#define PASS_GAP   5000000

static unsigned char g_row[FWG_FILE_MAX + 4] __attribute__((aligned(16)));

/* 1 = fw_row.bin is whole and the live XMB holds every one of its guard words. Never logs an address or a word. */
static int fw_ok(void)
{
	static const char *const k[] = { " at=", " guards=" };
	s32 fd = -1;
	u64 got = 0;
	u32 v[2] = { 0, 0 };
	int r = FWG_MISSING;

	if ((s32)cellFsOpen(FWG_PATH, 0, &fd, 0, 0) == 0) {
		if ((s32)cellFsRead(fd, g_row, sizeof g_row, &got) != 0) got = 0;
		cellFsClose(fd);
		r = fwg_check(g_row, (u32)got, &v[0], &v[1]);
	}
	log_kv(cursor, fwg_why(r), 2, k, v);
	return r == FWG_OK;
}

static u32 entry(u32 table, u32 at) { return *(const volatile u32 *)(u64)(table + at); }

/* 638 cmd 2: 1 = lv2 holds a real DS4 record for g_addr. A blank record would make SLOT_PUSH start a PAIRING. */
static int ds4_record(u32 idx)
{
	static const char *const k[] = { " idx=", " ret=", " valid=", " id=" };
	u32 v[4], i;

	for (i = 0; i < sizeof g_rec; i++) ((volatile unsigned char *)g_rec)[i] = 0;
	v[0] = idx;
	v[1] = (u32)lv2sc(SC_BT_INFO, 2, A32(g_addr), A32(g_rec), 0, 0, 0);
	v[2] = g_rec[0];
	v[3] = (u32)g_rec[2] << 24 | (u32)g_rec[3] << 16 | (u32)g_rec[4] << 8 | g_rec[5];
	if (!g_quiet) log_kv(cursor, "record", 4, k, v);
	return v[1] == 0 && v[2] != 0 && (v[3] == 0x054c05c4u || v[3] == 0x054c09ccu);
}

/* 638 cmd 3: class of g_addr, *key = 1 when lv2 holds its link key */
static u32 read_class(const char *when, u32 *key)
{
	static const char *const k[] = { " ret=", " class=", " key=", " f1000=" };
	u32 v[4] = { 0, NOT_LISTED, 0, 0 }, i;

	for (i = 0; i < 0x200 / 4; i++) ((volatile u32 *)g_tab)[i] = 0;
	v[0] = (u32)lv2sc(SC_BT_INFO, 3, 0, A32(g_tab), 0, 0, 0);
	for (i = 0; v[0] == 0 && i < 0x200 / 4; i += 4)
		if (g_tab[i] == g_addr[0] && g_tab[i + 1] == g_addr[1]) {
			v[1] = g_tab[i + 2];
			v[2] = g_tab[i + 3] >> 16 & 0xff;       /* +0xd */
			v[3] = g_tab[i + 3] >> 24;              /* +0xc */
			break;
		}
	if (!g_quiet || v[1] == CLASS_DS3) log_kv(cursor, when, 4, k, v);
	*key = v[2];
	return v[1];
}

/* 0 = nothing to do for this slot, 1 = repaired, 2 = failed (a restart puts everything back) */
static int repair(u32 table, u32 idx)
{
	static const char *const kr[] = { " idx=", " ret=" };
	u32 key, cls, v[2];

	v[0] = idx;
	v[1] = (u32)call_desc3(entry(table, SLOT_GET), TYPE_HID, A32(g_entry), idx);
	if (v[1]) return 0;
	g_addr[0] = *(const volatile u32 *)g_entry;
	g_addr[1] = *(const volatile u32 *)(g_entry + 4) & 0xFF00FFFFu;         /* lv2 writes the pad byte as 0 */
	if (!ds4_record(idx)) return 0;
	cls = read_class("before", &key);
	if (cls != CLASS_DS3) return 0;
	g_quiet = 0;
	if (key != 1) { log_kv(cursor, "no key before: left alone", 1, kr, v); return 2; }

	g_cmd[0] = g_addr[0]; g_cmd[1] = g_addr[1]; g_cmd[2] = 0;
	v[1] = (u32)lv2sc(SC_BT_CTL, 0xe, A32(g_cmd), 0, 0, 0, 0);
	log_kv(cursor, "cleared", 2, kr, v);
	if (v[1]) return 2;
	cls = read_class("middle", &key);
	if (cls != CLASS_NONE || key != 1) return 2;

	v[1] = (u32)call_desc3(entry(table, SLOT_PUSH), TYPE_HID, idx, 0);
	log_kv(cursor, "pushed", 2, kr, v);
	cls = read_class("after", &key);
	return v[1] == 0 && cls == CLASS_HID && key == 1 && ds4_record(idx) ? 1 : 2;
}

static void plugin_main(void)
{
	static const char *const kn[] = { " repaired=", " failed=" }, *const kb[] = { " type=", " ret=" };
	u32 table, idx, pass, t, res, v[2], n[3] = { 0, 0, 0 }, done = 0;

	if (!fw_ok()) return;                   /* 0.98: not the XMB the row describes, or no row: nothing at all */
	while (!plugin_stop && (u32)GetCurrentRunningMode() != 0)
		plugin_sleep(500000);
	if (plugin_stop) return;
	v[1] = (u32)lv2sc(SC_BOOT_TYPE, A32(&g_boot[0]), A32(&g_boot[1]), A32(&g_boot[2]), A32(&g_boot[3]), 0, 0);
	v[0] = (u32)*(const volatile u64 *)&g_boot[0];          /* 2 = the XMB's list came back from the PS2 emulator */
	log_kv(cursor, "boot", 2, kb, v);
	table = (u32)xsetting_5FB90B89();
	if (!table) { log_kv(cursor, "finished: no Bluetooth interface", 0, 0, 0); return; }
	for (pass = 0; pass < PASSES && !plugin_stop; pass++) {
		for (t = 0; pass && t < PASS_GAP && !plugin_stop; t += 100000)
			plugin_sleep(100000);
		g_quiet = pass != 0;
		if ((u32)GetCurrentRunningMode() != 0) continue;        /* a game started meanwhile: leave the radio alone */
		for (idx = 0; idx < 4 && !plugin_stop; idx++) {
			if (done >> idx & 1) continue;          /* once per slot, repaired or failed */
			res = repair(table, idx);
			g_quiet = pass != 0;
			if (res) done |= 1u << idx;
			n[res]++;
		}
	}
	if (plugin_stop) return;
	log_kv(cursor, "finished:", 2, kn, n + 1);
}
