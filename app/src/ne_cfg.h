/* Prism on non-BC consoles (lr/netemu/PRISM_SLIM_DESIGN.md): what a PS2 start tells the NE module that Prism
 * installs in netemu's flash file (lr/netemu, ne18). The module reads /dev_hdd0/tmp/prism_ne.cfg (key=value
 * lines, at most 1024 bytes) when netemu opens the disc, and acts ONLY if the title Cobra mounts contains carrier=.
 * Plain C with no console calls: host/ne_cfg_test.c runs this file on the PC. */
#ifndef PRISM_APP_NE_CFG_H
#define PRISM_APP_NE_CFG_H

#define NE_CFG_FILE	"/dev_hdd0/tmp/prism_ne.cfg"
#define NE_CFG_MAX	1023		/* the module reads 1024 bytes */
#define NE_PATH_MAX	255		/* the module's iso[256] and carrier[256] (ne18) */
#define NE_ID_MAX	15		/* the module's id[16] */
#define NE_CARRIER	"/dev_hdd0/PS2ISO/Prism Launcher.iso"	/* launch.c CARRIER: a USB game is served in its place */
#define NE_WAIT_MS	20000		/* the USB wait: the slim's devices arrived at +8.3 s, the E01's at +14 s (12-02) */

typedef struct
{
	int usb;		/* 1: on a USB drive, served through NE_CARRIER; 0: an HDD ISO, mounted itself */
	const char *dev_path;	/* usb: the image's place on the drive, "/PS2ISO/X.ISO" (usbps2_rel) */
	const char *mounted;	/* the full path Prism mounts: NE_CARRIER (usb) or the ISO (hdd) */
	const char *serial;	/* SYSTEM.CNF's ("SLUS_212.43"), for the patch file's section; "" or NULL = none */
	int online;		/* the PS2 network adapter (smap=1 dma=1) */
	const char *ns_keys;	/* Network source (lr/netsrv/app_ns): the module's ns= nsfile= nsip= lines (nsrc_cfg_keys), or NULL.
				   Set: served from ps3netsrv through NE_CARRIER: mode=iso, no iso= and no wait= (no USB device) */
	int usbhs;		/* 0.97 test 13 (lr/netemu_usbhs/uhs1/SHIP_PLAN.md): Settings' "PS2 USB 2.0 speed": usbhs=2, for a usb
				   game ONLY (Bananafuzzbuddy's G8 rule); an HDD or network game never gets it */
	int video;		/* 0.99 (vidset_core.h): the picture size, video=1..4 (native, 720p, 1080i, 1080p), for every kind of start.
				   0 (auto) or anything out of range: no line, the module does as before. A module without it ignores the line */
	int cheats;		/* 0.99 (the patch apply path): 1 = /dev_hdd0/tmp/prism_cheats.cht holds THIS start's cheats (written whole and
				   read back just before): cheats=1, the line before video=. Anything else: no line, and the module reads no
				   cheats file at all (its cfg.cheats stays 0), so a file left by another start is never read.
				   Behind video, so the older initialisers stay valid; in the FILE the last line is still video= */
	int fix;		/* 0.99 test 7 (lagfix_core.h): 3 = less input delay: fix=3, the line between cheats= and video=. Anything
				   else: no line, the module does as before. A module without it ignores the line.
				   The LAST field, so the older initialisers stay valid */
} ne_launch_t;

/* The cfg text for one start into out (NUL-terminated). Returns its length (0.94: every start gets a cfg;
 * an HDD game with online off gets mode=net without smap / dma, for the PS2's USB port); or a refusal, nothing written that could be used:
 *   -1 the text would not fit in n or in NE_CFG_MAX
 *   -2 a path longer than NE_PATH_MAX (the module would drop it)
 *   -3 bad input: a missing path, a usb game without dev_path, a line break in a path, ns_keys with usb set or not three
 *      "ns=" "nsfile=" "nsip=" lines
 * A serial the module could not take (not letters, digits, '_' '.' '-', or over 15) is left out, not refused. */
int ne_cfg_text(char *out, int n, const ne_launch_t *l);

#endif
