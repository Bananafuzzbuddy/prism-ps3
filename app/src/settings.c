/* SETTINGS (v0.15): what the console is, whether PS2 games from the card work here, the one-time
 * setup (set up / remove, each after a question), the storage devices and their free space, a
 * probe log. */
#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "look.h"
#include "screens.h"
#include "check.h"
#include "ne_install.h"	/* Prism on non-BC consoles */
#include "ne_prism.h"
#include "ne_keep.h"	/* the next update: the Install box's line about the keys */
#include "ne_gate.h"	/* 0.90: ne_row */
#include "setup.h"
#include "help.h"
#include "covers.h"
#include "launch.h"
#include "sfx.h"	/* v0.73: menu_sounds_on */
#include "version.h"
#include "opl.h"		/* 0.95: opl_emu (the Bluetooth DS4 row) */
#include "opl_bt.h"
#include "bt_pads_ps3.h"	/* 0.97 RC2: Bluetooth pads under netemu */
#include "ctlfix.h"	/* 12-15: the false DS4 records */
#include "xmb_face.h"	/* 12-04: Prism's face over the XMB at start-up (lr/vshplug mod39) */
#include "usbhs.h"
#include "vidset.h"	/* 0.99: the PS2 picture size row */
#include "netgames.h"	/* 0.97 test 9: Network games */
#include "netg_entry.h"	/* 0.98 test 1: the addresses typed on the page */
#include "netg_own.h"
#include "set_layout.h"
#ifdef PRISM_HOME_BAR
#include "dnsfind.h"	/* 0.99: the NETWORK page's server list */
#ifdef PRISM_PATCH_APPLY
#include "patchpick.h"	/* 0.99: the player's own patch and cheat files, picked per game */
#endif
#ifdef PRISM_CONFIG_APPLY
#include "cfgset.h"	/* 0.99: PS2 game configs from the installed pack, on / off */
#endif
#ifdef PRISM_CONFIG_FETCH
#include "cfgsrc.h"	/* 0.99 (Bananafuzzbuddy 12-25): configs from an https address the player types */
#include "filesrc.h"	/* 0.99 test 9: patch and cheat files too */
#ifdef PRISM_FILE_FETCH	/* what the address row says where PS2 games do not start under netemu */
#define CFGSRC_FOR	"Game files from an address work under netemu"
#else
#define CFGSRC_FOR	"PS2 game configs work under netemu"
#endif
#endif
#endif

/* v0.36: "Start Prism with the console" removed (Bananafuzzbuddy, 11-23: no better start-up method exists) */
/* v0.46: Help first (the row the screen opens on) */
/* v0.55: the card's PS2 games in webMAN's list, right under the setup it needs; v0.57: Game covers */
/* v0.61: the PSP launcher games start with (launch.c psp_launcher_*) */
/* v0.80: ACT_PPSD, whether PPSSPP starts the game at once (launch.h PPS_BOOT_FILE) or opens its own list */
enum { ACT_HELP, ACT_SETUP, ACT_WMSC, ACT_COVERS, ACT_PSPL, ACT_PPSD, ACT_SOUND, ACT_BG, ACT_NETG,
#ifdef PRISM_HOME_BAR
	ACT_PATCH,	/* 0.99 (Bananafuzzbuddy 12-25): the patch search of the NETWORK page (patchpick.c patches_browse) */
	ACT_DNS,	/* 0.99 (Bananafuzzbuddy 12-25): the NETWORK page's list of PS2 online servers (dnsfind.h) */
#endif
#ifdef PRISM_CONFIG_APPLY
	ACT_CFG,	/* 0.99 (Bananafuzzbuddy 12-25): PS2 game configs from the player's installed pack, on / off (cfgset.h) */
#endif
#ifdef PRISM_CONFIG_FETCH
	ACT_CFGSRC,	/* 0.99 (Bananafuzzbuddy 12-25): the player's own address for configs, and the fetch of one game's (cfgsrc.h) */
#endif
	ACT_USBHS,
#ifdef PRISM_NE_VIDEO
	ACT_VIDEO,	/* 0.99 (vidset.h): only in a package whose netemu reads the setting */
#endif
	ACT_NAMES, ACT_XMB, ACT_XMB_AUTO, ACT_XMB_COMBO, ACT_BT, ACT_CTLFIX, ACT_RECHECK, ACT_PROBE, ACT_WMFIX, N_ACT };	/* 0.95: ACT_BT */	/* v0.73: ACT_SOUND; 1.00: ACT_NAMES; 12-04: ACT_XMB */

static int st_covers;	/* v0.57: the Game covers page is up (covers.c) */

/* 0.97 test 9: the Network games row: the server in netgames.txt, read again every 2 s at most (not every frame) */
static int ng_age = 1000;	/* 0.98 test 1: the row is read again at once after a save */

static const char *netg_row(void)
{
	static char b[96];
	ng_cfg c;
	int r;

	if (b[0] && ng_age++ < 120)
		return b;
	ng_age = 0;
	r = ng_load(&c);
	if (r == 1)
		snprintf(b, sizeof b, "Network games: %s (X: test)", c.server);
	else
		snprintf(b, sizeof b, r < 0 ? "Network games: netgames.txt cannot be used" : "Network games: not set up");
	return b;
}

#ifdef PRISM_CONFIG_FETCH
/* 0.99: the site the player typed, read again every 2 s at most and at once after the screen was open */
static int cs_age = 1000;

static const char *cfgsrc_row(void)
{
	static char b[96];
	char v[80];

	if (b[0] && cs_age++ < 120)
		return b;
	cs_age = 0;
#ifdef PRISM_FILE_FETCH
	files_row_text(v, sizeof v);	/* 0.99 test 9: config, patch and cheat files, each from an address the player types (filesrc.h) */
	snprintf(b, sizeof b, "Game file addresses: %.12s", v);	/* 31 letters at most: a longer row is cut on the NETWORK page */
#else
	configs_row_text(v, sizeof v);
	if (strlen(v) > 28)
		strcpy(v + 25, "...");
	snprintf(b, sizeof b, "Your config address: %s", v);
#endif
	return b;
}
#endif

/* v0.49: the last row is there only while webMAN's Auto-Play is on */
#ifdef PRISM_NE_VIDEO
/* 0.99: the default for every PS2 game with no size of its own */
static const char *vid_row(void)
{
	static char s[48];

	snprintf(s, sizeof s, "PS2 picture size: %s", vid_label(vid_default()));
	return s;
}
#endif

static int n_act(void)
{
	return chk.wm_autoplay == 1 ? N_ACT : N_ACT - 1;
}

/* 0.99 (Bananafuzzbuddy 12-25): HOME's network and controller icons open this page with only their rows (st_group). Bananafuzzbuddy 12-26:
 * the gear's page does not repeat them: it shows the rows that are on neither short page. The chosen row stays an
 * ACT_ number; the list's places are counted over the rows shown */
#ifdef PRISM_HOME_BAR
static int st_group;

static int act_net(int a)
{
	return a == ACT_NETG || a == ACT_PATCH || a == ACT_DNS || (a == ACT_WMSC && chk.nonbc)
#ifdef PRISM_CONFIG_APPLY
			|| a == ACT_CFG
#endif
#ifdef PRISM_CONFIG_FETCH
			|| a == ACT_CFGSRC
#endif
			;	/* without PS2 hardware that row is "PS2 online"; with it, it stays on the gear's page */
}

static int act_pad(int a)
{
	return a == ACT_USBHS || a == ACT_BT || a == ACT_CTLFIX
#ifdef PRISM_NE_VIDEO
			|| a == ACT_VIDEO
#endif
			;
}

static int act_shown(int a)
{
	if (st_group == SET_GROUP_NET)
		return act_net(a);
	if (st_group == SET_GROUP_PAD)
		return act_pad(a);
	return !act_net(a) && !act_pad(a);
}
#else
#define act_shown(a)	1
#endif

static int v_rows(void)
{
	int a, n = 0;

	for (a = 0; a < n_act(); a++)
		n += act_shown(a) ? 1 : 0;
	return n;
}

static int v_of(int act)	/* the place of row act in the list shown */
{
	int a, n = 0;

	for (a = 0; a < act && a < n_act(); a++)
		n += act_shown(a) ? 1 : 0;
	return n;
}

static int act_of(int v)	/* the row at place v */
{
	int a, last = 0;

	for (a = 0; a < n_act(); a++)
		if (act_shown(a))
		{
			if (!v--)
				return a;
			last = a;
		}
	return last;
}

static int act_step(int a, int d)	/* the next row shown, up (-1) or down (1), around the ends */
{
	int k;

	for (k = 0; k < N_ACT; k++)
	{
		a += d;
		if (a < 0)
			a = n_act() - 1;
		else if (a >= n_act())
			a = 0;
		if (act_shown(a))
			break;
	}
	return a;
}

/* 0.98 test 1: the Network games addresses sheet (Triangle on that row) and its number editor (the 12 / 5 digits as mcard.c's) */
static int ng_mode;		/* 0 = not up, 1 = the sheet, 2 = a number being typed */
static int ng_row;		/* 0 Server, 1 Port, 2 Streaming address, 3 Save, 4 Test */
static char ng_srv[16], ng_nsip[16], ng_dg[12], ng_msg[300], ng_emsg[80];
static unsigned ng_port;
static int ng_dirty, ng_bad, ng_what, ng_nd, ng_cur;

static unsigned ng_sig(void)
{
	unsigned h = 0;
	const char *p;
	int i;

	if (!ng_mode)
		return 0;
	h = (unsigned)(ng_mode * 31 + ng_row) * 31u + (unsigned)ng_cur;
	h = (h * 31u + (unsigned)ng_what) * 31u + (unsigned)ng_dirty * 7u + (unsigned)ng_bad + ng_port * 131u;
	for (i = 0; i < 12; i++)
		h = h * 31u + (unsigned char)ng_dg[i];
	for (p = ng_srv; *p; p++)
		h = h * 31u + (unsigned char)*p;
	for (p = ng_nsip; *p; p++)
		h = h * 33u + (unsigned char)*p;
	for (p = ng_msg; *p; p++)
		h = h * 37u + (unsigned char)*p;
	for (p = ng_emsg; *p; p++)
		h = h * 41u + (unsigned char)*p;
	return h * 2654435761u | 1u;
}

static int st_help;	/* the help pages are up (help.c) */

static int st_auto;	/* v0.28: Prism starts with the console (autoexec.bat block) */

static int st_sel, st_ask, st_yes;
/* the next update (Bananafuzzbuddy 12-24, ne_keep.h): the netemu Install box. st_keep = keep the keys on this console (Triangle
 * flips it; 1 each time the box opens), st_kept = a copy is on the hard disk now (looked up once, when the box opens) */
static int st_keep = 1, st_kept;
static int st_cask;	/* 12-15: the DS4 repair's question is up */
static int st_xask;	/* 12-04: the Prism face's On question is up */
static int st_first;	/* 12-03: the first row shown when the list scrolls */
static unsigned st_ask_at;

dev_space_t dev_space[DEV_SPACE_N];
int n_dev_space;

/* v0.70: which PSP launchers are installed and which one is the default: both mean opening or looking up
 * files (launch.c), and v0.61-v0.69 asked once for EVERY ROW of EVERY FRAME. On the console the Settings
 * screen took 12.5 ms of a frame against 1.5 ms for HOME (prism_perf.log, 2026-11-25, scr 4), nearly all
 * of a 60 Hz frame. Now asked when the screen opens, after the row is used, and once a second. */
static int pl_have, pl_now;
static int pp_build, pp_on;	/* v0.80: the installed PPSSPP's build, and the start-it-outright setting */
static int ne_on, ne_ship;	/* Prism on non-BC consoles: the PS2 online switch; this Prism carries its netemu */
static int bt_on, bt_can;	/* 0.95: the Bluetooth DS4 setting; 0.95.2: this console runs gxemu or hwemu (CECHA / B / C / E) */
static int btp_on;		/* 0.97 RC2: Bluetooth pads under netemu (bt_pads_ps3.h) */
static unsigned pl_at;

static void pl_refresh(void)
{
	pl_have = psp_launchers_installed();
	pl_now = psp_launcher_for(NULL);
	pp_build = (pl_have & PSPL_PPSSPP) ? ppsspp_build() : 0;
	pp_on = ppsspp_direct_on();
	bt_on = opl_bt_on();
	bt_can = opl_emu() != OPL_NONE;
	btp_on = chk.nonbc && bt_pads_on();
	if (chk.nonbc)
	{
		ne_on = ne_online_on();
		ne_ship = ne_prism_shipped();
	}
	pl_at = frame;
}

unsigned settings_nav_sig(void)	/* v0.72: screens.h */
{
	return (unsigned)st_cask * 40503u + (unsigned)(st_ask && !st_keep) * 7919u + (unsigned)(st_sel * 64 + st_ask * 8 + st_yes * 4 + st_help * 2 + st_covers) + help_nav_sig() * 1024u + (unsigned)pl_now * 65536u
		+ (unsigned)(bt_on | btp_on) * 262144u	/* 0.95; 0.97 RC2 */
		+ (unsigned)menu_sounds_on() * 524288u + (unsigned)pp_on * 1048576u + (unsigned)ui_names_clean * 2097152u
		+ (unsigned)(chk.nonbc && chk.ne == NE_INSTALLED) * 4194304u + (unsigned)(chk.nonbc && ne_on) * 8388608u
		+ (unsigned)(chk.nonbc && chk.ne == NE_OLDER) * 16777216u
		+ (unsigned)xmb_face_on() * 33554432u + (unsigned)xmb_face_gate() * 67108864u + (unsigned)st_xask * 268435456u
		+ (unsigned)xmb_face_stopped() * 536870912u
		+ (unsigned)(xmb_face_auto_on() == 1) * 1073741824u + (unsigned)(xmb_face_combo_on() == 1) * 2147483648u
		+ ng_sig();	/* 0.98 test 1 */
}

void settings_open(void)
{
	pl_refresh();
#ifdef PRISM_HOME_BAR
	st_group = SET_GROUP_ALL;
#endif
	st_sel = 0;
	st_ask = 0;
	st_xask = 0;
	st_cask = 0;
	ng_mode = 0;
	ctlfix_refresh();	/* 12-15: one read of the registry per visit */
	st_help = 0;
	st_covers = 0;
	st_auto = autostart_on();
	xmb_face_visit();	/* 12-04: the face's gate (one hash of vsh.self per visit) and its state, read from the console */
	dev_space_scan();
}

/* Prism on non-BC consoles: the Install / Remove row can be used (this Prism carries its file; the netemu in flash is
 * the stock one or Prism's) */
static int ne_row_ok(void)
{
	/* 0.90: ne_gate.c ne_row (Remove needs no shipped file: a session's review, 12-03; without one, nothing else) */
	int r = ne_row(chk.cobra, chk.ne, ne_ship, chk.hen);

	return r == NE_ROW_INSTALL || r == NE_ROW_UPDATE || r == NE_ROW_REMOVE;
}

/* Prism on non-BC consoles: the PS2 lines say what netemu is in flash */
static const char *ne_state_text(col_t *c, char *detail, int n)
{
	if (chk.hen)	/* 0.98: HEN answers like Cobra, but PS2 disc images do not start on it */
	{
		snprintf(detail, n, "PS2 disc images need a CFW: they do not start on HEN.");
		return "Not on this console";
	}
	if (!chk.cobra)
	{
		snprintf(detail, n, "PS2 netemu needs a CFW with Cobra.");
		return "Not on this console";
	}
	if (chk.ne == NE_INSTALLED)
	{
		*c = GLOW;
		snprintf(detail, n, ne_on ? "Hard disk and USB games start under netemu. Online on (LAN, Wi-Fi)."
			: "Hard disk and USB games start under netemu. Online is off.");
		return "PS2 netemu installed";
	}
	if (chk.ne == NE_OLDER)
	{
		snprintf(detail, n, ne_ship ? "An older netemu is in flash: Update it (below). PS2 games wait."
			: "This version does not update it: Remove puts the original back.");
		return ne_ship ? "PS2 netemu needs an update" : "An older PS2 netemu is in flash";	/* 0.90 */
	}
	if (chk.ne == NE_STOCK)
	{
		snprintf(detail, n, ne_ship ? "Install: hard disk and USB games, online too. The original is kept."
			: "PS2 netemu is not in this version of Prism.");
		return "PS2 netemu not installed";
	}
	if (chk.ne == NE_UNKNOWN)
	{
		snprintf(detail, n, "This netemu is not the one Prism was built for (Evilnat 4.93).");
		return "Not supported here";
	}
	snprintf(detail, n, "The netemu file is missing from flash: reinstall the CFW.");
	return "netemu is missing";
}

/* Prism on non-BC consoles: the Yes / Not now box for Install / Remove */
static void ne_dialog(int install)
{
	text_centre(F_BOLD, 320, 136, 0, INK, !install ? "Put the original netemu back?" : chk.ne == NE_OLDER ? "Update PS2 netemu?"
		: "Install PS2 netemu?");
	if (install)
	{
		const int own = ne_ship_own();

		/* four lines where there were three: 16 apart from 162 (the title ends at 158). The box is 420 wide: a line
		 * over 400 leaves its frame, as 0.98's "(keys: USB PRISM_KEYS)," line did (485; host/keep_render.sh measures) */
		const int y0 = own ? 162 : 172, dy = own ? 16 : 18;

		if (own)	/* whose keys, and whether a copy stays on this console: the player's choice (Triangle) */
			text_centre(F_SMALL, 320, y0, 0, st_keep ? INK : AMBER, ne_keep_line(st_kept, st_keep));
		text_centre(F_SMALL, 320, y0 + (own ? dy : 0), 0, DIM, own ? "Prism patches this console's ps2_netemu.self with them,"
			: "Prism replaces ps2_netemu.self in flash with its own,");
		text_centre(F_SMALL, 320, y0 + (own ? 2 : 1) * dy, 0, DIM, "after keeping the original on the hard disk. PS2 games");
		text_centre(F_SMALL, 320, y0 + (own ? 3 : 2) * dy, 0, DIM, "then start from the hard disk and USB drives, online too.");
		text_centre(F_SMALL, 320, 228, 0, GLOW, "Remove (the same row) puts the original back.");
		text_centre(F_SMALL, 320, 245, 0, AMBER, "Do not switch the console off while it writes.");
	}
	else
	{
		text_centre(F_SMALL, 320, 172, 0, DIM, "Prism puts the original ps2_netemu.self back in flash");
		text_centre(F_SMALL, 320, 190, 0, DIM, "from its copy on the hard disk.");
		if (st_kept)
		{
			text_centre(F_SMALL, 320, 206, 0, DIM, "The keys kept on this console are deleted too.");
			text_centre(F_SMALL, 320, 240, 0, GLOW, "Triangle: delete only the kept keys (no flash write)");	/* clear of the buttons */
		}
		text_centre(F_SMALL, 320, st_kept ? 223 : 230, 0, AMBER, "PS2 games stop starting from Prism's list.");
	}
}

/* what the PS2 line says, and in which colour */
static const char *ps2_state(col_t *c, char *detail, int n)
{
	detail[0] = 0;
	*c = AMBER;
	if (chk.nonbc)
		return ne_state_text(c, detail, n);
	if (!chk.ps2_ok)
	{
		snprintf(detail, n, "%s.", chk.why);
		return "Not on this console";
	}
	if (su.state == SU_CONFLICT)
	{
		snprintf(detail, n, "onxmb.bat already loads another PS2 stage2: %s", su.line);
		return "Another tool is in the way";
	}
	if (su.state == SU_NONE)
	{
		snprintf(detail, n, "A few lines in webMAN's onxmb.bat and two small files on the hard disk. Nothing goes to flash.");
		return "Needs a one-time setup";
	}
	if (chk.untested && (su.state == SU_NONE || su.state == SU_APP || su.state == SU_BENCH) && !su.pending && su.stage2 >= 0 && su.carrier >= 0 && su.state != SU_NONE)
	{
		/* v0.49: set up, on a firmware / Cobra it was never run on */
		snprintf(detail, n, "%s", chk.note);
		return "Ready, but not tested here";
	}
	if (su.stage2 < 0 || su.carrier < 0)
	{
		snprintf(detail, n, "A setup file is missing from the hard disk: set up again.");
		return "Setup is not whole";
	}
	if (su.pending)
	{
		snprintf(detail, n, "webMAN runs the new lines when the XMB comes up: quit Prism and open it again.");
		return "Finishes when the XMB comes up";
	}
	*c = GLOW;
	if (su.state == SU_BENCH)
		snprintf(detail, n, "Loaded by onxmb.bat lines Prism did not write (the bench script).");
	else
		snprintf(detail, n, "Pick a PS2 game and press X.");
	return "Ready";
}

/* a long line, cut into at most maxl that fit w, pitch px apart (the last one is cut with ... if it still does not fit);
 * the number of lines drawn */
static int wrap_lines(int f, int x, int y, int w, int pitch, int maxl, col_t c, const char *s)
{
	char a[300];
	int l = 0;

	while (*s == ' ')
		s++;
	while (*s && l < maxl)
	{
		int n = (int)strlen(s), cut = 0, k;

		if (l == maxl - 1 || text_w(f, s, 0) <= w)
		{
			fit(a, sizeof a, f, s, w);
			text(f, x, y + l * pitch, c, a);
			return l + 1;
		}
		for (k = n - 1; k > 0 && k < (int)sizeof a; k--)
		{
			if (s[k] != ' ')
				continue;
			snprintf(a, sizeof a, "%.*s", k, s);
			if (text_w(f, a, 0) <= w)
			{
				cut = k;
				break;
			}
		}
		if (!cut)
		{
			fit(a, sizeof a, f, s, w);	/* one long word: cut it */
			text(f, x, y + l * pitch, c, a);
			return l + 1;
		}
		snprintf(a, sizeof a, "%.*s", cut, s);
		text(f, x, y + l * pitch, c, a);
		s += cut + 1;
		while (*s == ' ')
			s++;
		l++;
	}
	return l;
}

/* 0.98 test 1: the info column (left) is 250 px wide; a row is its name and its value */
#define LCOL_W	250
#define RX0	300	/* the list's left edge (right column) */

static void row(int y, const char *k, const char *v, col_t c)
{
	char t[120];

	text(F_SMALL, LEFT, y, DIM, k);
	fit(t, sizeof t, F_SMALL, v, LCOL_W - 100);
	text(F_SMALL, LEFT + 100, y, c, t);
}

static void size_txt(char *o, int n, unsigned long long b)
{
	if (b >= (1ull << 30))
		snprintf(o, n, "%.1f GB free", b / 1073741824.0);
	else
		snprintf(o, n, "%llu MB free", b >> 20);
}

/* ---- 0.98 test 1: the Network games addresses (Bananafuzzbuddy 12-21: type them on screen, not in netgames.txt) ---- */
static void ng_edit_open(int what)
{
	const char *cur = what == 0 ? ng_srv : ng_nsip;

	ng_what = what;
	ng_cur = 0;
	ng_emsg[0] = 0;
	memset(ng_dg, '0', sizeof ng_dg);
	if (what == 1)
	{
		ng_nd = 5;
		nge_port_digits(ng_port, ng_dg);
	}
	else
	{
		uint32_t o = nge_own_ip();

		ng_nd = 12;
		if (cur[0])
			nge_ip_digits(cur, ng_dg);
		else if (o)
		{
			char t[24];

			/* not set yet: starts on this console's own network, the last number 0 */
			snprintf(t, sizeof t, "%u.%u.%u.0", (o >> 24) & 255, (o >> 16) & 255, (o >> 8) & 255);
			nge_ip_digits(t, ng_dg);
			ng_cur = 9;
		}
	}
	ng_mode = 2;
}

static void ng_open(void)
{
	ng_cfg c;
	int r = ng_load(&c);

	ng_srv[0] = ng_nsip[0] = 0;
	ng_port = NGE_PORT;
	ng_msg[0] = 0;
	ng_bad = ng_dirty = 0;
	if (r == 1)
	{
		if (!nge_split(c.server, ng_srv, sizeof ng_srv, &ng_port))
		{
			ng_srv[0] = 0;
			ng_port = NGE_PORT;
			ng_bad = 1;
			snprintf(ng_msg, sizeof ng_msg, "The server in netgames.txt cannot be used. Saving replaces it; the old file is kept.");
		}
		if (!nge_norm_ip(c.nsip, ng_nsip))
			ng_nsip[0] = 0;
	}
	else if (r < 0)
	{
		ng_bad = 1;
		snprintf(ng_msg, sizeof ng_msg, "netgames.txt has a line Prism cannot use. Saving replaces it; the old file is kept.");
	}
	ng_row = 0;
	ng_mode = 1;
}

static void ng_save(void)
{
	char t[120], m[200];
	int e;

	if (!ng_srv[0] || !ng_nsip[0])
	{
		ng_bad = 1;
		snprintf(ng_msg, sizeof ng_msg, !ng_srv[0] ? "Set the server first." : "Set the streaming address first.");
		return;
	}
	e = nge_build(ng_srv, ng_port, ng_nsip, nge_own_ip(), t, sizeof t);
	if (e)
	{
		ng_bad = 1;
		snprintf(ng_msg, sizeof ng_msg, "Not saved: %s.", nge_err(e));
		return;
	}
	if (nge_write(NG_FILE, t, m, sizeof m) != 0)
	{
		ng_bad = 1;
		snprintf(ng_msg, sizeof ng_msg, "%s", m);
		return;
	}
	ng_bad = ng_dirty = 0;
	ng_age = 1000;
	snprintf(ng_msg, sizeof ng_msg, "%s Use Test to check the server.", m);
}

static void ng_pad(unsigned pressed)
{
	if (ng_mode == 2)
	{
		char *d = &ng_dg[ng_cur];

		if (pressed & PAD_UP)
			*d = *d == '9' ? '0' : (char)(*d + 1);
		if (pressed & PAD_DOWN)
			*d = *d == '0' ? '9' : (char)(*d - 1);
		if (pressed & PAD_LEFT)
			ng_cur = ng_cur ? ng_cur - 1 : ng_nd - 1;
		if (pressed & PAD_RIGHT)
			ng_cur = ng_cur < ng_nd - 1 ? ng_cur + 1 : 0;
		if (pressed & (PAD_CIRCLE | PAD_TRIANGLE))
			ng_mode = 1;
		else if (pressed & (PAD_CROSS | PAD_START))
		{
			char ip[16];
			unsigned p;

			if (ng_what == 1)
			{
				if (!nge_digits_port(ng_dg, &p))
				{
					snprintf(ng_emsg, sizeof ng_emsg, "The port is a number from 1 to 65535.");
					return;
				}
				ng_port = p;
			}
			else
			{
				if (!nge_digits_ip(ng_dg, ip))
				{
					snprintf(ng_emsg, sizeof ng_emsg, "Each of the four numbers is 255 at most.");
					return;
				}
				snprintf(ng_what == 0 ? ng_srv : ng_nsip, 16, "%s", ip);
			}
			ng_emsg[0] = 0;
			ng_msg[0] = 0;
			ng_bad = 0;
			ng_dirty = 1;
			ng_mode = 1;
		}
		return;
	}
	if (pressed & PAD_UP)
		ng_row = ng_row ? ng_row - 1 : 4;
	if (pressed & PAD_DOWN)
		ng_row = ng_row < 4 ? ng_row + 1 : 0;
	if (pressed & PAD_CIRCLE)
	{
		ng_mode = 0;
		return;
	}
	if (pressed & PAD_TRIANGLE)
		ng_save();
	else if (pressed & PAD_CROSS)
	{
		if (ng_row == 0 || ng_row == 2)
			ng_edit_open(ng_row);
		else if (ng_row == 1)
			ng_edit_open(1);
		else if (ng_row == 3)
			ng_save();
		else if (ng_dirty)
		{
			ng_bad = 1;
			snprintf(ng_msg, sizeof ng_msg, "Save first (Triangle), then test.");
		}
		else
		{
			char m[300];

			ng_bad = ng_test(m, sizeof m) < 0;
			snprintf(ng_msg, sizeof ng_msg, "%s", m);
		}
	}
}

static void ng_draw(void)
{
	static const char *const lab[5] = { "Server", "Port", "Streaming address", "Save", "Test the server" };
	char v[24];
	int i, x;

	rect(LX0, 0.0f, LX1, 448.0f, RGBA(0x02, 0x04, 0x0C, 0x58));
	rect(110.0f, 106.0f, 530.0f, 322.0f, RGBA(0x0D, 0x14, 0x33, 0xE8));
	frame_rect(110.0f, 106.0f, 530.0f, 322.0f, 1.0f, LINE);
	spectrum_bar(110.0f, 530.0f, 106.0f, 2.0f, 6, 0x80);
	text_centre(F_BOLD, 320, 120, 0, INK, "Network games addresses");
	for (i = 0; i < 5; i++)
	{
		const int y = 150 + i * 24, on = i == ng_row;
		const char *val = i == 0 ? (ng_srv[0] ? ng_srv : "not set") : i == 2 ? (ng_nsip[0] ? ng_nsip : "not set") : NULL;

		if (i == 1)
		{
			snprintf(v, sizeof v, "%u", ng_port);
			val = v;
		}
		if (on)
		{
			rect(124.0f, (float)y - 3.0f, 516.0f, (float)y + 19.0f, RGBA(0x7F, 0xE3, 0xFF, 0x1C));
			frame_rect(124.0f, (float)y - 3.0f, 516.0f, (float)y + 19.0f, 1.0f, GLOW);
		}
		text(F_SMALL, 138, y + 1, on ? INK : DIM, i == 3 && ng_dirty ? "Save (changes not saved yet)" : lab[i]);
		if (val)
			text(F_SMALL, 502 - text_w(F_SMALL, val, 0), y + 1, on ? INK : DIM, val);
	}
	if (ng_msg[0])
		wrap_lines(F_SMALL, 130, 274, 380, 14, 3, ng_bad ? AMBER : GLOW, ng_msg);
	else
		wrap_lines(F_SMALL, 130, 274, 380, 14, 2, FAINT, "The streaming address is a free one on your network, never the PS3's own.");
	if (ng_mode == 2)
	{
		const int grp = ng_nd == 12;
		const float w = ng_nd * 16.0f + (grp ? 24.0f : 0.0f), x0 = 320.0f - w / 2.0f + 7.0f;
		int k;

		rect(170.0f, 150.0f, 470.0f, 306.0f, RGBA(0x0D, 0x14, 0x33, 0xE0));
		frame_rect(170.0f, 150.0f, 470.0f, 306.0f, 1.0f, LINE);
		text_centre(F_BOLD, 320, 160, 0, INK, ng_what == 0 ? "Server address" : ng_what == 1 ? "Port" : "Streaming address");
		for (k = 0; k < ng_nd; k++)
		{
			float cx = x0 + k * 16.0f + (grp ? (k / 3) * 8.0f : 0.0f);
			char d[2] = { ng_dg[k], 0 };

			if (k == ng_cur)
			{
				rect(cx - 7.0f, 196.0f, cx + 9.0f, 222.0f, RGBA(0x7F, 0xE3, 0xFF, 0x1C));
				frame_rect(cx - 7.0f, 196.0f, cx + 9.0f, 222.0f, 1.0f, GLOW);
			}
			text_centre(F_BODY, (int)cx + 1, 200, 0, k == ng_cur ? INK : DIM, d);
			if (grp && k % 3 == 2 && k < 11)
				text_centre(F_BODY, (int)(cx + 13.0f), 200, 0, DIM, ".");
		}
		text_centre(F_SMALL, 320, 240, 0, FAINT, "Up / down: the digit  " DOT "  Left / right: move");
		text_centre(F_SMALL, 320, 258, 0, FAINT, ng_what == 1 ? "38008 is ps3netsrv's own port." : "Four numbers, 255 at most each.");
		if (ng_emsg[0])
		{
			char t[100];

			fit(t, sizeof t, F_SMALL, ng_emsg, 280);
			text_centre(F_SMALL, 320, 280, 0, AMBER, t);
		}
	}
	legend_line();
	if (ng_mode == 2)
	{
		x = legend_icon(LEFT, 0, "Done");
		legend_icon(x, 3, "Back, nothing changes");
	}
	else
	{
		x = legend_icon(LEFT, 0, "Choose");
		x = legend_icon(x, 2, "Save");
		legend_icon(x, 3, "Back");
	}
}

#ifdef PRISM_HOME_BAR
#ifdef SET_RENDER
int settings_test(int what, int v)	/* the PC test's eye (host/ui_shots.inc); never in the console build */
{
	static const int acts[] = { ACT_NETG, ACT_PATCH, ACT_WMSC, ACT_USBHS, ACT_BT, ACT_CTLFIX,
#ifdef PRISM_NE_VIDEO
		ACT_VIDEO,
#else
		-1,
#endif
		ACT_HELP, ACT_DNS,
#ifdef PRISM_CONFIG_APPLY
		ACT_CFG,
#else
		-1,
#endif
#ifdef PRISM_CONFIG_FETCH
		ACT_CFGSRC,
#else
		-1,
#endif
		ACT_SETUP, ACT_COVERS, ACT_PROBE,
	};

	return what == 0 ? st_group : what == 1 ? v_rows() : what == 2 ? act_of(v) : what == 3 ? st_sel : what == 4 ? n_act()
		: what == 5 && v >= 0 && v < (int)(sizeof acts / sizeof acts[0]) ? acts[v] : -1;
}
#endif

void settings_open_group(int g)
{
	settings_open();
	st_group = g == SET_GROUP_NET || g == SET_GROUP_PAD ? g : SET_GROUP_ALL;
	st_sel = act_of(0);
}

const char *settings_net_words(void)
{
	static char b[80];
	static int age = 1000;
	ng_cfg c;
	int r;

	if (b[0] && age++ < 120)
		return b;
	age = 0;
	r = ng_load(&c);
	if (r == 1)
		snprintf(b, sizeof b, "Game server %s", c.server);
	else
		snprintf(b, sizeof b, r < 0 ? "netgames.txt cannot be used" : "No game server set");
	return b;
}

/* the left column of the two short pages: what the rows on the right are for */
static void group_left(void)
{
	int n;

	if (st_group == SET_GROUP_NET)
	{
		ng_cfg c;
		int r = ng_load(&c);

		text_ex(F_SMALL, LEFT, 72, 1.0f, 1, FAINT, "NETWORK GAMES");
		row(88, "Server", r == 1 ? c.server : r < 0 ? "file not usable" : "not set", r == 1 ? INK : AMBER);
		row(103, "Streaming", r == 1 && c.nsip[0] ? c.nsip : "-", INK);
		n = wrap_lines(F_SMALL, LEFT, 124, LCOL_W, 15, 4, DIM,
			"PS2 games kept on a PC that runs ps3netsrv show in the PS2 list and play over the network. X tests the server, Triangle sets the addresses.");
		text_ex(F_SMALL, LEFT, 124 + n * 15 + 12, 1.0f, 1, FAINT, "ONLINE SERVERS");
		wrap_lines(F_SMALL, LEFT, 124 + n * 15 + 28, LCOL_W, 15, 8, DIM,
			"A PS2 game's Server row (Square on the game) starts on Auto: when Prism knows a community server for the game, it adds that server's network setting to the game's memory card. The search asks each server whether it answers.");
	}
	else
	{
		text_ex(F_SMALL, LEFT, 72, 1.0f, 1, FAINT, "CONTROLLERS AND PICTURE");
		n = wrap_lines(F_SMALL, LEFT, 88, LCOL_W, 15, 5, DIM,
			"For every PS2 game Prism starts on this console.");
		wrap_lines(F_SMALL, LEFT, 88 + n * 15 + 10, LCOL_W, 15, 6, DIM,
			"The picture size here is the default: a game's own page (Square on the game) can set another one for that game.");
	}
}
#endif

void settings_draw(void)
{
	char ln[220], det[220];
	col_t c;
	const char *ps2;
	int i, y, x;

	if (st_help)
	{
		help_draw();
		return;
	}
	if (st_covers)
	{
		covers_draw();
		return;
	}
#ifdef PRISM_HOME_BAR
	top_bar(st_group == SET_GROUP_NET ? "NETWORK" : st_group == SET_GROUP_PAD ? "CONTROLLERS" : "SETTINGS");
#else
	top_bar("SETTINGS");
#endif
	top_right("PRISM ", DIM, APP_VERSION, FAINT);
#ifdef PRISM_HOME_BAR
	if (st_group != SET_GROUP_ALL)
	{
		group_left();
		goto the_list;
	}
#endif

	/* 0.98 test 1 (Bananafuzzbuddy 12-21: "there is enough room on the left to fit the storage info and the About info and move the
	 * actual settings to the entire right side, that way i dont have to scroll as much"): the left column (to x 288) holds
	 * what is only read, the right one (RX0 to RIGHT, the whole height) holds ONLY the rows that change something */
	char lc[120];
	int sy, ny, nd;

	text_ex(F_SMALL, LEFT, 72, 1.0f, 1, FAINT, "THIS CONSOLE");	/* 0.97 test 7 */
	row(88, "Model", model_text(chk.model), INK);
	snprintf(ln, sizeof ln, "%s " DOT " %s", chk.fw, chk.cobra ? (chk.cobra_bcd == 0x0850 ? "Cobra 8.5" : "Cobra (other)") : "no Cobra");
	row(103, "Firmware", ln, INK);
	/* v0.22: the two webMAN settings Prism's PS3 start depends on (check.c) */
	row(118, "webMAN MOD", !chk.wm ? "not answering" : chk.wm_autoplay == 1 ? "Auto-Play on: turn it off"
		: chk.wm_req == 0 ? "no auto-start: Lite edition?" : "answering",
		chk.wm && chk.wm_autoplay != 1 && chk.wm_req != 0 ? INK : AMBER);
	row(133, "PS2 emulator", chk.emu > 0 ? "matches Prism" : chk.emu == 0 ? "a different one" : "missing", chk.emu > 0 ? INK : AMBER);

	text_ex(F_SMALL, LEFT, 154, 1.0f, 1, FAINT, chk.nonbc ? "PS2 GAMES (NETEMU)" : "PS2 GAMES FROM THE SD CARD");
	ps2 = ps2_state(&c, det, sizeof det);
	fit(lc, sizeof lc, F_BODY, ps2, LCOL_W);
	text(F_BODY, LEFT, 170, c, lc);
	nd = wrap_lines(F_SMALL, LEFT, 192, LCOL_W, 15, 3, DIM, det);

	/* the storage devices, under the PS2 lines; the last slot says how many more when they do not all fit above ABOUT */
	sy = 192 + nd * 15 + 5;
	text_ex(F_SMALL, LEFT, sy, 1.0f, 1, FAINT, "STORAGE");
	{
		const int slots = (292 - (sy + 16)) / 15 + 1;	/* rows that end above the ABOUT heading */
		int k;

		for (k = 0, ny = sy + 16; k < n_dev_space && k < slots; k++, ny += 15)
		{
			char t[40], nm[60];

			size_txt(t, sizeof t, dev_space[k].free);
			if (k == slots - 1 && n_dev_space > slots)
			{
				snprintf(nm, sizeof nm, "+ %d more", n_dev_space - k);
				text(F_SMALL, LEFT, ny, FAINT, nm);
				break;
			}
			fit(nm, sizeof nm, F_SMALL, dev_space[k].name, LCOL_W - text_w(F_SMALL, t, 0) - 10);
			text(F_SMALL, LEFT, ny, DIM, nm);
			text(F_SMALL, LEFT + LCOL_W - text_w(F_SMALL, t, 0), ny, INK, t);
		}
	}
	text_ex(F_SMALL, LEFT, 308, 1.0f, 1, FAINT, "ABOUT PRISM");
	text(F_SMALL, LEFT, 324, DIM, "For PlayStation games on a PS3.");
	text(F_SMALL, LEFT, 339, DIM, "Logs: /dev_hdd0/tmp/prism_*.log");
	text(F_SMALL, LEFT, 354, DIM, "No Sony artwork, logos or sounds.");
#ifdef PRISM_HOME_BAR
the_list:
#endif
	rect(292.0f, 76.0f, 293.0f, 372.0f, RGBA(0x7F, 0xE3, 0xFF, 0x30));	/* the line between the two columns */

	if (frame - pl_at > 60)
		pl_refresh();
	if (st_sel >= n_act())
		st_sel = n_act() - 1;
	if (!act_shown(st_sel))
		st_sel = act_of(0);
	/* 12-03 (Bananafuzzbuddy, on the slim: "the highlight bar over the options in settings is cutting into the wording"): a slot is
	 * never shorter than the text + 4; when the rows do not all fit, the list scrolls, the chosen row always in view, and a
	 * mark at the right says rows are hidden above / below. 0.98: the whole right side is the list (set_layout.c) */
	const int rows = v_rows(), top = 72, room = 374 - top;
	set_lay lay;
	int vi;

	set_layout(rows, room, font_h(F_SMALL), font_h(F_BODY), v_of(st_sel), st_first, &lay);
#ifdef PRISM_HOME_BAR
	if (st_group != SET_GROUP_ALL)
		lay.small = 1;	/* a short page: the rows' whole text in the small font, not a cut one in the big font */
#endif
	const int f = lay.small ? F_SMALL : F_BODY, th = font_h(f), pitch = lay.pitch, vis = lay.vis;

	st_first = lay.first;
	if (st_first > 0)
		tri(RIGHT - 9.0f, (float)top + 7.0f, RIGHT - 3.0f, (float)top + 7.0f, RIGHT - 6.0f, (float)top + 2.0f, DIM, DIM, DIM);
	if (st_first + vis < rows)
		tri(RIGHT - 9.0f, (float)(top + vis * pitch) - 7.0f, RIGHT - 3.0f, (float)(top + vis * pitch) - 7.0f, RIGHT - 6.0f, (float)(top + vis * pitch) - 2.0f, DIM, DIM, DIM);
	for (vi = st_first; vi < st_first + vis; vi++)
	{
		const int pl = pl_now;

		i = act_of(vi);		/* 0.99: the row at this place (the same number when every row shows) */
		{
		const char *s = i == ACT_HELP ? "Help" : i == ACT_PROBE ? "Write logs, copy to USB" : i == ACT_RECHECK ? "Check the console again"
			: i == ACT_WMFIX ? "Turn webMAN's Auto-Play off"
			: i == ACT_WMSC ? (chk.nonbc ? (ne_on ? "PS2 online: on" : "PS2 online: off") : "Put PS2 games in webMAN's list")
			: i == ACT_COVERS ? "Game covers"
			: i == ACT_SOUND ? (menu_sounds_on() ? "Menu sounds: on" : "Menu sounds: off")
			: i == ACT_BG ? (ui_bg_lively() ? "Background: lively" : "Background: calm")	/* 0.97 test 7 */
			: i == ACT_NETG ? netg_row()	/* 0.97 test 9 */
#ifdef PRISM_HOME_BAR
#ifdef PRISM_PATCH_APPLY
			: i == ACT_PATCH ? "Game patches and cheats"
#else
			: i == ACT_PATCH ? "Game patches: not in this build"
#endif
			: i == ACT_DNS ? "PS2 online servers: search"
#ifdef PRISM_CONFIG_APPLY
			: i == ACT_CFG ? (cfg_apply_on() ? "PS2 game configs: on" : "PS2 game configs: off")
#endif
#ifdef PRISM_CONFIG_FETCH
			: i == ACT_CFGSRC ? cfgsrc_row()
#endif
#endif
			: i == ACT_USBHS ? (usbhs_on() ? "PS2 USB 2.0 speed (experimental): on" : "PS2 USB 2.0 speed (experimental): off")
#ifdef PRISM_NE_VIDEO
			: i == ACT_VIDEO ? vid_row()
#endif
			: i == ACT_BT ? (!bt_can ? (chk.nonbc ? (btp_on ? "Bluetooth pad support: on" : "Bluetooth pad support: off") : "Bluetooth pad support: CECHA / B / C / E only")
				: bt_on ? "Bluetooth pad support: on" : "Bluetooth pad support: off")
			: i == ACT_CTLFIX ? (ctlfix_now() == CF_OFF ? "Repair a DS4 at the XMB: CECHA / B / C / E only" : ctlfix_now() == CF_NONE ? "Repair a DS4 at the XMB: not needed"
				: ctlfix_now() == CF_LEAVE || ctlfix_now() == CF_RESTART ? "Repair a DS4 at the XMB: restart the PS3" : "Repair a DS4 at the XMB")
			: i == ACT_NAMES ? (ui_names_clean ? "Game names: clean (no IDs, no [SDCARD])" : "Game names: as on the card")
			: i == ACT_XMB ? (xmb_face_on() ? "Prism face: on" : xmb_face_stopped() ? "Prism face: stopped"
				: xmb_face_gate() == XG_WEBMAN ? "Prism face: unavailable" : "Prism face: off")
			: i == ACT_XMB_AUTO ? (xmb_face_auto_on() == 1 ? "  Open by itself after sign-in: on" : "  Open by itself after sign-in: off")
			: i == ACT_XMB_COMBO ? (xmb_face_combo_on() == 1 ? "  Open with L1 + R1: on" : "  Open with L1 + R1: off")
			: i == ACT_PPSD ? (!(pl_have & PSPL_PPSSPP) ? "PPSSPP: not installed" : !pp_on ? "PPSSPP: opens its game list first"
				: pp_build >= PPS_DIRECT_BUILD ? "PPSSPP: starts the game outright" : "PPSSPP: start outright (needs build 314)")
			: i == ACT_PSPL ? (pl == PSPL_REMASTER ? "PSP games start with: Remaster launcher" : pl == PSPL_PPSSPP ? "PSP games start with: PPSSPP"
				: pl ? "PSP games start with: Minis launcher" : "PSP games: no PSP launcher installed")
			: chk.nonbc ? ne_row_label(ne_row(chk.cobra, chk.ne, ne_ship, chk.hen), chk.hen)	/* 0.98: ne_gate.c; HEN: no Install */
			: (su.state == SU_APP ? "Remove the PS2 setup" : "Set up PS2 play");
		int on = i == st_sel, usable = (i != ACT_SETUP || (chk.nonbc ? ne_row_ok() : (su.state == SU_APP || (chk.ps2_ok && su.state != SU_CONFLICT && su.shipped))))
			&& (i != ACT_WMSC || (chk.nonbc ? chk.ne == NE_INSTALLED : (su.state == SU_APP || su.state == SU_BENCH)))
			&& (i != ACT_PSPL || (pl_have & (pl_have - 1)) != 0)	/* v0.69: two or more to choose from */
			&& (i != ACT_PPSD || (pl_have & PSPL_PPSSPP))		/* v0.80 */
			&& (i != ACT_BT || bt_can || (chk.nonbc && (chk.ne == NE_INSTALLED || btp_on)))	/* 0.95; 0.97 RC2: netemu's module reads the pad file; RC3: Off always reachable */
			&& (i != ACT_NETG || chk.nonbc)				/* 0.97 test 9: streamed under netemu only */
#ifdef PRISM_HOME_BAR
			&& (i != ACT_PATCH || (chk.nonbc && !chk.hen))		/* 0.99: patches are for PS2 games under netemu */
#endif
#ifdef PRISM_CONFIG_APPLY
			&& (i != ACT_CFG || (chk.nonbc && !chk.hen))		/* 0.99: read by the emulator of consoles without PS2 hardware */
#endif
#ifdef PRISM_CONFIG_FETCH
			&& (i != ACT_CFGSRC || (chk.nonbc && !chk.hen))
#endif
			&& (i != ACT_USBHS || (chk.nonbc && chk.ne == NE_INSTALLED))	/* 0.97 test 13: netemu's module reads it */
#ifdef PRISM_NE_VIDEO
			&& (i != ACT_VIDEO || vid_state() == VID_ST_OK)		/* 0.99: only the netemu this package makes reads it */
#endif
			&& (i != ACT_CTLFIX || (ctlfix_now() != CF_OFF && ctlfix_now() != CF_NONE))	/* 12-15 */
			&& ((i != ACT_XMB_AUTO && i != ACT_XMB_COMBO) || xmb_face_on())
			&& (i != ACT_XMB || xmb_face_on() || xmb_face_gate() != XG_WEBMAN);	/* 12-04: Off is always usable; On needs webMAN */
		/* v0.62 (Bananafuzzbuddy 11-24: the bar no longer lined up): every row is a slot of the same height, sized from
		 * the font's own height and the room between the PS2 lines and the note line; the bar IS the slot and
		 * the text sits in its middle, so the two cannot drift apart however many rows there are. Seven rows
		 * or more use the small font, and a row too wide for the column is cut to fit */
		/* the list starts under the PS2 lines: one line of detail (228) or two (245); slots above (12-03) */
		int ty;
		char cut[120];

		y = top + (vi - st_first) * pitch;
		ty = y + (pitch - th) / 2;	/* the text's top, in the middle of its slot */
		if (on)
		{
			/* the bar wraps the text: 3 above, 2 below, never past the slot */
			float b0 = (float)(ty - 3 > y ? ty - 3 : y), b1 = (float)(ty + th + 2 < y + pitch ? ty + th + 2 : y + pitch);

			rect(RX0, b0, RIGHT, b1, RGBA(0x7F, 0xE3, 0xFF, 0x1C));
			frame_rect(RX0, b0, RIGHT, b1, 1.0f, GLOW);
		}
		fit(cut, sizeof cut, f, s, RIGHT - RX0 - 32);
		text(f, RX0 + 12, ty, usable ? (on ? INK : DIM) : FAINT, cut);
		}
	}


	if (note_up())
		text_centre(F_SMALL, 320, 376, 0, AMBER, note_text());
	else if (st_sel == ACT_XMB && !st_ask && !st_xask && !xmb_face_on() && (xmb_face_stopped() || xmb_face_gate() != XG_OK))
		text_centre(F_SMALL, 320, 376, 0, AMBER, xmb_face_stopped() && xmb_face_gate() != XG_WEBMAN
			? "A start did not finish, so the face is not loaded: turn it on again here." : xmb_face_why());	/* 12-04 */
	if (!ng_mode)
	{
		legend_line();
		x = legend_icon(LEFT, 0, "Choose");
		if (st_sel == ACT_NETG && chk.nonbc)
			x = legend_icon(x, 2, "Addresses");	/* 0.98 test 1 */
		legend_icon(x, 3, "Menu");
	}

	if (st_ask)
	{
		int setup = chk.nonbc ? ne_row(chk.cobra, chk.ne, ne_ship, chk.hen) != NE_ROW_REMOVE : su.state != SU_APP;	/* 0.90: ne_row */

		rect(LX0, 0.0f, LX1, 448.0f, RGBA(0x02, 0x04, 0x0C, 0x58));
		rect(110.0f, 120.0f, 530.0f, 310.0f, RGBA(0x0D, 0x14, 0x33, 0x80));
		frame_rect(110.0f, 120.0f, 530.0f, 310.0f, 1.0f, LINE);
		spectrum_bar(110.0f, 530.0f, 120.0f, 2.0f, 6, 0x80);
		if (chk.nonbc)
			ne_dialog(setup);	/* Prism on non-BC consoles */
		else
		{
		text_centre(F_BOLD, 320, 136, 0, INK, setup ? "Set up PS2 play from the SD card?" : "Remove the PS2 setup?");
		if (setup)
		{
			text_centre(F_SMALL, 320, 172, 0, DIM, "Prism adds a few lines at the END of /dev_hdd0/onxmb.bat");
			text_centre(F_SMALL, 320, 190, 0, DIM, "(webMAN runs that file when the XMB comes up), and copies");
			text_centre(F_SMALL, 320, 208, 0, DIM, "its PS2 helper and launcher image to the hard disk (1 MB).");
			text_centre(F_SMALL, 320, 228, 0, GLOW, "Your own lines stay as they are. Nothing goes to flash.");
			if (chk.untested)
				text_centre(F_SMALL, 320, 245, 0, AMBER, "Not tested on this firmware: a PS2 game may not start.");
		}
		else
		{
			text_centre(F_SMALL, 320, 172, 0, DIM, "Prism takes its lines out of /dev_hdd0/onxmb.bat and");
			text_centre(F_SMALL, 320, 190, 0, DIM, "deletes its launcher image. After the next restart PS2");
			text_centre(F_SMALL, 320, 208, 0, DIM, "games run on the normal stage2 again.");
			text_centre(F_SMALL, 320, 230, 0, AMBER, "PS2 games from the SD card stop working.");
		}
		}
		for (i = 0; i < 2; i++)
		{
			float bx = i ? 330.0f : 200.0f;

			if (st_yes == i)
			{
				rect(bx, 262.0f, bx + 110.0f, 292.0f, RGBA(0x7F, 0xE3, 0xFF, 0x1C));
				frame_rect(bx, 262.0f, bx + 110.0f, 292.0f, 1.0f, GLOW);
			}
			text_centre(F_BODY, (int)bx + 55, 268, 0, st_yes == i ? INK : DIM, i ? (setup ? (chk.nonbc ? (chk.ne == NE_OLDER ? "Update" : "Install") : "Set up") : "Remove") : "Not now");
		}
	}
	if (st_xask)
	{
		/* 12-04: Prism's face at start-up, before every On. On a VSH the face was not tested on, Bananafuzzbuddy's warning (xmb_face.h) */
		int warn = xmb_face_gate() == XG_VSH;

		rect(LX0, 0.0f, LX1, 448.0f, RGBA(0x02, 0x04, 0x0C, 0x58));
		rect(110.0f, 120.0f, 530.0f, 310.0f, RGBA(0x0D, 0x14, 0x33, 0x80));
		frame_rect(110.0f, 120.0f, 530.0f, 310.0f, 1.0f, LINE);
		spectrum_bar(110.0f, 530.0f, 120.0f, 2.0f, 6, 0x80);
		text_centre(F_BOLD, 320, 136, 0, INK, "Turn on Prism's face at start-up?");
		if (warn)
		{
			/* XMB_WARN_LINE, in four lines */
			text_centre(F_SMALL, 320, 160, 0, AMBER, "Only tested on 4.93 PEX Cobra 8.5 (Evilnat). On other system");
			text_centre(F_SMALL, 320, 177, 0, AMBER, "software it may freeze the XMB at start-up. If that happens,");
			text_centre(F_SMALL, 320, 194, 0, AMBER, "restart; if it happens again, hold L1 while signing in, then");
			text_centre(F_SMALL, 320, 211, 0, AMBER, "turn it off here.");
		}
		else
		{
			text_centre(F_SMALL, 320, 168, 0, DIM, "Prism's screen comes up over the XMB at each console start.");
			text_centre(F_SMALL, 320, 185, 0, DIM, "Prism adds a few lines at the END of /dev_hdd0/autoexec.bat");
			text_centre(F_SMALL, 320, 202, 0, DIM, "and a module in /dev_hdd0/plugins. Your own lines stay.");
		}
		text_centre(F_SMALL, 320, warn ? 230 : 226, 0, GLOW, XMB_L1_LINE);
		text_centre(F_SMALL, 320, warn ? 246 : 243, 0, DIM, "Off (the same row) takes it all out again.");
		for (i = 0; i < 2; i++)
		{
			float bx = i ? 330.0f : 200.0f;

			if (st_yes == i)
			{
				rect(bx, 262.0f, bx + 110.0f, 292.0f, RGBA(0x7F, 0xE3, 0xFF, 0x1C));
				frame_rect(bx, 262.0f, bx + 110.0f, 292.0f, 1.0f, GLOW);
			}
			text_centre(F_BODY, (int)bx + 55, 268, 0, st_yes == i ? INK : DIM, i ? "Turn on" : "Not now");
		}
	}
	if (st_cask)
	{
		/* 12-15: the DS4 repair's question (ctlfix.h) */
		rect(LX0, 0.0f, LX1, 448.0f, RGBA(0x02, 0x04, 0x0C, 0x58));
		rect(110.0f, 120.0f, 530.0f, 310.0f, RGBA(0x0D, 0x14, 0x33, 0x80));
		frame_rect(110.0f, 120.0f, 530.0f, 310.0f, 1.0f, LINE);
		spectrum_bar(110.0f, 530.0f, 120.0f, 2.0f, 6, 0x80);
		text_centre(F_BOLD, 320, 136, 0, INK, "Repair the Bluetooth DS4 at the XMB?");
		text_centre(F_SMALL, 320, 162, 0, DIM, "The PS3 also keeps your DS4 as a DS3. After a restart it");
		text_centre(F_SMALL, 320, 179, 0, DIM, "then connects at the XMB but does nothing. Prism removes only");
		text_centre(F_SMALL, 320, 196, 0, DIM, "those wrong entries. Your pairings and your DS3s stay.");
		text_centre(F_SMALL, 320, 220, 0, GLOW, "Then: leave Prism, wait 15 seconds, restart the PS3.");
		text_centre(F_SMALL, 320, 239, 0, AMBER, "This changes the PS3's own settings. PS2 games wait till then.");
		for (i = 0; i < 2; i++)
		{
			float bx = i ? 330.0f : 200.0f;

			if (st_yes == i)
			{
				rect(bx, 262.0f, bx + 110.0f, 292.0f, RGBA(0x7F, 0xE3, 0xFF, 0x1C));
				frame_rect(bx, 262.0f, bx + 110.0f, 292.0f, 1.0f, GLOW);
			}
			text_centre(F_BODY, (int)bx + 55, 268, 0, st_yes == i ? INK : DIM, i ? "Repair" : "Not now");
		}
	}
	if (ng_mode)
		ng_draw();	/* 0.98 test 1: over the page, with its own button line */
	(void)st_ask_at;
}

void settings_autostart_changed(void)
{
	st_auto = autostart_on();
}

/* DO_* for main, or -1 = back to HOME */
int settings_pad(unsigned pressed)
{
	if (ng_mode)
	{
		ng_pad(pressed);
		return DO_NOTHING;
	}
	if (st_cask)
	{
		/* 12-15: the DS4 repair: Not now / Repair */
		if (pressed & (PAD_LEFT | PAD_RIGHT))
			st_yes ^= 1;
		if (pressed & PAD_CIRCLE)
			st_cask = 0;
		else if (pressed & PAD_CROSS)
		{
			st_cask = 0;
			if (st_yes)
				ui_say(ctlfix_go() == 0 ? ctlfix_text() : "The repair could not be started. Nothing was changed.");
		}
		return DO_NOTHING;
	}
	if (st_xask)
	{
		/* 12-04: the Prism face's On question: Not now / Turn on */
		if (pressed & (PAD_LEFT | PAD_RIGHT))
			st_yes ^= 1;
		if (pressed & PAD_CIRCLE)
			st_xask = 0;
		else if (pressed & PAD_CROSS)
		{
			st_xask = 0;
			if (st_yes)
			{
				char m[220];

				xmb_face_confirm(m, sizeof m);
				ui_say(m);
			}
		}
		return DO_NOTHING;
	}
	if (st_ask)
	{
		if (pressed & (PAD_LEFT | PAD_RIGHT))
			st_yes ^= 1;
		if (pressed & PAD_CIRCLE)
			st_ask = 0;
		else if (pressed & PAD_CROSS)
		{
			int setup = chk.nonbc ? ne_row(chk.cobra, chk.ne, ne_ship, chk.hen) != NE_ROW_REMOVE : su.state != SU_APP;	/* 0.90: ne_row */

			st_ask = 0;
			if (st_yes)
			{
				if (chk.nonbc && setup)
					ne_prism_keep_set(st_keep);	/* for this Install only (ne_prism.c) */
				return setup ? DO_SETUP : DO_UNSETUP;
			}
		}
		else if ((pressed & PAD_TRIANGLE) && chk.nonbc && ne_ship_own()
			 && ne_row(chk.cobra, chk.ne, ne_ship, chk.hen) != NE_ROW_REMOVE)
			st_keep ^= 1;	/* the Install box's line about the keys (ne_keep.h) */
		else if ((pressed & PAD_TRIANGLE) && chk.nonbc && ne_ship_own() && st_kept)
		{
			/* the Remove box: the kept keys alone. The netemu is not touched, no flash write */
			char m[220];

			st_ask = 0;
			ne_prism_keys_forget(m, sizeof m);
			ui_say(m);
		}
		return DO_NOTHING;
	}
	if (st_help)
	{
		if (help_pad(pressed))
			st_help = 0;
		return DO_NOTHING;
	}
	if (st_covers)
	{
		int r = covers_pad(pressed);

		if (r < 0)
		{
			st_covers = 0;
			return DO_NOTHING;
		}
		return r;
	}
	if (pressed & PAD_CIRCLE)
		return -1;
	if ((pressed & PAD_TRIANGLE) && st_sel == ACT_NETG)
	{
		/* 0.98 test 1: type the server and the streaming address here (X still tests the one saved) */
		if (!chk.nonbc)
			ui_say("Network games play under netemu: PS3 models without PS2 hardware only.");
		else
			ng_open();
		return DO_NOTHING;
	}
	if (pressed & PAD_UP)
		st_sel = act_step(st_sel, -1);
	if (pressed & PAD_DOWN)
		st_sel = act_step(st_sel, 1);
	if (pressed & PAD_CROSS)
	{
		if (st_sel == ACT_HELP)
		{
			st_help = 1;
			help_open();
			return DO_NOTHING;
		}
		if (st_sel == ACT_WMFIX)
			return DO_WMFIX;
		if (st_sel == ACT_PROBE)
			return DO_PROBE;
		if (st_sel == ACT_RECHECK)
			return DO_RECHECK;
		if (st_sel == ACT_PSPL)
		{
			/* v0.61: flips the default between the two launchers; a game's own choice (Square) stays.
			 * v0.69: goes round every installed one: Minis, Remaster, PPSSPP */
			static const int order[3] = { PSPL_MINIS_, PSPL_REMASTER, PSPL_PPSSPP };
			int have = psp_launchers_installed(), now = psp_launcher_for(NULL), next = now, k, at = 0;

			for (k = 0; k < 3; k++)
				if (order[k] == now)
					at = k;
			for (k = 1; k <= 3; k++)
				if (have & order[(at + k) % 3])
				{
					next = order[(at + k) % 3];
					break;
				}
			if (!(have & (have - 1)))
				ui_say(!have ? "No PSP launcher is installed: webMAN's setup can install them."
					: have == PSPL_MINIS_ ? "Only the Minis launcher (PSPM66820) is installed."
					: have == PSPL_REMASTER ? "Only the Remaster launcher (PSPC66820) is installed." : "Only PPSSPP is installed.");
			else if (psp_launcher_set(NULL, next) == 0)
				ui_say(next == PSPL_REMASTER ? "PSP games start with the Remaster launcher (PSPC66820), unless a game has its own choice."
					: next == PSPL_PPSSPP ? (ppsspp_direct() ? "PSP games start in PPSSPP, unless a game has its own choice."
						: "PSP games open in PPSSPP (choose the game again in its list), unless a game has its own choice.")
					: "PSP games start with the Minis launcher (PSPM66820), unless a game has its own choice.");
			else
				ui_say("Could not save the setting.");
			pl_refresh();
			return DO_NOTHING;
		}
		if (st_sel == ACT_PPSD)
		{
			/* v0.80: PPSSPP starts the game outright (launch.h PPS_BOOT_FILE), or opens its own list */
			int on = !ppsspp_direct_on();

			pl_refresh();
			if (!(pl_have & PSPL_PPSSPP))
				ui_say("PPSSPP is not installed.");
			else if (ppsspp_direct_set(on) != 0)
				ui_say("Could not save the setting.");
			else if (!on)
				ui_say("PSP games opened in PPSSPP show its own game list first: choose the game again there.");
			else if (pp_build >= PPS_DIRECT_BUILD)
				ui_say("PSP games opened in PPSSPP start at once, without its game list.");
			else
				ui_say("Saved, but this PPSSPP cannot be handed a game: install build 314 or later. Until then it shows its list.");
			pl_refresh();
			return DO_NOTHING;
		}
		if (st_sel == ACT_BT)
		{
			/* 0.95 (Bananafuzzbuddy 12-13): the Bluetooth DS4 helper for OPL starts; its key file is made here from this
			 * console's own pairing, and again at every OPL start (opl.c pick) */
			int k;

			if (!bt_can && chk.nonbc && btp_on)
				ui_say(bt_pads_set(0) == 0 ? "Off. A DS4 or DualSense works in PS2 games by USB cable only."
					: "Could not delete the pad file. Nothing else changed.");
			else if (!bt_can && chk.nonbc && chk.ne != NE_INSTALLED)
				ui_say("Bluetooth pad support needs the PS2 netemu: install or update it first (PS2 netemu row).");
			else if (!bt_can && chk.nonbc)
			{
				/* 0.97 RC2: the pad file from this console's own pairing (bt_pads.h); again at every Prism start (main.c) */
				const int p = bt_pads_set(1);

				ui_say(p > 0 ? "On. A DS4 or DualSense paired with this PS3 works in PS2 games without a cable. After pairing a new pad, start Prism once."
					: p == 0 ? "On, but no DS4 or DualSense is paired with this PS3 yet. Pair it with a USB cable at the XMB, then start Prism again."
					: p == -3 ? "Could not save the setting."
					: "On, but this PS3's Bluetooth pairing could not be read. Prism tries again at its next start.");
			}
			else if (!bt_can)
				ui_say("Bluetooth pad support works in OPL games on CECHA / B / C / E consoles only.");
			else if (bt_on)
				ui_say(opl_bt_set(0) == 0 ? (OPL_BT_HAS_PB ? "Off. A DS4 in OPL games works by USB cable only."
					: "Off. OPL games use the normal helper (with the PS button menu).") : "Could not save the setting.");
			else if ((k = opl_bt_make_key()) == 0)
				ui_say("No DS4 is paired with this PS3. Pair it with a USB cable at the XMB first, then turn this on.");
			else if (k < 0)
				ui_say("Could not read this PS3's Bluetooth pairing. Nothing changed.");
			else if (opl_bt_set(1) != 0)
				ui_say("Could not save the setting.");
			else if (chk.a01)
				ui_say("On (new on this PS3). A paired DS4 works in OPL games; press PS after the game is up.");
			else
				ui_say(OPL_BT_HAS_PB ? "On. In OPL games a paired DS4 works over Bluetooth; press PS after the game is up."
					: "On. In OPL games a paired DS4 works over Bluetooth. The PS button menu is off while this is on.");
			pl_refresh();
			return DO_NOTHING;
		}
		if (st_sel == ACT_CTLFIX)
		{
			/* 12-15 (Bananafuzzbuddy: a button the user presses, never by itself) */
			ctlfix_refresh();
			if (ctlfix_now() == CF_OFFER)
			{
				st_cask = 1;
				st_yes = 0;	/* starts on "Not now" */
			}
			else
				ui_say(ctlfix_now() == CF_OFF ? "Only a CECHA / B / C / E can need this." : ctlfix_text());
			return DO_NOTHING;
		}
		if (st_sel == ACT_SOUND)
		{
			/* v0.73: the tick, the two notes up and the two notes down; the opening keeps its sound */
			int on = !menu_sounds_on();

			if (menu_sounds_set(on) == 0)
				ui_say(on ? "Menu sounds are on." : "Menu sounds are off. The opening keeps its sound.");
			else
				ui_say("Could not save the setting: it holds until Prism closes.");
			return DO_NOTHING;
		}
		if (st_sel == ACT_NETG)
		{
			/* 0.97 test 9: Network games: test the server in netgames.txt (lists its folders, counts the games) */
			char m[300];

			if (!chk.nonbc)
				ui_say("Network games play under netemu: PS3 models without PS2 hardware only.");
			else
			{
				ng_test(m, sizeof m);
				ui_say(m);
			}
			return DO_NOTHING;
		}
#ifdef PRISM_NE_VIDEO
		if (st_sel == ACT_VIDEO)
		{
			/* 0.99 (vidset.h): Auto, Native, 720p, 1080i, 1080p, round. A game's own choice on its page wins */
			const int st = vid_state();

			if (st != VID_ST_OK)
				ui_say(vid_why(st));
			else
			{
				const int v = vid_next_default(vid_default());
				char m[120];

				if (vid_default_set(v) == 0)
				{
					snprintf(m, sizeof m, v >= VID_720P ? VID_NOTE_FMT : "PS2 picture size: %s, for every PS2 game with no size of its own.", vid_label(v));
					ui_say(m);
				}
				else
					ui_say("Could not save the setting: it holds until Prism closes.");
			}
			return DO_NOTHING;
		}
#endif
#ifdef PRISM_HOME_BAR
		if (st_sel == ACT_DNS)
		{
			dns_search();	/* 0.99: asks each server once, lists the games that have one (dnsfind.h) */
			return DO_NOTHING;
		}
		if (st_sel == ACT_PATCH)
		{
			/* 0.99: the list of games and each game's box are patchpick.c's (one blocking call): the player's own
			 * files; a download, where a package has one, is a row inside that box */
			if (!chk.nonbc)
				ui_say("Game patches work under netemu: PS3 models without PS2 hardware only.");
			else if (chk.hen)
				ui_say("Game patches work under netemu: PS2 disc images do not start on HEN.");
			else
#ifdef PRISM_PATCH_APPLY
				patches_browse();
#else
				ui_say("Game patches are not in this build.");
#endif
			return DO_NOTHING;
		}
#endif
#ifdef PRISM_CONFIG_FETCH
		if (st_sel == ACT_CFGSRC)
		{
			/* 0.99: the address and the list of games are cfgsrc.c's (one blocking call). Prism names no site and asks
			 * nothing by itself: a fetch is one game (after the site and the file were shown) or, on the screen's second
			 * row, every listed game (after the site and the number of games were shown), each only after X was pressed */
			if (!chk.nonbc)
				ui_say(CFGSRC_FOR ": PS3 models without PS2 hardware only.");
			else if (chk.hen)
				ui_say(CFGSRC_FOR ": PS2 disc images do not start on HEN.");
			else
			{
#ifdef PRISM_FILE_FETCH
				files_browse();
#else
				configs_browse();
#endif
				cs_age = 1000;
			}
			return DO_NOTHING;
		}
#endif
#ifdef PRISM_CONFIG_APPLY
		if (st_sel == ACT_CFG)
		{
			/* 0.99 (cfgset.h): default on. The pack is the player's own; Prism ships and downloads none */
			const int on = !cfg_apply_on();

			/* the row is grey there, but grey is only a colour: X must not toggle a setting that no start on such a
			 * console reads (cfg_place is called on the netemu route only), nor say that it is used */
			if (!chk.nonbc)
				ui_say("PS2 game configs work under netemu: PS3 models without PS2 hardware only.");
			else if (chk.hen)
				ui_say("PS2 game configs work under netemu: PS2 disc images do not start on HEN.");
			else if (cfg_apply_set(on) != 0)
				ui_say("Could not save the setting: it holds until Prism closes.");
			else if (!on)
				/* webMAN's own "Auto CONFIG" (on by default) copies one from the pack beside a hard-disk image it mounts
				 * when none is there (webMAN-MOD mount_cobra.h): off here does not stop that, and says so */
				ui_say("PS2 game configs: off. webMAN's Auto CONFIG can still add one to a hard-disk game.");
			else if (!cfg_pack_there())
#ifdef PRISM_CONFIG_FETCH
				ui_say("PS2 game configs: on. No PS2 config pack is installed: only configs you fetched are used.");
#else
				ui_say("PS2 game configs: on, but no PS2 config pack (PS2CONFIG) is installed on this console.");
#endif
			else
				ui_say("PS2 game configs: on. A game's config from the PS2 config pack on this console is used at its start.");
			return DO_NOTHING;
		}
#endif
		if (st_sel == ACT_USBHS)
		{
			/* 0.97 test 13 (usbhs.h): default off */
			int on = !usbhs_on();

			if (usbhs_set(on) == 0)
				ui_say(on ? "PS2 USB 2.0 speed: on, for PS2 games started from a USB drive. If a drive cannot switch, the game plays at the old speed."
					: "PS2 USB 2.0 speed: off.");
			else
				ui_say("Could not save the setting: it holds until Prism closes.");
			return DO_NOTHING;
		}
		if (st_sel == ACT_BG)
		{
			/* 0.97 test 7: calm (the default) or the old lively backdrop */
			int on = !ui_bg_lively();

			if (ui_bg_lively_set(on) == 0)
				ui_say(on ? "Background: lively, with the floating shapes." : "Background: calm.");
			else
				ui_say("Could not save the setting: it holds until Prism closes.");
			return DO_NOTHING;
		}
		if (st_sel == ACT_NAMES)
		{
			/* 1.00: the lists' names now; webMAN's card shortcuts renamed (and moved out of SDCARD) to match */
			int was = ui_names_clean;
			char m[220];

			if (names_clean_set(!was) != 0)
			{
				ui_say("Could not save the setting.");
				return DO_NOTHING;
			}
			ui_names_clean = !was;
			ui_prepare();
			m[0] = 0;
			wm_shortcuts_restyle(was, m, sizeof m);
			if (m[0])
				ui_say(m);
			else
				ui_say(!was ? "Game names without title IDs; webMAN's card games without [SDCARD]."
					: "Game names as on the card; webMAN's card games in its SDCARD folder.");
			return DO_NOTHING;
		}
		if (st_sel == ACT_XMB_AUTO || st_sel == ACT_XMB_COMBO)
		{
			if (!xmb_face_on())
				return DO_NOTHING;
			if (xmb_face_setting_toggle(st_sel == ACT_XMB_COMBO) != 0)
				ui_say("Could not save the setting.");
			else if (xmb_face_auto_on() == 0 && xmb_face_combo_on() == 0)
				ui_say("Both off: the face stays loaded but never opens. Turn the face off above to unload it.");
			else
				ui_say("Takes effect when you leave Prism.");
			return DO_NOTHING;
		}
		if (st_sel == ACT_XMB)
		{
			/* 12-04: Off (always) at once; On after its question (xmb_face.c XMB_ASK); the message says what happened */
			char m[220];

			if (xmb_face_toggle(m, sizeof m) == XMB_ASK)
			{
				st_xask = 1;
				st_yes = 0;	/* starts on "Not now" */
			}
			else
				ui_say(m);
			return DO_NOTHING;
		}
		if (st_sel == ACT_COVERS)
		{
			st_covers = 1;
			covers_open();
			return DO_NOTHING;
		}
		if (st_sel == ACT_WMSC && chk.nonbc)
		{
			/* Prism on non-BC consoles: this row is the PS2 online switch (ne_prism.c) */
			if (chk.ne != NE_INSTALLED)
				ui_say("Install PS2 netemu first (the row above).");
			else if (ne_online_set(!ne_online_on()) != 0)
				ui_say("Could not save the setting.");
			else
				ui_say(ne_online_on() ? "PS2 games get the network adapter (online: LAN cable or Wi-Fi)."
					: "PS2 games start without the network adapter.");
			pl_refresh();
			return DO_NOTHING;
		}
		if (st_sel == ACT_WMSC)
		{
			if (su.state == SU_APP || su.state == SU_BENCH)
				return DO_WMSC;
			ui_say("Set up PS2 play first (the row above).");
			return DO_NOTHING;
		}
		if (chk.nonbc)
		{
			/* Prism on non-BC consoles: Install / Remove the NE netemu, after the same Yes / Not now */
			if (ne_row_ok())
			{
				st_ask = 1;
				st_yes = 0;
				st_keep = 1;	/* keeping the keys is the default (Bananafuzzbuddy 12-24); Triangle in the box says no */
				st_kept = ne_prism_keys_kept();
				st_ask_at = frame;
			}
			else
			{
				char d[200];
				col_t c;

				ne_state_text(&c, d, sizeof d);
				ui_say(d);
			}
			return DO_NOTHING;
		}
		if (su.state == SU_APP || (chk.ps2_ok && su.state != SU_CONFLICT && su.shipped))
		{
			st_ask = 1;
			st_yes = 0;	/* starts on "Not now" */
			st_ask_at = frame;
		}
		else
			ui_say(!chk.ps2_ok ? "Not on this console (see above)." : su.state == SU_CONFLICT ? "Another tool's lines are in the way (see above)." :
				"This Prism is missing its setup files: reinstall the .pkg.");
	}
	return DO_NOTHING;
}
