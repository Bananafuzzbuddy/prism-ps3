/* lr_bt.c (12-10, a session): LR_BT=1, the DS4-over-Bluetooth diagnostic "BT1" for the E01 (ps2_gxemu).
 * The static map is lr/re_notes/gxemu_bt_ds4_2026-12-10.md (MEASURED items only are used here).
 * Bananafuzzbuddy 12-10: a DS4 joining over BT freezes PS2 mode (Sony's emulator; also on retail discs).
 *  1. The BT stack parks its thread for ever ("b .") on ten "unexpected message" paths. Each becomes a branch to its
 *     handler's normal exit (free the message, return): the message is dropped instead.
 *  2. Logs, each line written to the file at once (the freeze stops the disc thread's flushes), BT_MAX lines each:
 *     HCI events (0x2294FC, type 5), messages put to the SC task (queue 0x0E), the SD task (0x2C) or of class 0x102
 *     (put-message 0x1E41E8), and the HID host's upstream messages to the pad glue (0x1E6B14; input reports: the first
 *     BT_NIN per pad index, then one count line every 1024).
 * Nothing is patched unless every word checked below is the code this was written for.
 * LR_BT=2 (BT2, 12-10 evening): the DS4 made a pad.
 *  3. Link key: the DM answers an HCI link-key request by itself when its device list (0x2B69B90) holds the address
 *     with a key (0x216C38 -> 0x20F8F0 = Link_Key_Request_Reply); only a miss goes to the SC as prim 0x2C16, the spin.
 *     The hook on 0x216C38 first adds the address + key with the DM's own handler for prim 0x2C08 (0x2166C0; same as
 *     an "add device" message, updated in place when present), then runs the original. Keys: /tmp/prism_bt.key
 *     ("PRISMBT1", u32 n, n x {BD_ADDR_T 8, key 16}), made from xRegistry /setting/bt/hidN/linkkey (+4 BD, +13 key).
 *     The key's byte order is not settled: each failed authentication (HCI 0x06 status != 0) moves that address to
 *     the next order (as stored, reversed, 16-bit words swapped) for its next connection.
 *  4. Reports: the pad copy 0x7E540(idx, report, len) drops a type-2 slot's reports while slot+0x20 == 0 (only a
 *     DS3's feature-1 reply sets it). For a DS4-shaped report (id 0x11, or id 0x01 shorter than 0x20) the hook writes
 *     slot+0x20 = 1 (<= 2: no battery / idle logic) and passes a DS3-layout report built from it.
 *  5. A feature reply longer than 0x38 bytes is cut to 0x30 before 0x1E6B8C copies it into the 0x30-byte buffer
 *     0x2B48F00 (past 0x38 it would reach the task table at 0x2B48F38). */
/* LR_BT=4 (BT5, 12-11; re_notes/gxemu_bt_host_disconnect_2026-12-11.md): BT4 left the DS4 encrypted and then dropped by the
 * HOST (HCI 0x0406, reason 0x16) with no HID channel. Logs added, nothing else changed:
 *  6. "bt d <handle> <reason> <caller>": the HCI Disconnect builder 0x20F50C (caller 0x215C90 = the DM's ACL policy
 *     machine, asked by L2CAP prim 0x2006 or close-by-BD 0x2806; 0x219038 = DM prim 0x7C08).
 *  7. "bt f <def> <event> <state before><state after> <caller>": the table state-machine engine 0x227F68 for the L2CAP link
 *     (def 9ef0), L2CAP channel (9f58) and DM security (9ea8) machines only. Written after the call, so a machine run from
 *     inside an action logs before the one that ran it. Event 13 on 9ef0 = the L2CAP idle close.
 *  8. "bt l <handle> <code> <10 bytes from the code>": L2CAP signalling (CID 1) coming in (HCI type 6).
 *  9. The 0x0E lines for 0x0C24 / 0x0C1A / 0x080D are not logged (noise), and HCI 0x13 is logged once per new handle. */
/* LR_BT=5 (BT6, 12-11): BT5 on the E01 logged nothing after the DS4's first L2CAP request (runs/2026-12-11_114604_bt5_ds4):
 * INFERRED, its 0x227F68 hook (lr_log, a 200-byte line + the formatter, deep in the L2CAP task) killed the BT thread.
 * 10. The 0x227F68 and 0x20F50C hooks only store a 12-byte record (no call but the original); the HCI-in hook writes the
 *     records as the same "bt f" / "bt d" lines before its own line, and once "bt s <lowest sp in the engine hook> <sp
 *     here>". A full ring drops records and says "bt f lost <n>". */
/* LR_BT=6 (BT7, 12-12; re_notes/gxemu_bt_hidh_refusal_2026-12-12.md): BT6 showed the host closing both HID channels. HIDH
 * refuses a BD address it has no waiting record for (0x20C38C), and the pad init only adds the PS3 pads and 054C:03D5/042F.
 * 11. HCI connection complete (0x03, status 0) from a keyed address: 0x93C98(address), the emulator's own "expect this
 *     device" call, once per key (HIDH re-arms the record itself after a disconnect). Log "bt w k<key> r<ready> c<count>". */
#include <ps2emu/ps2emu.h>
#include <ps2emu/libc.h>
#include <ps2emu/patch.h>
#include <ps2emu/io.h>
#include "lr.h"

#if defined(LR_BT)

#if LR_BT >= 3
/* BT4: the BT3 run's 40-line cap hid the DS4's 4th (solid-light) connection */
#define BT_MAX		200
#else
#define BT_MAX		40
#endif
#define BT_NIN		4

#if defined(PS2HWEMU)
/* A01 (ps2_emu, CECHA/B; BT session 12-14, lr/re_notes/hwemu_bt_map_2026-12-14.md): the same Sony stack, other addresses */
#define BT_HCI_IN	0x167154
#define BT_PUT		0x0FD4C4
#define BT_HIDUP	0x1025E0
#define BT_HIDUP_W3	0xFBE10098	/* its 4th word (gx: std r30) */
#define BT_NSPIN	0		/* ps2_emu's SC / SD / bt_lib handlers have no `b .` spins */
#define BT_LKR		0x14CFC4
#define BT_ADD		0x14C9D0
#define BT_PAD		0x1A364
#define BT_PAD_W2	0xF821FF81
#define BT_PAD_W3	0xFBC10070
#define BT_SCQ		0x4F6A16
#define BT_SLOTS	0x4F9A98
#define BT_EXPECT	0x44B20
#define BT_HIDADD	0x1031F0
#define BT_DATA		0x155814
#define BT_LINKUP	0x1549A4
#define BT_FIND		0x15D1D0
#define BT_TOC_RDY	0x2E68		/* the TOC slots (TOC - n), gx values below */
#define BT_TOC_C	0x2E38
#define BT_TOC_REG	0x7AF0
#define BT_TOC_HD	0		/* the link thread's command head and awake word: no twin found (logged as 0) */
#define BT_TOC_AW	0
#define BT_TOC_PORTS	0
#define BT_TOC_FREE	0x7A78
#if LR_BT >= 11
#error "A01: LR_BT >= 11 (bt_reg) reads the pad ports word, which has no A01 twin yet"
#endif
#else
#define BT_HIDUP_W3	0xFBC10090
#define BT_NSPIN	10
#define BT_PAD_W2	0xF821FF71
#define BT_PAD_W3	0xFBA10078
#define BT_TOC_RDY	7032
#define BT_TOC_C	6992
#define BT_TOC_REG	24520
#define BT_TOC_HD	22576
#define BT_TOC_AW	22584
#define BT_TOC_PORTS	24472
#define BT_TOC_FREE	24408
#define BT_HCI_IN	0x2294FC	/* (msg, type): msg+0 = data, msg+8 = length; type 5 = HCI event */
#define BT_PUT		0x1E41E8	/* (queue, class, msg) */
#define BT_HIDUP	0x1E6B14	/* (msg): u16 prim, u8 idx, u8 type, u16 len, data at +8 (prim 0x8009) */
#endif

/* the ten spins (b . = 0x48000000) and where each one's handler exits */
#if BT_NSPIN
static const u32 bt_site[10] = { 0x1E6FAC, 0x2044AC, 0x2044D4, 0x2044D8, 0x204514, 0x204550,
				 0x2052A8, 0x20531C, 0x205394, 0x205424 };
static const u32 bt_land[10] = { 0x1E6FB0, 0x204554, 0x204554, 0x204554, 0x204554, 0x204554,
				 0x2054C8, 0x2054C8, 0x2054C8, 0x2054C8 };
/* the first word at each landing: ld r0,128(r1) / ld r3,16(r31) / ld r3,136(r31) */
static const u32 bt_lword[3] = { 0xE8010080, 0xE87F0010, 0xE87F0088 };
#endif

typedef u64 (*bt_f1)(u64);
typedef u64 (*bt_f2)(u64, u64);
typedef u64 (*bt_f3)(u64, u64, u64);

#if LR_BT >= 2
#if !defined(PS2HWEMU)
#define BT_LKR		0x216C38	/* (BD_ADDR_T *): the DM's link-key request */
#endif
#if !defined(PS2HWEMU)
#define BT_ADD		0x2166C0	/* (msg): the DM's handler for prim 0x2C08 (add / update a device), returns 1 */
#endif
#if !defined(PS2HWEMU)
#define BT_PAD		0x7E540		/* (idx, report, len): the pad copy */
#endif
#if !defined(PS2HWEMU)
#define BT_SCQ		0x328FEA	/* u16: the SC's queue; 0xFFFF until it registers (a put to it panics) */
#endif
#if !defined(PS2HWEMU)
#define BT_SLOTS	0x17791A8	/* u64[16]: the pad slots by index */
#endif
static f_desc_t bt_add_f = { (void *)BT_ADD, (void *)TOC };
#endif
#if LR_BT >= 4
#define BT_FSM		0x227F68	/* (def, u8 *state, event, a1, a2, a3): the table state-machine engine */
#define BT_DISC		0x20F50C	/* (handle, reason): builds + sends HCI Disconnect */
#define BT_DEF0		0x349EA8	/* DM security; 0x349EF0 L2CAP link; 0x349F58 L2CAP channel (the last) */
/* the hooked function's caller: the hook wrapper (patch.h) stores the original LR at 32 of the frame it was entered with */
#define BT_CALLER()	(*(volatile const u64 *)(*(volatile const u64 *)__builtin_frame_address(0) + 32))
typedef u64 (*bt_f6)(u64, u64, u64, u64, u64, u64);
#endif
#if LR_BT >= 11
static void bt_reg(void);
#endif
#if LR_BT >= 10	/* (and BT12 = 11) */
#define BT_NREC		8	/* BT11: only q records go here since BT8 (at most 4 held + their 2 / 3): room for LR_GXHOLD */
#define BT_MS()		((u32)(lr_tb() / LR_TB_PER_MS))	/* BT11: every bt line stamped (the hold vs link-up race) */
#elif LR_BT >= 5
#define BT_NREC		32
#endif
#if LR_BT >= 6
#if !defined(PS2HWEMU)
#define BT_EXPECT	0x93C98		/* (u8 bd[6], most significant byte first): BL2LNK command 2 -> 0x1E7420 -> HIDH record */
#endif
#if LR_BT >= 7
#if !defined(PS2HWEMU)
#define BT_HIDADD	0x1E7420	/* (BD_ADDR_T as u64): count / ready checks, then the add message to HIDH (queue 45) */
#endif
static f_desc_t bt_exp_f = { (void *)BT_HIDADD, (void *)TOC };
#else
static f_desc_t bt_exp_f = { (void *)BT_EXPECT, (void *)TOC };
#endif
#endif

#if LR_BT >= 7
#if !defined(PS2HWEMU)
#define BT_DATA		0x220B18	/* (msg): L2CAP data in, queue 5 class 3; u16 handle | flags at 0. Unknown link = freed */
#endif
#if !defined(PS2HWEMU)
#define BT_LINKUP	0x21FDCC	/* (msg): the DM's link-up, prim 0x2005, same queue; u16 handle at 6 */
#endif
#if !defined(PS2HWEMU)
#define BT_FIND		0x2279E0	/* (handle): the L2CAP link record or 0 */
#endif
static f_desc_t bt_find_f = { (void *)BT_FIND, (void *)TOC };
#define BT_NHOLD	4
#endif

/* all of the helper's BT state in one object: one TOC entry instead of one per variable (the 64 KB window) */
#define BT_KEYS		4
static struct bt_s
{
	f_desc_t hci_o, hid_o, put_o, lkr_o, pad_o;
#if LR_BT >= 4
	f_desc_t fsm_o, disc_o;
	u16 nf, h13;
#endif
#if LR_BT >= 5
	struct { u32 c; u16 def, ev; u8 s0, s1, pad[2]; } rec[BT_NREC];	/* def 0 = a disconnect: ev reason, s0/s1 handle */
	u32 rw, rr, spmin, lost;
	u8 spd;
#endif
#if LR_BT >= 6
	u8 exp[BT_KEYS];
#endif
#if LR_BT >= 7
	f_desc_t dat_o, up_o;
#if defined(LR_BT_EXITFIX) && !defined(PS2HWEMU)
	f_desc_t exl_o;
#endif
	u64 hold[BT_NHOLD];
	u8 dead[BT_NHOLD];
#endif
	u32 nin[16];
	u16 nh, nd, nm, ds4, n13;
	u8 nkey, last, busy;
	u8 var[BT_KEYS], ok[BT_KEYS];
	u8 key[BT_KEYS][24];		/* BD_ADDR_T 8 + key 16 */
#if LR_BT >= 10
} *Sp;	/* BT11: on the emulator's heap (lr_bt_install), out of the 64 KB window: room for LR_GXHOLD */
#define S	(*Sp)
#else
} S = { .last = 0xFF };
#endif
#define bt_hci_o	S.hci_o
#define bt_hid_o	S.hid_o
#define bt_put_o	S.put_o
#define bt_lkr_o	S.lkr_o
#define bt_pad_o	S.pad_o
#define bt_nin		S.nin
#define bt_nh		S.nh
#define bt_nd		S.nd
#define bt_nm		S.nm
#define bt_ds4		S.ds4
#define bt_nkey		S.nkey
#define bt_last		S.last
#define bt_var		S.var
#define bt_ok		S.ok
#define bt_key		S.key

static void bt_flush(void)
{
	if (S.busy)
		return;
	S.busy = 1;
	lr_log_flush();
	S.busy = 0;
}

#if !defined(BT_LEAN)
/* one log line: "bt <t> <a> <b> <10 bytes in hex>", written to the file at once */
static void __attribute__((noinline)) bt_line(char t, u32 a, u32 b, const u8 *p)
{
	static const char hx[] = "0123456789abcdef";
	char s[24];
	int j;

	for (j = 0; j < 10; j++)
	{
#if LR_BT >= 3
		/* HCI 0x18 (link key notification) = address, then the key: only the 6 address bytes are logged */
		u32 x = (a == 0x18 && j >= 6) ? 0 : p[j];
#else
		u32 x = p[j];
#endif

		s[2 * j] = hx[x >> 4];
		s[2 * j + 1] = hx[x & 15];
	}
	s[20] = 0;
#if LR_BT >= 10
	lr_log("bt %c %x %x %s @%u\n", t, a, b, s, BT_MS());
#else
	lr_log("bt %c %x %x %s\n", t, a, b, s);
#endif
	bt_flush();
}
#endif

#if defined(BT_LEAN)
/* 12-13 BT13 (BT_LEAN, Bananafuzzbuddy: BT + the PS-button menu in one helper): the raw event dump is the BT diag builds' only.
 * The hold's records only fed that dump */
#define bt_rec(def, ev, s0, s1, c)	((void)0)
#elif LR_BT >= 5
/* BT6: the engine / disconnect hooks store, the HCI-in hook writes (one producer thread, one consumer: index after data) */
static inline void bt_rec(u16 def, u16 ev, u8 s0, u8 s1, u32 c)
{
	u32 w = S.rw;

	if (w - S.rr >= BT_NREC)
	{
		S.lost++;
		return;
	}
	S.rec[w % BT_NREC].c = c;
	S.rec[w % BT_NREC].def = def;
	S.rec[w % BT_NREC].ev = ev;
	S.rec[w % BT_NREC].s0 = s0;
	S.rec[w % BT_NREC].s1 = s1;
	__asm__ volatile("lwsync" ::: "memory");
	S.rw = w + 1;
}

static void __attribute__((noinline)) bt_drain(void)
{
	u32 w = S.rw, any = 0;

	__asm__ volatile("lwsync" ::: "memory");
	while (S.rr != w)
	{
		u32 i = S.rr % BT_NREC;

		if (S.nf < BT_MAX)
		{
			S.nf++;
#if LR_BT >= 7	/* q 1 = held, 2 = given back, 3 = its link is gone: handle, slot */
#if LR_BT >= 10
			lr_log("bt q %x %x %x @%u\n", S.rec[i].def, S.rec[i].ev, S.rec[i].s0, S.rec[i].c);
#else
			lr_log("bt q %x %x %x\n", S.rec[i].def, S.rec[i].ev, S.rec[i].s0);
#endif
#else
			if (S.rec[i].def == 0)
				lr_log("bt d %x %x %x\n", (u32)S.rec[i].s0 | (u32)S.rec[i].s1 << 8, S.rec[i].ev, S.rec[i].c);
			else
				lr_log("bt f %x %x %02x%02x %x\n", S.rec[i].def, S.rec[i].ev, S.rec[i].s0, S.rec[i].s1, S.rec[i].c);
#endif
		}
		S.rr++;
		any = 1;
	}
	if (S.lost)
	{
		lr_log("bt f lost %d\n", S.lost);
		S.lost = 0;
		any = 1;
	}
#if LR_BT < 7
	if (any && !S.spd && S.spmin)
	{
		S.spd = 1;
		lr_log("bt s %x %x\n", S.spmin, (u32)(u64)__builtin_frame_address(0));
	}
#endif
	if (any)
		bt_flush();
}
#endif

#if LR_BT >= 6
/* d = HCI connection complete: [2] status, [3..4] handle, [5..10] address, least significant byte first */
static void __attribute__((noinline)) bt_expect(const u8 *d)
{
	u8 bd[8];
	int k, j;

	for (j = 0; j < 6; j++)
		bd[j] = d[10 - j];
	for (k = 0; k < bt_nkey; k++)
	{
		const u8 *q = bt_key[k];	/* BD_ADDR_T: u32 lap, u8 uap, pad, u16 nap */

#if LR_BT >= 7
		if (q[6] != bd[0] || q[7] != bd[1] || q[4] != bd[2] || q[1] != bd[3] || q[2] != bd[4] || q[3] != bd[5])
			continue;
		/* BT8: BT7's 0x93C98 only queued a command for the link thread and no record came of it on the console (no prim
		 * 0x800B in 4 runs): call the step that messages HIDH directly. a / t = that thread's awake word and the type of
		 * the command at its head (ff = none) */
		{
			u32 rdy = **(const volatile u8 * const *)(u64)(TOC - BT_TOC_RDY);
			u64 hd = BT_TOC_HD ? **(const volatile u64 * const *)(u64)(TOC - BT_TOC_HD) : 0, x = 0xFFFF;

#if LR_BT >= 9
			/* BT10: a DS4 the PS3 already lists as a controller (/setting/bt/controllerN, saved after the first BT connection)
			 * has its HIDH record from the app's init 0x79D58. HIDH 0x20B62C does not look for the address, so a second add
			 * makes a second record; its 800B moves the app's registry entry (TOC-24520) to the new idx while the link comes in
			 * on the first one, and 0x7CB5C(idx) then finds no entry = no pad slot (BT9 console 12-13 01:12). x = fffe: known */
			if (rdy && !S.exp[k])
			{
				/* entry +6: the address most significant byte first = nap (u16), then uap and the lap (u32) */
				const u8 *rg = *(const u8 * const *)(u64)(TOC - BT_TOC_REG);
				u32 lo = (u32)q[4] << 24 | (*(const u32 *)q & 0xFFFFFF), e;

				for (e = 0; e < 16; e++, rg += 12)
					if (*(const u16 *)(rg + 6) == *(const u16 *)(q + 6) && *(const u32 *)(rg + 8) == lo)
					{
						S.exp[k] = 1;
						x = 0xFFFE;
					}
			}
#endif
			if (rdy && !S.exp[k])
			{
				x = ((bt_f1)(void *)&bt_exp_f)(*(const u64 *)q & 0xFFFFFFFFFF00FFFFULL);
				S.exp[k] = (u32)x == 0;
			}
#if LR_BT >= 11
			bt_reg();
#endif
			lr_log("bt w k%d r%d c%d a%x t%x x%x\n", k, rdy, **(const volatile u8 * const *)(u64)(TOC - BT_TOC_C),
			       (BT_TOC_AW ? **(const volatile u32 * const *)(u64)(TOC - BT_TOC_AW) : 0), hd ? *(const u8 *)hd : 0xFF, (u32)x);
			bt_flush();
		}
#else
		if (S.exp[k] || q[6] != bd[0] || q[7] != bd[1] || q[4] != bd[2] || q[1] != bd[3] || q[2] != bd[4] || q[3] != bd[5])
			continue;
		/* 0x1E7420 drops the request while the ready byte is 0: then try again at the next connection */
		u32 rdy = **(const volatile u8 * const *)(u64)(TOC - BT_TOC_RDY);

		if (rdy)
		{
			S.exp[k] = 1;
			((bt_f1)(void *)&bt_exp_f)((u64)bd);
		}
		lr_log("bt w k%d r%d c%d\n", k, rdy, **(const volatile u8 * const *)(u64)(TOC - BT_TOC_C));
		bt_flush();
#endif
	}
}
#endif

#if LR_BT >= 7
/* BT8: the DS4 sends its first L2CAP request right after the connection; when it overtakes the DM's link-up the emulator frees
 * it (error 514) and the DS4 never repeats it. Such a packet is held and given back right after the link-up (same task). */
static void __attribute__((noinline)) bt_kill(u32 h)
{
	int k;

	for (k = 0; k < BT_NHOLD; k++)
		if (S.hold[k] && (*(const u16 *)S.hold[k] & 0xFFF) == h)
			S.dead[k] = 1;
}

/* h = a handle: its live packets in order; h = 0x1000: the dead ones (no link: the original frees them) */
static void __attribute__((noinline)) bt_release(u32 h)
{
	int k;

	for (k = 0; k < BT_NHOLD; k++)
	{
		u64 m = S.hold[k];

		if (m == 0 || (h == 0x1000 ? !S.dead[k] : (S.dead[k] || (*(const u16 *)m & 0xFFF) != h)))
			continue;
#if LR_BT >= 10
		bt_rec(h == 0x1000 ? 3 : 2, *(const u16 *)m & 0xFFF, (u8)k, 0, BT_MS());
#else
		bt_rec(h == 0x1000 ? 3 : 2, *(const u16 *)m & 0xFFF, (u8)k, 0, 0);
#endif
		S.hold[k] = 0;
		S.dead[k] = 0;
		((bt_f1)(void *)&S.dat_o)(m);
	}
}

#if defined(LR_BT_UPFIX)
static void bt_kick(u32 h);
#endif
PS2EMU_HOOKED_FUNCTION(u64, bt_data, (u64 msg))
{
	u32 h = *(const u16 *)msg & 0xFFF;
	int k;

	if (((bt_f1)(void *)&bt_find_f)(h) == 0)
		for (k = 0; k < BT_NHOLD; k++)
			if (S.hold[k] == 0)
			{
				S.dead[k] = 0;
				S.hold[k] = msg;
#if LR_BT >= 10
				bt_rec(1, (u16)h, (u8)k, 0, BT_MS());
#else
				bt_rec(1, (u16)h, (u8)k, 0, 0);
#endif
#if defined(LR_BT_UPFIX)
				bt_kick(h);
#endif
				return 0;
			}
	return ((bt_f1)(void *)&S.dat_o)(msg);
}

PS2EMU_HOOKED_FUNCTION(u64, bt_up, (u64 msg))
{
	u32 h = *(const u16 *)(msg + 6) & 0xFFF;
	u64 r;

	bt_release(0x1000);
	r = ((bt_f1)(void *)&S.up_o)(msg);
	bt_release(h);
	return r;
}

#if defined(LR_BT_UPFIX)
/* XR3s (12-14): the first-press stall. 0x2154A0(handle, 1) = the ACL-in callback that sends the DM's link-up; it does
 * so only for a state-2 record, once (+0x15 bit0). The DS4's first packet comes before the record is state 2 */
#if defined(PS2HWEMU)
#define BT_DMCC		0x1498B8	/* (bd, handle, x): the DM's connection-complete handler: the record -> state 2 */
#else
#define BT_DMCC		0x2138F4	/* (bd, handle, x): the DM's connection-complete handler: the record -> state 2 */
#endif
#if defined(PS2HWEMU)
#define BT_ACLUP	0x14B638
#else
#define BT_ACLUP	0x2154A0
#endif
static f_desc_t bt_cc_o, bt_aclup_f = { (void *)BT_ACLUP, (void *)TOC };

static void __attribute__((noinline)) bt_kick(u32 h)
{
	int k;

	for (k = 0; k < BT_NHOLD; k++)
		if (S.hold[k] && !S.dead[k] && (*(const u16 *)S.hold[k] & 0xFFF) == h)
		{
			lr_log("bt U %x\n", h);
			((bt_f2)(void *)&bt_aclup_f)(h, 1);
			return;
		}
}

PS2EMU_HOOKED_FUNCTION(u64, bt_cc, (u64 bd, u64 hd, u64 x))
{
	u64 r = ((bt_f3)(void *)&bt_cc_o)(bd, hd, x);

	bt_kick((u32)hd & 0xFFF);
	return r;
}
#endif
#endif

PS2EMU_HOOKED_FUNCTION(u64, bt_hci, (u64 msg, u64 type))
{
#if LR_BT >= 5 && !defined(BT_LEAN)
	if (S.rr != S.rw || S.lost)
		bt_drain();
#endif
	if ((u32)type == 5 && msg > 0xFFFF)
	{
		const u8 *d = *(const u8 * const *)msg;
		u32 n = *(const u32 *)(msg + 8);

#if LR_BT >= 7
		/* the link of a held packet is gone: it must not reach a later link with the same handle */
		if ((u64)d > 0xFFFF && n >= 6 && d[0] == 0x05 && d[2] == 0)
			bt_kill((u32)d[3] | (u32)d[4] << 8);
#endif
#if LR_BT >= 6
		if ((u64)d > 0xFFFF && n >= 11 && d[0] == 0x03 && d[2] == 0)
			bt_expect(d);
#endif
#if LR_BT >= 2
		/* the verdict on the last key given: HCI 0x06 authentication complete, status d[2] (0 = the key was right),
		 * or (BT3, 12-10 22:51 E01 run: the DS4 sends no 0x06) HCI 0x05 disconnection complete with reason d[5] ==
		 * 0x05 (authentication failure). One verdict per key reply: bt_last is cleared after it */
		if ((u64)d > 0xFFFF && bt_last < BT_KEYS && ((d[0] == 0x06 && n >= 3) || (d[0] == 0x05 && n >= 6 && d[5] == 0x05)))
		{
			u32 s = d[0] == 0x06 ? d[2] : 0x105;

			if (s == 0)
				bt_ok[bt_last] = 1;
			else if (!bt_ok[bt_last])
				bt_var[bt_last] = (u8)((bt_var[bt_last] + 1) % 3);
			lr_log("bt a k%d v%d s%x\n", bt_last, bt_var[bt_last], s);
			bt_flush();
			bt_last = BT_KEYS;
		}
#endif
#if defined(BT_LEAN)
#elif LR_BT >= 4
		if ((u64)d > 0xFFFF && n >= 2 && bt_nh < BT_MAX)
		{
			u32 op = n >= 5 ? (u32)d[3] | (u32)d[4] << 8 : 0;	/* 0x0E: d[3..4] opcode; 0x13: d[3..4] 1st handle */
			int keep = 1;

			if (d[0] == 0x0E && (op == 0x0C24 || op == 0x0C1A || op == 0x080D))
				keep = 0;
			else if (d[0] == 0x13)
			{
				keep = op + 1 != S.h13;
				S.h13 = (u16)(op + 1);
			}
			if (keep)
			{
				bt_nh++;
				bt_line('e', d[0], d[1], d + 2);
			}
		}
#else
		if ((u64)d > 0xFFFF && n >= 2 && bt_nh < BT_MAX && (d[0] != 0x13 || ++S.n13 <= 4))
		{
			bt_nh++;
			bt_line('e', d[0], d[1], d + 2);
		}
#endif
	}
#if LR_BT >= 4 && !defined(BT_LEAN)
	else if ((u32)type == 6 && msg > 0xFFFF && bt_nm < BT_MAX)
	{
		/* ACL in: [0..1] handle + flags, [2..3] length, [4..5] L2CAP length, [6..7] CID, [8] code, [9] id, [10..11] length */
		const u8 *d = *(const u8 * const *)msg;
		u32 n = *(const u32 *)(msg + 8);

		if ((u64)d > 0xFFFF && n >= 12 && d[6] == 1 && d[7] == 0 && (d[1] & 0x30) != 0x10)
		{
			bt_nm++;
			bt_line('l', (u32)d[0] | ((u32)d[1] & 15) << 8, d[8], d + 8);
		}
	}
#endif
	return ((bt_f2)(void *)&bt_hci_o)(msg, type);
}

#if LR_BT < 2
PS2EMU_HOOKED_FUNCTION(u64, bt_put, (u64 q, u64 cls, u64 msg))
{
	u32 qq = (u32)q, c = (u32)cls;

	if (bt_nm < BT_MAX && (qq == 0x0E || qq == 0x2C || c == 0x102))
	{
		bt_nm++;
		lr_log("bt m q%02x c%x p%04x\n", qq, c, msg > 0xFFFF ? *(const u16 *)msg : 0xFFFFu);
		bt_flush();
	}
	return ((bt_f3)(void *)&bt_put_o)(q, cls, msg);
}
#endif

#if LR_BT >= 11
/* BT12 diag (12-13: the app's start, BT10 x0 + slot refused): "bt r <pad ports in use of 8 (TOC-24472) << 16 | free slot counter
 * (TOC-24408)> <connected mask> <idx of registry entries 0-9>", "bt R 0 0 <entries 6-15>" (ee = no address). 0x7CB5C refuses a slot
 * at > 6 ports in use, or when the entry's port already has one */
static void __attribute__((noinline)) bt_reg(void)
{
	const u8 *rg = *(const u8 * const *)(u64)(TOC - BT_TOC_REG);
	const u64 *pt = *(const u64 * const *)(u64)(TOC - BT_TOC_PORTS);
	u8 ix[16];
	u32 e, n = 0, c = 0;

	for (e = 0; e < 16; e++, rg += 12)
	{
		ix[e] = (*(const u16 *)(rg + 6) || *(const u32 *)(rg + 8)) ? rg[0] : 0xEE;	/* ee = no address */
		c |= (u32)(rg[1] != 0) << e;
	}
	for (e = 0; e < 8; e++)
		n += pt[3 * e] != 0;
	bt_line('r', n << 16 | **(const volatile u32 * const *)(u64)(TOC - BT_TOC_FREE), c, ix);
	bt_line('R', 0, 0, ix + 6);
}
#endif

PS2EMU_HOOKED_FUNCTION(u64, bt_hid, (u64 msg))
{
	const u8 *m = (const u8 *)msg;

	if (msg > 0xFFFF)
	{
		u32 prim = *(const u16 *)m;

		if (prim == 0x8009)
		{
#if defined(BT_LEAN)
			u32 ty = m[3], len = *(const u16 *)(m + 4);
#else
			u32 idx = m[2] & 15, ty = m[3], len = *(const u16 *)(m + 4);
			const u8 *d = *(const u8 * const *)(m + 8);
			u32 k = ty == 1 ? bt_nin[idx]++ : 0;
#endif

#if LR_BT >= 2
			if (ty == 3 && len > 0x39)
				*(u16 *)(m + 4) = 0x31;
#endif

#if !defined(BT_LEAN)
			if ((u64)d > 0xFFFF && ((ty != 1 && bt_nd < BT_MAX) || (ty == 1 && k < BT_NIN)))
			{
				if (ty != 1)
					bt_nd++;
				bt_line('h', idx << 4 | ty, len, d);
			}
#endif
		}
#if !defined(BT_LEAN)
		else if (bt_nd < BT_MAX)
		{
			bt_nd++;
			bt_line('p', prim, 0, m + 2);
#if LR_BT >= 11
			if (prim == 0x8006)
				bt_reg();
#endif
		}
#endif
	}
	return ((bt_f1)(void *)&bt_hid_o)(msg);
}

#if LR_BT >= 4 && LR_BT < 7
PS2EMU_HOOKED_FUNCTION(u64, bt_fsm, (u64 def, u64 st, u64 ev, u64 a1, u64 a2, u64 a3))
{
	u64 r;
	u32 s0 = st > 0xFFFF ? *(volatile const u8 *)st : 0xFF;

	r = ((bt_f6)(void *)&S.fsm_o)(def, st, ev, a1, a2, a3);
#if LR_BT >= 5
	if (def - BT_DEF0 <= 0xB0 && st > 0xFFFF)
	{
		u32 sp = (u32)(u64)__builtin_frame_address(0);

		if (S.spmin == 0 || sp < S.spmin)
			S.spmin = sp;
		bt_rec((u16)def, (u16)ev, (u8)s0, *(volatile const u8 *)st, (u32)BT_CALLER());
	}
#else
	if (def - BT_DEF0 <= 0xB0 && st > 0xFFFF && S.nf < BT_MAX)
	{
		S.nf++;
		lr_log("bt f %x %x %02x%02x %x\n", (u32)def & 0xFFFF, (u32)ev, s0, *(volatile const u8 *)st, (u32)BT_CALLER());
	}
#endif
	return r;
}

PS2EMU_HOOKED_FUNCTION(u64, bt_disc, (u64 h, u64 rs))
{
#if LR_BT >= 5
	bt_rec(0, (u16)(rs & 0xFF), (u8)h, (u8)(h >> 8), (u32)BT_CALLER());
#else
	lr_log("bt d %x %x %x\n", (u32)h & 0xFFFF, (u32)rs & 0xFF, (u32)BT_CALLER());
	bt_flush();
#endif
	return ((bt_f2)(void *)&S.disc_o)(h, rs);
}
#endif

#if LR_BT >= 2
static int bt_same(const u8 *a, const u8 *b)
{
	/* BD_ADDR_T: u32 lap (24 bits), u8 uap, pad, u16 nap */
	return a[1] == b[1] && a[2] == b[2] && a[3] == b[3] && a[4] == b[4] && a[6] == b[6] && a[7] == b[7];
}

PS2EMU_HOOKED_FUNCTION(u64, bt_lkr, (u64 bd))
{
	const u8 *b = (const u8 *)bd;
	int k, j;

	for (k = 0; bd > 0xFFFF && k < bt_nkey; k++)
		if (bt_same(b, bt_key[k]))
		{
			u64 mq[4];
			u8 *m = (u8 *)mq, v = bt_var[k];
			const u8 *s = bt_key[k] + 8;

			for (j = 0; j < 4; j++)
				mq[j] = 0;
			*(u16 *)m = 0x2C08;
			for (j = 0; j < 8; j++)
				m[4 + j] = bt_key[k][j];
			m[12] = 1;	/* set trust */
			m[13] = 1;	/* trusted */
			m[14] = 1;	/* key present */
			for (j = 0; j < 16; j++)
				m[15 + j] = s[v == 0 ? j : v == 1 ? 15 - j : (j ^ 1)];
			bt_last = (u8)k;
			if (*(volatile const u16 *)(u64)BT_SCQ != 0xFFFF)
			{
				((bt_f1)(void *)&bt_add_f)((u64)m);
				lr_log("bt k%d v%d\n", k, v);
			}
			else
				lr_log("bt k%d: no SC\n", k);
			bt_flush();
			break;
		}
	return ((bt_f1)(void *)&bt_lkr_o)(bd);
}

/* DS4 short report 0x01 (from the id: LX LY RX RY, hat + face, L1 R1 L2 R2 SHARE OPTIONS L3 R3, PS TOUCH, L2 R2
 * analog) or 0x11 (the same block at +3) -> DS3 report 0x01: [2] SELECT L3 R3 START UP RIGHT DOWN LEFT, [3] L2 R2 L1 R1
 * TRI CIR CRO SQU, [4] PS, [6..9] sticks, [14..25] pressures UP RIGHT DOWN LEFT L2 R2 L1 R1 TRI CIR CRO SQU */
PS2EMU_HOOKED_FUNCTION(u64, bt_pad, (u64 idx, u64 rep, u64 len))
{
	/* per DS3 bit (byte 2 bit 0..7, then byte 3 bit 0..7): the DS4 source as (byte 5 or 6) << 8 | mask; the d-pad
	 * (byte 2 bits 4..7) comes from the hat. DS3 pressures [14..25] follow the bits UP RIGHT DOWN LEFT L2 R2 L1 R1
	 * TRI CIR CRO SQU (L2 / R2: the analog triggers) */
	static const u16 src[16] = { 0x510, 0x540, 0x580, 0x520, 0, 0, 0, 0,
				     0x504, 0x508, 0x501, 0x502, 0x480, 0x440, 0x420, 0x410 };
	static const u8 hat[9] = { 0x1, 0x3, 0x2, 0x6, 0x4, 0xC, 0x8, 0x9, 0 };	/* UP 1 RIGHT 2 DOWN 4 LEFT 8 */
	const u8 *r = (const u8 *)rep;
	u32 i = (u32)idx;

	if (rep > 0xFFFF && i < 16 && ((r[0] == 0x11 && (u32)len >= 12) || (r[0] == 0x01 && (u32)len >= 10 && (u32)len < 0x20)))
	{
		u64 bq[7];
		u8 *b = (u8 *)bq;
		const u8 *c = r + (r[0] == 0x11 ? 3 : 1);	/* the DS4 block: LX LY RX RY, hat+face, b1, PS, L2, R2 */
		u64 slot = *(volatile const u64 *)(u64)(BT_SLOTS + i * 8);
		u32 bits = (u32)hat[(c[4] & 15) > 8 ? 8 : (c[4] & 15)] << 4;
		int j;

		for (j = 0; j < 7; j++)
			bq[j] = 0;
		for (j = 0; j < 16; j++)
			if (c[src[j] >> 8] & src[j] & 0xFF)
				bits |= 1u << j;
		b[0] = 0x01;
		b[2] = (u8)bits;
		b[3] = (u8)(bits >> 8);
		b[4] = c[6] & 1;
		for (j = 0; j < 4; j++)
			b[6 + j] = c[j];
		for (j = 0; j < 12; j++)
			b[14 + j] = (bits & (0x10u << j)) ? 0xFF : 0;
		b[18] = c[7];
		b[19] = c[8];
		if (slot > 0xFFFF && *(volatile u32 *)(slot + 0x20) == 0)
#if LR_BT >= 8	/* the revision word: 0x7ECA8 inverts bytes 2-3 and reads PS (slot+0x44) only when it is > 2 */
			*(volatile u32 *)(slot + 0x20) = 3;
#else
			*(volatile u32 *)(slot + 0x20) = 1;
#endif
		if (!(bt_ds4 & (1u << i)))
		{
			bt_ds4 |= (u16)(1u << i);
			lr_log("bt 4 i%d id%02x l%d s%d\n", i, r[0], (int)(u32)len, slot > 0xFFFF);
			bt_flush();
		}
		return ((bt_f3)(void *)&bt_pad_o)(idx, (u64)b, 0x34);
	}
	return ((bt_f3)(void *)&bt_pad_o)(idx, rep, len);
}

static void bt_keys_read(void)
{
	int fd = ufs_open(0, (char *)"/tmp/prism_bt.key");
	u8 h[12];
	u32 n;

	bt_nkey = 0;
	if (fd < 0)
		return;
	if (ufs_read(fd, 0, h, 12) == 12 && h[0] == 'P' && h[5] == 'B' && h[6] == 'T' && h[7] == '1')
	{
		n = ((u32)h[8] << 24) | ((u32)h[9] << 16) | ((u32)h[10] << 8) | h[11];
		if (n > BT_KEYS)
			n = BT_KEYS;
		if (n && ufs_read(fd, 12, bt_key, n * 24) == (int)(n * 24))
			bt_nkey = (u8)n;
	}
	ufs_close(fd);
}
#endif

#if defined(LR_BT_OUT) && !defined(PS2HWEMU) && !defined(BT_LEAN)
/* 12-14 XR1 (BT session, Bananafuzzbuddy: "fix so when we get back from OPL DS4 controllers still work"): log what the
 * emulator SENDS to the BT chip. 0x1E5924(type, buf, len) = the one send point (5 = HCI command, incl. the CSR
 * vendor 0xFC00 BCCMD wrapper; 6 = ACL). Lines: "bt o <opcode> <plen> <10 param bytes>"; a vendor command adds
 * "bt O <n><varid:4> 0 <BCCMD data bytes>"; ACL out that is not an interrupt-channel DATA report: "bt a <len><handle:4> 0 <8.. bytes>".
 * Link key / PIN bytes are never logged */
#define BT_OUT		0x1E5924
static f_desc_t bt_out_o;
static u16 bt_no, bt_na;

static void __attribute__((noinline)) bt_out_line(char t, u32 a, u32 b, const u8 *p, u32 n, u32 cut)
{
	u8 x[10];
	u32 j;

	for (j = 0; j < 10; j++)
		x[j] = (j < n && j < cut) ? p[j] : 0;
	bt_line(t, a, b, x);
}

PS2EMU_HOOKED_FUNCTION(u64, bt_out, (u64 type, u64 buf, u64 len))
{
	const u8 *p = (const u8 *)buf;
	u32 n = (u32)len;

	if (buf > 0xFFFF && (u32)type == 5 && n >= 3 && bt_no < 300)
	{
		u32 op = (u32)p[0] | (u32)p[1] << 8;
		u32 cut = (op == 0x040B || op == 0x040D) ? 6 : 10;	/* key / PIN replies: the address only */

		bt_no++;
		bt_out_line('o', op, p[2], p + 3, n - 3, cut);
#if defined(LR_BT_XR2)
		/* XR2: the emulator's BCCMD SETREQ of varid 0x4846 (value 0, right after a pad slot) is the suspect that outlives the
		 * PS2 session. Turned into a GETREQ of the same varid: the chip answers with the same GETRESP, nothing is changed */
		if (op == 0xFC00 && n >= 12 && p[3] == 0xC2 && p[4] == 2 && p[5] == 0 && p[10] == 0x46 && p[11] == 0x48)
		{
			*(volatile u8 *)(p + 4) = 0;
			lr_log("bt X 4846 set->get\n");
		}
#endif
		if (op == 0xFC00 && n > 14)
			bt_out_line('O', n << 16 | p[10] | (u32)p[11] << 8, 0, p + 14, n - 14, 10);	/* n << 16: never 0x18 (bt_line's key mask) */
	}
	else if (buf > 0xFFFF && (u32)type == 6 && n >= 9 && (p[8] & 0xF0) != 0xA0 && bt_na < 60)
	{
		bt_na++;
		bt_out_line('a', n << 16 | p[0] | ((u32)p[1] & 15) << 8, 0, p + 8, n - 8, 10);
	}
	return ((bt_f3)(void *)&bt_out_o)(type, buf, len);
}
#endif

/* one copy of the inline hook_function (five hooks inline cost ~1.5 KB of the 64 KB window) */
#if defined(LR_BT_EXITFIX) && LR_BT >= 7 && !defined(PS2HWEMU)
/* fix C (12-15; re_notes/gxemu_bt_exit_list_2026-12-15.md): at its exit the emulator hands its 16 controller addresses back
 * and VSH saves each unknown one as a DS3 = a DS4 dead at the XMB. 0x8070C builds that list; the key-file addresses are
 * taken out of it. Not in mode 3: that start block goes to the next PS2 start, which needs the DS4 listed */
#define BT_EXL		0x8070C

PS2EMU_HOOKED_FUNCTION(void, bt_exl, (void))
{
	u64 l = 0x6E6424, t, m;	/* the last of 16 x BD_ADDR_T from 0x6E63AC */
	const u64 *q;
	int i, k;

	((bt_f1)(void *)&S.exl_o)(0);
	/* the mode the one caller (0x4FA14) read before the waits and hands on to 0x584CC; chk_r30.py: this function never writes r30 */
	__asm__ volatile("mr %0,30" : "=r"(m));
	q = (const u64 *)S.key;
	__asm__ volatile("" : "+r"(l));
	if (m != 3)
		for (i = 16; i; i--, l -= 8)
			for (k = 0; k < 3 * BT_KEYS; k += 3)	/* an unused key is all zero: it matches an empty slot, no change */
			{
				t = *(volatile u64 *)l ^ q[k];
				if ((((t << 48) | (t >> 16)) & ~0xFFULL) == 0)	/* all but byte 5 (padding) */
					*(volatile u64 *)l = 0;
			}
}
#endif

#if defined(LR_BT_EXITFIX) && defined(PS2HWEMU)
/* fix C on ps2_emu (12-15): every exit goes through 0x1F03C(mode). It copies the 16 x BD_ADDR_T at S + 0x21C (S = 0x500D68)
 * into the message for the XMB, which saves an unknown one as a DS3 = a DS4 dead at the XMB. 0x1FC8C puts each pad added
 * at run time there. The key-file addresses are taken out before the original runs */
#define BT_EXL		0x1F03C
static f_desc_t bt_exl_o;

PS2EMU_HOOKED_FUNCTION(u64, bt_exl, (u64 mode))
{
	const u64 *q = (const u64 *)bt_key;
	u64 l = 0x500F84 + 15 * 8;
	int i, k;

	__asm__ volatile("" : "+r"(l));
	for (i = 16; i; i--, l -= 8)
		for (k = 0; k < 3 * BT_KEYS; k += 3)	/* an unused key is all zero: it matches an empty slot, no change */
		{
			u64 t = *(volatile u64 *)l ^ q[k];

			if ((((t << 48) | (t >> 16)) & ~0xFFULL) == 0)	/* all but byte 5 (padding) */
				*(volatile u64 *)l = 0;
		}
	return ((bt_f1)(void *)&bt_exl_o)(mode);
}
#endif

static void __attribute__((noinline)) bt_hook(u64 a, void *f, f_desc_t *o)
{
	hook_function(a, f, o);
}

/* lr_opl.c at stage2 entry (OPL starts), next to lr_usbcen_install */
int lr_bt_install(void)
{
	/* the functions hooked and their first four words (moved into the trampolines: none is PC-relative) */
	static const u32 hk[][5] = {
		{ BT_HCI_IN, 0xF821FF71, 0x7C0802A6, 0xFBE10088, 0xF80100A0 },
#if defined(LR_BT_OUT) && !defined(PS2HWEMU) && !defined(BT_LEAN)
		{ BT_OUT, 0xF821FF71, 0x7C0802A6, 0xFBE10088, 0xF80100A0 },
#endif
		{ BT_HIDUP, 0xF821FF61, 0x7C0802A6, 0xFBA10088, BT_HIDUP_W3 },
#if LR_BT >= 2
		{ BT_LKR, 0xF821FF81, 0x7C0802A6, 0xFBE10078, 0xF8010090 },
		{ BT_PAD, 0x2B83000F, 0x7C0802A6, BT_PAD_W2, BT_PAD_W3 },	/* mflr r0: the trampoline sets ctr first */
#if LR_BT >= 4
#if LR_BT < 7	/* BT8: no state-machine / disconnect log (room in the 64 KB window) */
		{ BT_FSM, 0xF821FF71, 0x7C0802A6, 0xFB810070, 0xFBA10078 },
		{ BT_DISC, 0xF821FF71, 0x7C0802A6, 0xFB810070, 0xFBA10078 },
#endif
#if LR_BT >= 7
		{ BT_DATA, 0xF821FF81, 0x7C0802A6, 0xFBC10070, 0xFBE10078 },
		{ BT_LINKUP, 0xF821FF71, 0x7C0802A6, 0xFB810070, 0xFBA10078 },
#if defined(LR_BT_UPFIX)
		{ BT_DMCC, 0xF821FF71, 0x7C0802A6, 0xFB810070, 0xFBA10078 },
#endif
#if defined(LR_BT_EXITFIX) && LR_BT >= 7 && !defined(PS2HWEMU)
		{ BT_EXL, 0xE962A020, 0x7C0802A6, 0xF821FF61, 0xF80100B0 },
#endif
#if defined(LR_BT_EXITFIX) && defined(PS2HWEMU)
		{ BT_EXL, 0xF821F8F1, 0x7C0802A6, 0xFBC10700, 0xEBC28B58 },
#endif
#endif
#endif
#else
		{ BT_PUT, 0xF821FF61, 0x7C0802A6, 0xFB610078, 0xFB810080 },
#endif
	};
#if BT_NSPIN
	const u32 *site = bt_site, *land = bt_land, (*h)[5] = hk;
#else
	const u32 (*h)[5] = hk;
#endif
	int k, j = 0;

#if defined(BT_LEAN)
	/* BT13 (12-13, the app session's option a): no key file = no BT at all. Nothing patched, nothing hooked, no heap: the
	 * start is the PS-button release's exactly (the app writes /tmp/prism_bt.key only with its BT row on) */
	k = ufs_open(0, (char *)"/tmp/prism_bt.key");
	if (k < 0)
	{
		lr_log("bt: no key, off\n");
		lr_log_flush();
		return 0;
	}
	ufs_close(k);
#endif
#if LR_BT >= 10
	Sp = malloc(sizeof(*Sp));
	if (!Sp)
	{
		lr_log("bt: no heap, no patch\n");
		lr_log_flush();
		return -1;
	}
	memset(Sp, 0, sizeof(*Sp));
	S.last = 0xFF;
#endif
#if defined(BT_LEAN)
	bt_keys_read();
	if (!bt_nkey)
	{
		lr_log("bt: no key, off\n");	/* a bad or empty file: S stays allocated (~0.8 KB), nothing patched */
		lr_log_flush();
		return 0;
	}
#endif

	/* the emulator addresses through registers the compiler cannot fold against our own symbols (lr_usbcen.c LR_MV) */
#if BT_NSPIN
	__asm__ volatile("" : "+r"(site), "+r"(land), "+r"(h));
#else
	__asm__ volatile("" : "+r"(h));
#endif
#if BT_NSPIN
	for (k = 0; k < BT_NSPIN; k++)
	{
		u32 lw = *(volatile const u32 *)(u64)land[k];

		if (*(volatile const u32 *)(u64)site[k] != 0x48000000 ||
		    (lw != bt_lword[0] && lw != bt_lword[1] && lw != bt_lword[2]))
			goto no;
	}
#endif
	for (k = 0; k < (int)(sizeof(hk) / sizeof(hk[0])); k++)
		for (j = 0; j < 4; j++)
			if (((volatile const u32 *)(u64)h[k][0])[j] != h[k][1 + j])
				goto no;
#if BT_NSPIN
	for (k = 0; k < BT_NSPIN; k++)
	{
		*(volatile u32 *)(u64)site[k] = 0x48000000 | (land[k] - site[k]);	/* b <exit> */
		clear_icache((void *)(u64)site[k], 4);
	}
#endif
	bt_hook(BT_HCI_IN, bt_hci, &bt_hci_o);
#if defined(LR_BT_OUT) && !defined(PS2HWEMU) && !defined(BT_LEAN)
	bt_hook(BT_OUT, bt_out, &bt_out_o);
#if defined(LR_BT_XR2)
	lr_log("bt: XR2 out-log in, 4846 set->get\n");
#else
	lr_log("bt: XR1 out-log in\n");
#endif
#endif
	bt_hook(BT_HIDUP, bt_hid, &bt_hid_o);
#if LR_BT >= 2
#if !defined(BT_LEAN)
	bt_keys_read();
#endif
	bt_hook(BT_LKR, bt_lkr, &bt_lkr_o);
	bt_hook(BT_PAD, bt_pad, &bt_pad_o);
#if LR_BT >= 4
#if LR_BT < 7
	bt_hook(BT_FSM, bt_fsm, &S.fsm_o);
	bt_hook(BT_DISC, bt_disc, &S.disc_o);
#endif
#if LR_BT >= 7
	bt_hook(BT_LINKUP, bt_up, &S.up_o);
	bt_hook(BT_DATA, bt_data, &S.dat_o);
#if defined(LR_BT_UPFIX)
	bt_hook(BT_DMCC, bt_cc, &bt_cc_o);
#if defined(LR_BT_EXITFIX) && defined(PS2HWEMU)
	lr_log("bt: XR3s link-up fix in\n");
	bt_hook(BT_EXL, bt_exl, &bt_exl_o);
	lr_log("bt: exit fix in\n");
#elif defined(LR_BT_EXITFIX) && LR_BT >= 7
	bt_hook(BT_EXL, bt_exl, &S.exl_o);
#else
	lr_log("bt: XR3s link-up fix in\n");
#endif
#endif
#if LR_BT >= 11
	lr_log("bt: BT12d in, %d keys\n", bt_nkey);
#elif defined(BT_LEAN)
#if defined(PS2HWEMU)
	lr_log("bt: BT13a in, %d keys\n", bt_nkey);
#elif defined(LR_BT_EXITFIX)
	lr_log("bt: BT15b in, %d keys\n", bt_nkey);	/* link-up fix + exit fix */
#else
	lr_log("bt: BT13 in, %d keys\n", bt_nkey);
#endif
#elif LR_BT >= 10 && defined(PS2HWEMU)
	lr_log("bt: BT11a in, %d keys\n", bt_nkey);
#elif LR_BT >= 10
	lr_log("bt: BT11 in, %d keys\n", bt_nkey);
#elif LR_BT >= 9
	lr_log("bt: BT10 in, %d keys\n", bt_nkey);
#elif LR_BT >= 8
	lr_log("bt: BT9 in, %d keys\n", bt_nkey);
#else
	lr_log("bt: BT8 in, %d keys\n", bt_nkey);
#endif
#elif LR_BT >= 6
	lr_log("bt: BT7 in, %d keys\n", bt_nkey);
#elif LR_BT >= 5
	lr_log("bt: BT6 in, %d keys\n", bt_nkey);
#else
	lr_log("bt: BT5 in, %d keys\n", bt_nkey);
#endif
#else
	lr_log("bt: BT2 in, %d keys\n", bt_nkey);
#endif
#else
	bt_hook(BT_PUT, bt_put, &bt_put_o);
	lr_log("bt: BT1 in: 10 spins -> exits, hci/put/hid logs\n");
#endif
	lr_log_flush();
	return 0;
no:
	lr_log("bt: unknown code %d %d, no patch\n", k, j);
	lr_log_flush();
	return -1;
}
#endif
