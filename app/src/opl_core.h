/* 0.86: OPL for Prism from Prism's PS2 list (0.87: the OPL owner's G12 ship set, lr/opl/HANDOFF_G12_TO_54.md):
 * the part with no console calls (host/opl_test.py builds it on the PC). opl.c is the console side.
 *
 * What an OPL start is (SHIPSET section 3), in this order: the helper's sha256 checked; the one-shot trigger
 * "PRISMLR1\nmode=opl\nlun=N\n" (512 bytes, '\n'-padded) in the helper's trigger file; the emulator's stage2 path-mapped
 * (Cobra, through webMAN) to the OPL helper; "Prism OPL.iso" mounted as a PS2 disc from /dev_hdd0/PS2ISO; this
 * console's own start block sent WITHOUT the 'P' (ps2cap_send_opl). On the PS3's own reader LUN 0 is the Memory Stick
 * slot, 1 the SD slot, 2 CompactFlash (cardcheck.h: LUN = slot). */
#ifndef PRISM_APP_OPL_CORE_H
#define PRISM_APP_OPL_CORE_H
#include <ppu-types.h>
#include "games.h"
#include "discid.h"

#define OPL_NONE	0	/* netemu (no PS2 hardware) or a model Prism could not read: no OPL */
#define OPL_GX		1	/* ps2_gxemu: CECHC / CECHE (check.c model family 2) */
#define OPL_HW		2	/* ps2_emu, "hwemu": CECHA / CECHB (model family 1); OPL ran on the A01 tester's (0.86.1) */

#define OPL_TRIG_SZ	512
/* the carrier: in the package (build_app.sh pins it by this sha256), and the ONLY place it was ever run from */
#define OPL_ISO_SRC	"/dev_hdd0/game/PRSM00001/USRDIR/setup/opl.iso"
#define OPL_ISO		"/dev_hdd0/PS2ISO/Prism OPL.iso"
#define OPL_ISO_NAME	"Prism OPL.iso"
/* 0.87: the G12 carrier (PRISM_OPL_G12.iso d7ed8bb5 sha1; Mode 6 default for Prism-card games), shipped as Prism OPL.iso.
 * 0.90: PADEMU (EXPERIMENTAL) carrier, lr/opl/carrier/out/release_090 (SHIPSET_090.md); the helpers unchanged = 0.87 pins.
 * 0.93 (Bananafuzzbuddy 12-10): the carrier is chosen BY CONSOLE FAMILY: each opl_helper_t carries its own iso_src / iso_sha /
 * iso_size. Ship set lr/opl/carrier/out/release_093 (SHIPSET_093.md):
 *   E01 (OPL_GX): setup/opl.iso = "Prism OPL.iso" = M17 ("Prism pad v2 + fixed USB"), console-tested 12-10 (OPL_ISO_*);
 *   A01 (OPL_HW): setup/opl_hw.iso = "Prism OPL A01.iso" = build A (m15b: 2049 PADEMU + 2023 usbd), the build that passed
 *   for the CECHA tester (OPL_ISO_*_HWA). -DOPL_HW_CARRIER_M17=1 (build_app.sh OPL_HW_M17=1) gives the A01 the M17
 *   carrier too (the second package): its entry then points at setup/opl.iso and no opl_hw.iso is packaged.
 * The HDD copy keeps ONE name for both ("Prism OPL.iso", OPL_ISO); opl_remove deletes it when it is either carrier. */
#define OPL_ISO_SHA	"d1384256f2b73c0b11a786a3cc575e4428eccc43da3a46065a1044f8a734242c"
#define OPL_ISO_SIZE	3932160ULL
#define OPL_ISO_HWA_SRC	"/dev_hdd0/game/PRSM00001/USRDIR/setup/opl_hw.iso"
#define OPL_ISO_HWA_SHA	"2069cf65c6c5a9561001b5bd8e2fad0049be7767cea781a2150cb4da8a0131d2"
#define OPL_ISO_HWA_SIZE	3899392ULL
/* an OPL entry's path in the lists (games.c, GAMES_LIST, the face's PRISMREQ1): not a file, and never the carrier's
 * own path, which the face would hand to webMAN (a plain PS2 start: OPL with no card) */
#define OPL_PATH_FMT	"opl:lun=%d"

typedef struct
{
	int emu;
	const char *src;	/* in the package (USRDIR/setup) */
	const char *dst;	/* on the hard disk: a name of its own. NOT the 11-28 opl3c helper's name on the E01 */
	const char *flash;	/* the stage2 Cobra copies into the emulator: mapped to dst for one start */
	const char *trigger;	/* the helper's one-shot trigger file */
	const char *sha;	/* sha256 of the tested build (lr/out/lr_opl_*.tested; build_app.sh checks the two agree) */
	const char *iso_src;	/* 0.93: this family's carrier in the package (USRDIR/setup) */
	const char *iso_sha;	/* its sha256 (build_app.sh checks it against the ship set) */
	u64 iso_size;		/* its size (the entry's size in the list) */
} opl_helper_t;

/* model family (check.c model_family) and chk.ps2_ok: OPL_GX, OPL_HW or OPL_NONE */
int opl_emu_for(int family, int ps2_ok);
/* the helper for emu, or NULL (OPL_NONE) */
const opl_helper_t *opl_helper(int emu);
/* 0.95.2: the helper for a start with Bluetooth on: gx = the same one, hw = its own (opl_core.c) */
const opl_helper_t *opl_helper_bt(int emu);
/* 0.95 (Bananafuzzbuddy 12-13): "Bluetooth DS4 (experimental)", gxemu (CECHC / CECHE); 0.95.2: hwemu (CECHA / CECHB) too. ONE gx helper, the BT session's BT13
 * (lr_opl_bt13h_g5 b0c5cdbd = BT13 0dc9444c + the USB plug-in hold LR_GXHOLD; BT10's Bluetooth + the m17pb PS-button menu / headset levels; "bluetooth and ps button to fit
 * together"). It does NOTHING Bluetooth-related unless /dev_hdd0/tmp/prism_bt.key is there (BT session's test_bt13_nokey:
 * no key = m17pb's emulator memory but for the hooks both install). So the setting IS the key file: on = made from the
 * registry at every OPL start, off = deleted before every OPL start (opl.c pick). Superseded for gx: m17pb (f284b3b0)
 * and the 0.95 test builds' separate BT10 slot (3daec5bb). */
#define OPL_BT_HAS_PB	1
/* 0.93: 1 = sha is either family's carrier (the HDD copy "Prism OPL.iso" is one or the other) */
int opl_iso_sha_known(const char *sha);
/* 0.93: the carrier's size for emu (the entry's size), 0 for OPL_NONE */
u64 opl_iso_size_for(int emu);
/* the trigger for card reader LUN lun (0..2): 0, out filled (OPL_TRIG_SZ bytes); -1 = no such LUN */
int opl_trigger(char out[OPL_TRIG_SZ], int lun);
/* 1 = path names the OPL carrier (any folder, any case): it is left out of every list Prism builds */
int opl_is_carrier(const char *path);
/* an OPL entry's LUN, or -1 when g is not an OPL entry (kind KIND_OPL and a path OPL_PATH_FMT makes) */
int opl_lun_of(const game_t *g);
/* 0.87 (G12, Bananafuzzbuddy 12-01): after the scan, ONE entry "OPL" appended while n < max, when lun (0..2) is the first card read
 * that holds a game OPL lists (opl_file_listed over lr_fs_list_opl); none for lun < 0 or OPL_NONE. The helper serves every
 * ready card, so lun is only the trigger's lun=. Returns the new count. size = the carrier's (shown as the entry's size). */
int opl_add_entry(game_t *list, int n, int max, int emu, u64 size, int lun);

/* 0.87: OPL for Prism's own listing rule, read from the fork (opl_core.c has the sources and line of reasoning) */
#define OPL_NAME_MAX	160	/* supportbase.h ISO_GAME_NAME_MAX */
#define OPL_CNF_MAX	1024	/* ps2cnf.c CNF_LEN_MAX: OPL reads at most 1023 bytes of SYSTEM.CNF */
#define OPL_CNF_PATH	64	/* ps2cnf.h CNF_PATH_LEN_MAX */
#define OPL_FMT_OLD	1	/* "SLUS_209.46.Name.iso": listed without opening the file */
#define OPL_FMT_PLAIN	2	/* any other name: listed when the image's SYSTEM.CNF gives a BOOT2 start name */
/* a file name (no folder): 0 = OPL skips it, OPL_FMT_OLD or OPL_FMT_PLAIN */
int opl_name_format(const char *name);
/* 1 = SYSTEM.CNF (cnf, n bytes) gives a BOOT2 start name OPL takes (ps2cnfGetBootFile + GetStartupExecName) */
int opl_cnf_boot2(const char *cnf, int n);
/* the raw-CD header in an image's first 16 bytes: 16 (mode 1) or 24 (mode 2), the user data's offset in a 2352-byte
 * sector; 0 = none (2048-byte sectors) */
int opl_raw_hdr(const unsigned char s[16]);
/* 1 = OPL lists this whole file (name without folder; its bytes through rd/ctx from byte 0). A "ZISO" image counts on its
 * magic alone: the app cannot inflate it to read SYSTEM.CNF (the one gap) */
int opl_file_listed(const char *name, void *ctx, disc_rd rd);
#endif
