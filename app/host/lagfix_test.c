/* 0.99 test 7: a PC test of "Less input delay": the rule (src/lagfix_core.c), its glue to the console (src/lagfix.c:
 * the state from chk and ne_prism_exact(), a game's "off" in its settings file, which games' starts read it), and
 * what a start is given, through the real src/ne_cfg.c.
 *
 * Real code under test: src/lagfix.c, src/lagfix_core.c, src/vidset.c (through vidset_glue_pc.c) and vidset_core.c
 * (the rule and "which games" are shared with the picture size), src/ne_gate.c (the route rule), src/gameset.c (the
 * per-game file, in a work folder), src/ne_cfg.c (the start file), and the console model table cut out of src/check.c
 * (host/model_cut.py). Stand-ins: chk, ne_prism_exact(), and gs_game_* (gamesetio.c's three lines each).
 * Built three times by host/lagfix_test.sh: with -DPRISM_NE_LAGFIX=1 -DPRISM_NE_VIDEO=1 (as the package), with
 * -DPRISM_NE_LAGFIX=1 alone, and with -DPRISM_NE_VIDEO=1 alone (a package that has no such row).
 *
 * args: a work folder (empty) [a folder for start files: lr/netemu_lat81/console/start_file_check.py runs them
 * through the built emulator; one sub-folder per expected answer, "on_v3" = the fix on and picture size 3] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>
#include "lagfix.h"
#include "vidset.h"
#include "gameset.h"
#include "gamesetio.h"
#include "check.h"
#include "ne_install.h"
#include "ne_prism.h"
#include "ne_cfg.h"
#include "ne_gate.h"

#ifdef PRISM_NE_LAGFIX
#define HAVE_LAG 1
#else
#define HAVE_LAG 0
#endif
#ifdef PRISM_NE_VIDEO
#define HAVE_VID 1
#else
#define HAVE_VID 0
#endif

extern char glue_vid_file[400];
void glue_vid_restart(void);

check_t chk;
static int glue_exact;
int ne_prism_exact(void) { return glue_exact; }

static char dir[300];
static int h_mkdir(const char *p) { struct stat s; if (stat(p, &s) == 0) return S_ISDIR(s.st_mode) ? 0 : -1; return mkdir(p, 0777); }
static int h_unlink(const char *p) { return unlink(p) == 0 || errno == ENOENT ? 0 : -1; }
static int h_rename(const char *a, const char *b) { return rename(a, b); }
static const gs_ops ops = { h_mkdir, h_unlink, h_rename, NULL };
void gs_game_key(const game_t *g, char *out, int n) { gs_key(g->kind == KIND_OPL ? NULL : g->id, g->name, g->kind == KIND_OPL, out, n); }
int gs_game_get(const game_t *g, const char *k, char *out, int n) { char key[GS_KEY_MAX]; gs_game_key(g, key, sizeof key); return gs_get_one(dir, key, g->name, k, out, n); }
int gs_game_set(const game_t *g, const char *k, const char *v) { char key[GS_KEY_MAX]; gs_game_key(g, key, sizeof key); return gs_set_one(&ops, dir, key, g->name, k, v); }
int gs_game_reset(const game_t *g) { char key[GS_KEY_MAX]; gs_game_key(g, key, sizeof key); return gs_reset(&ops, dir, key); }

static int checks, fails;
static void ok(const char *what, int good) { checks++; if (!good) { fails++; printf("FAIL %s\n", what); } }

static game_t G, G2;
static void con(int nonbc, int cobra, int hen, int ne, int exact)
{
	memset(&chk, 0, sizeof chk);
	chk.nonbc = nonbc; chk.cobra = cobra; chk.hen = hen; chk.ne = ne; glue_exact = exact;
	chk.model = nonbc ? 0x0B : 0x03;	/* check.c: nonbc IS model_family(model) == 3. 0x0B: a slim; 0x03: what a CECHE01 reads */
}

/* the start file a start of g gets, through the real ne_cfg.c, as launch.c fills it: both settings asked afresh */
static char sf[1100];
static int start_file(const game_t *g, int usb, int cheats)
{
	ne_launch_t l;

	memset(&l, 0, sizeof l);
	if (usb)
	{
		l.usb = 1; l.dev_path = "/PS2ISO/a.iso"; l.mounted = NE_CARRIER; l.usbhs = 1;
	}
	else
		l.mounted = "/dev_hdd0/PS2ISO/a.iso";
	l.serial = g->id; l.video = vid_for(g); l.fix = lag_for(g); l.cheats = cheats;
	return ne_cfg_text(sf, sizeof sf, &l);
}
/* its delay line: 3 = exactly one line "fix=3"; 0 = the letters "fix" are nowhere in the file; -1 = anything else */
static int fix_line(const game_t *g)
{
	const char *p;

	if (start_file(g, 0, 0) <= 0) return -1;
	p = strstr(sf, "fix");
	if (!p) return 0;
	if (p == sf || p[-1] != '\n' || strncmp(p, "fix=3\n", 6) || strstr(p + 1, "fix")) return -1;
	return 3;
}
static int ends(const char *tail) { const size_t a = strlen(sf), b = strlen(tail); return a >= b && !strcmp(sf + a - b, tail); }
static void keep(const char *out, const char *sub, const char *name)
{
	char p[500];
	FILE *f;

	if (!out) return;
	snprintf(p, sizeof p, "%s/%s", out, sub); mkdir(p, 0777);
	snprintf(p, sizeof p, "%s/%s/%s.cfg", out, sub, name);
	f = fopen(p, "wb");
	ok("a start file is kept for the emulator's own check", f && fputs(sf, f) >= 0 && fclose(f) == 0);
}

int main(int c, char **v)
{
	char name[240], t[64];
	const char *out = c > 2 && v[2][0] ? v[2] : NULL;
	int i;

	if (c < 2) return 3;
	snprintf(dir, sizeof dir, "%s/games", v[1]);
	snprintf(glue_vid_file, sizeof glue_vid_file, "%s/video.txt", v[1]);
	snprintf(G.name, sizeof G.name, "GTASA.ISO"); snprintf(G.id, sizeof G.id, "SLUS_209.46"); G.where = 2;
	snprintf(G2.name, sizeof G2.name, "MGS3D1.ISO"); snprintf(G2.id, sizeof G2.id, "SLUS_209.15"); G2.where = 2;
	printf("built %s the delay row and %s the picture size setting\n", HAVE_LAG ? "WITH" : "WITHOUT", HAVE_VID ? "WITH" : "WITHOUT");

	/* --- the rule, with no console (the same in every build) */
	{
		static const struct { const char *w; int off; } w[] = {
			{ "off", 1 }, { "", 0 }, { "Off", 0 }, { "OFF", 0 }, { "of", 0 }, { "offx", 0 }, { "off ", 0 }, { " off", 0 }, { "off\n", 0 },
			{ "on", 0 }, { "0", 0 }, { "1", 0 }, { "3", 0 }, { "no", 0 }, { "auto", 0 }, { "o", 0 },
		};
		static const int st[] = { VID_ST_NO_BUILD, VID_ST_NO_MODEL, VID_ST_NO_NETEMU, VID_ST_OLD_NETEMU, VID_ST_UNSURE };
		int a, b, k;

		ok("the start file's number is 3, the key is \"delay\", the word is \"off\"", LAG_FIX_ON == 3 && !strcmp(LAG_KEY, "delay") && !strcmp(LAG_OFF_WORD, "off"));
		ok("no word at all (NULL) is not off", lag_word_off(NULL) == 0);
		for (i = 0; i < (int)(sizeof w / sizeof w[0]); i++)
		{
			snprintf(name, sizeof name, "the word [%s] (case %d) is %s", w[i].w, i, w[i].off ? "off" : "not off");
			ok(name, lag_word_off(w[i].w) == w[i].off);
			for (a = 0; a < 2; a++) for (b = 0; b < 2; b++)
			{
				snprintf(name, sizeof name, "a start, state %s, game %s, the word [%s] (case %d): %s", a ? "ok" : "not ok", b ? "reads the file" : "does not", w[i].w, i,
					a && b && !w[i].off ? "3" : "no line");
				ok(name, lag_value(a, b, w[i].w) == (a && b && !w[i].off ? 3 : 0));
			}
		}
		ok("a start with no word: 3 only where the state is ok and the game reads the file",
			lag_value(1, 1, NULL) == 3 && lag_value(0, 1, NULL) == 0 && lag_value(1, 0, NULL) == 0 && lag_value(0, 0, NULL) == 0);
		ok("the row says On and Off", !strcmp(lag_label(0), "On") && !strcmp(lag_label(1), "Off"));
		ok("a usable row has no reason", lag_why(VID_ST_OK) == NULL);
		for (i = 0; i < 5; i++)
		{
			snprintf(name, sizeof name, "state %d: a reason, one line of the page (119 characters at most), ending in a full stop", st[i]);
			ok(name, lag_why(st[i]) && strlen(lag_why(st[i])) > 20 && strlen(lag_why(st[i])) <= 119 && lag_why(st[i])[strlen(lag_why(st[i])) - 1] == '.');
			for (k = 0; k < i; k++)
			{
				snprintf(name, sizeof name, "states %d and %d have different reasons", st[k], st[i]);
				ok(name, lag_why(st[i]) && lag_why(st[k]) && strcmp(lag_why(st[i]), lag_why(st[k])) != 0);
			}
		}
		ok("an older netemu: the reason names Update; none: Install; neither names the other",
			strstr(lag_why(VID_ST_OLD_NETEMU), "PS2 netemu, Update.") && !strstr(lag_why(VID_ST_OLD_NETEMU), "Install")
			&& strstr(lag_why(VID_ST_NO_NETEMU), "PS2 netemu, Install.") && !strstr(lag_why(VID_ST_NO_NETEMU), "Update"));
		ok("cannot tell: the picture size row's own sentence (the package again, never the netemu row)",
			!strcmp(lag_why(VID_ST_UNSURE), vid_why(VID_ST_UNSURE)) && !strstr(lag_why(VID_ST_UNSURE), "Settings"));
		for (i = 0; i < 64; i++)
		{
			const int bu = i & 1, nb = (i >> 1) & 1, he = (i >> 2) & 1, in = (i >> 3) & 1, ol = (i >> 4) & 1, ex = (i >> 5) & 1;
			const int want = !bu ? VID_ST_NO_BUILD : (!nb || he) ? VID_ST_NO_MODEL : ol ? VID_ST_OLD_NETEMU : !in ? VID_ST_NO_NETEMU : ex ? VID_ST_OK : VID_ST_UNSURE;

			snprintf(name, sizeof name, "the rule, case %d (build %d, no PS2 hardware %d, HEN %d, installed %d, older %d, exact %d)", i, bu, nb, he, in, ol, ex);
			ok(name, lag_rule(bu, nb, he, in, ol, ex) == want);
		}
	}

#ifdef PRISM_NE_LAGFIX
	/* --- one game's own word */
	con(1, 1, 0, NE_INSTALLED, 1);
	ok("a game with no file is On, and its start gets fix=3", lag_game_off(&G) == 0 && lag_for(&G) == 3 && fix_line(&G) == 3);
	ok("the game switched off: saved as the word \"off\" under \"delay\", the other game is still On",
		lag_game_set(&G, 1) == 0 && lag_game_off(&G) == 1 && gs_game_get(&G, "delay", t, sizeof t) == 1 && !strcmp(t, "off") && lag_game_off(&G2) == 0);
	ok("... and its start gets NO line, the other game's start still fix=3", lag_for(&G) == 0 && fix_line(&G) == 0 && lag_for(&G2) == 3 && fix_line(&G2) == 3);
	ok("off a second time: still saved, still off", lag_game_set(&G, 1) == 0 && lag_game_off(&G) == 1);
	ok("a value that is not 0 or 1 is refused and changes nothing (the game is off)", lag_game_set(&G, 2) == -1 && lag_game_set(&G, -1) == -1 && lag_game_set(&G, 3) == -1 && lag_game_off(&G) == 1);
	ok("On again: the line is gone from the game's file, the start gets fix=3", lag_game_set(&G, 0) == 0 && lag_game_off(&G) == 0 && gs_game_get(&G, "delay", t, sizeof t) == 0 && fix_line(&G) == 3);
	ok("a value that is not 0 or 1 is refused and changes nothing (the game is On)", lag_game_set(&G, 2) == -1 && lag_game_off(&G) == 0 && gs_game_get(&G, "delay", t, sizeof t) == 0);
	{
		static const char *const w[] = { "Off", "OFF", "on", "0", "1", "no", "offx", "o" };

		for (i = 0; i < (int)(sizeof w / sizeof w[0]); i++)
		{
			snprintf(name, sizeof name, "the word [%s] in the game's file: the page says On and the start gets fix=3", w[i]);
			ok(name, gs_game_set(&G, "delay", w[i]) == 0 && lag_game_off(&G) == 0 && lag_for(&G) == 3 && fix_line(&G) == 3);
		}
		lag_game_set(&G, 0);
	}
	{
		/* a settings folder that cannot be made: the page must hear it */
		char keepdir[300], p[400];
		FILE *f;

		snprintf(keepdir, sizeof keepdir, "%s", dir);
		snprintf(p, sizeof p, "%s/a_file", v[1]); f = fopen(p, "wb"); if (f) fclose(f);
		snprintf(dir, sizeof dir, "%s/a_file/games", v[1]);
		ok("the game's file cannot be written: -1, not \"saved\"", lag_game_set(&G, 1) == -1);
		snprintf(dir, sizeof dir, "%s", keepdir);
		ok("... and the game is still On", lag_game_off(&G) == 0 && fix_line(&G) == 3);
	}

	/* --- what a start is given: only on exactly this package's emulator */
	ok("setup: the first game On, the second off", lag_game_set(&G, 0) == 0 && lag_game_set(&G2, 1) == 0);
	{
		static const struct { const char *what; int nonbc, cobra, hen, ne, exact, st; } s[] = {
			{ "a slim, this package's emulator (exact)", 1, 1, 0, NE_INSTALLED, 1, VID_ST_OK },
			{ "installed, and Prism cannot tell which", 1, 1, 0, NE_INSTALLED, 0, VID_ST_UNSURE },
			{ "an older Prism's emulator", 1, 1, 0, NE_OLDER, 0, VID_ST_OLD_NETEMU },
			{ "an older one, and exact left at 1 from another look", 1, 1, 0, NE_OLDER, 1, VID_ST_OLD_NETEMU },
			{ "the stock file", 1, 1, 0, NE_STOCK, 0, VID_ST_NO_NETEMU },
			{ "the stock file, exact left at 1", 1, 1, 0, NE_STOCK, 1, VID_ST_NO_NETEMU },
			{ "an unknown file in flash", 1, 1, 0, NE_UNKNOWN, 1, VID_ST_NO_NETEMU },
			{ "no netemu file", 1, 1, 0, NE_MISSING, 1, VID_ST_NO_NETEMU },
			{ "a console with PS2 hardware", 0, 1, 0, NE_INSTALLED, 1, VID_ST_NO_MODEL },
			{ "a slim without Cobra", 1, 0, 0, NE_INSTALLED, 1, VID_ST_NO_MODEL },
			{ "a slim on HEN", 1, 1, 1, NE_INSTALLED, 1, VID_ST_NO_MODEL },
			{ "a slim on HEN that answers no Cobra", 1, 0, 1, NE_INSTALLED, 1, VID_ST_NO_MODEL },
		};
		for (i = 0; i < (int)(sizeof s / sizeof s[0]); i++)
		{
			con(s[i].nonbc, s[i].cobra, s[i].hen, s[i].ne, s[i].exact);
			snprintf(name, sizeof name, "%s: the state", s[i].what);
			ok(name, lag_state() == s[i].st);
			snprintf(name, sizeof name, "%s: the start of a game that is On %s", s[i].what, s[i].st == VID_ST_OK ? "gets fix=3" : "gets NO line");
			ok(name, lag_for(&G) == (s[i].st == VID_ST_OK ? 3 : 0) && fix_line(&G) == (s[i].st == VID_ST_OK ? 3 : 0));
			snprintf(name, sizeof name, "%s: the start of a game that is off gets NO line", s[i].what);
			ok(name, lag_for(&G2) == 0 && fix_line(&G2) == 0);
		}
	}

	/* --- only a game whose start Prism makes on its own netemu route gets the line (and has the row: screens.c asks
	 * vid_game_can, the question the Picture size row asks) */
	con(1, 1, 0, NE_INSTALLED, 1);
	{
		int kind, where, n_yes = 0, m;
		game_t X;

		for (kind = 0; kind <= 6; kind++) for (where = 0; where <= 14; where++)
		{
			const int file_place = where == 2 || (where >= 3 && where <= 10) || where == 14;	/* hard disk, USB 0..7, a server */
			const int want = kind <= 2 && file_place;

			X = G; X.kind = (unsigned char)kind; X.where = where;
			snprintf(name, sizeof name, "a slim, kind %d in place %d, On: %s", kind, where, want ? "the start gets fix=3" : "the start gets NO line");
			ok(name, lag_game_off(&X) == 0 && vid_game_can(&X) == want && lag_for(&X) == (want ? 3 : 0) && fix_line(&X) == (want ? 3 : 0));
			lag_game_set(&X, 1);
			snprintf(name, sizeof name, "a slim, kind %d in place %d, off: NO line", kind, where);
			ok(name, lag_game_off(&X) == 1 && lag_for(&X) == 0 && fix_line(&X) == 0);
			lag_game_set(&X, 0);
			snprintf(name, sizeof name, "kind %d in place %d: the line is there exactly when launch.c's own question sends this start to netemu", kind, where);
			ok(name, (lag_for(&X) == 3) == (ne_route(model_family(chk.model), chk.ne == NE_INSTALLED, kind, where, NULL) == NE_ROUTE_NE));
			n_yes += lag_for(&X) == 3;
		}
		ok("on a slim 30 of the 105 kinds and places get it (3 kinds of image in 10 places)", n_yes == 30);
		{
			static const struct { const char *what; int ne, exact; } s[] = { { "cannot tell", NE_INSTALLED, 0 }, { "older", NE_OLDER, 0 }, { "stock", NE_STOCK, 0 } };
			int bad;

			for (i = 0; i < 3; i++)
			{
				bad = 0;
				con(1, 1, 0, s[i].ne, s[i].exact);
				for (kind = 0; kind <= 6; kind++) for (where = 0; where <= 14; where++)
				{
					X = G; X.kind = (unsigned char)kind; X.where = where;
					bad += lag_for(&X) != 0 || fix_line(&X) != 0;
				}
				snprintf(name, sizeof name, "netemu %s: none of the 105 kinds and places gets a line", s[i].what);
				ok(name, bad == 0);
			}
		}
		for (m = -1; m <= 0x10; m++)
		{
			const int fam = model_family(m);

			memset(&chk, 0, sizeof chk);
			chk.model = m; chk.nonbc = fam == 3; chk.cobra = 1; chk.ne = NE_INSTALLED; glue_exact = 1;
			X = G;
			snprintf(name, sizeof name, "model code %d (family %d), an image on the hard disk, On: %s", m, fam, fam == 3 ? "fix=3" : "no line");
			ok(name, (lag_state() == VID_ST_OK) == (fam == 3) && lag_for(&X) == (fam == 3 ? 3 : 0) && fix_line(&X) == (fam == 3 ? 3 : 0));
		}
		/* two states check.c cannot make (chk.nonbc and the model code disagree): either way no line */
		memset(&chk, 0, sizeof chk); chk.model = 0x03; chk.nonbc = 1; chk.cobra = 1; chk.ne = NE_INSTALLED; glue_exact = 1;
		ok("chk.nonbc says no PS2 hardware and the model code says CECHE: no line", lag_for(&X) == 0 && fix_line(&X) == 0);
		memset(&chk, 0, sizeof chk); chk.model = 0x0B; chk.nonbc = 0; chk.cobra = 1; chk.ne = NE_INSTALLED; glue_exact = 1;
		ok("the model code says slim and chk.nonbc does not: no line", lag_state() == VID_ST_NO_MODEL && lag_for(&X) == 0 && fix_line(&X) == 0);
		con(1, 1, 0, NE_INSTALLED, 1);
	}

	/* --- the whole start file, with the other lines a start can have */
	lag_game_set(&G, 0); lag_game_set(&G2, 1);
	{
		int on_n, off_n;
		game_t U = G;

		U.where = 3;	/* the first USB drive */
		on_n = start_file(&G, 0, 0);
		ok("hard disk, On: the file ends with the id and fix=3", on_n > 0 && ends("id=SLUS_209.46\nfix=3\n") && !strstr(sf, "video") && !strstr(sf, "lat="));
		keep(out, "on_v0", "hdd");
		off_n = start_file(&G2, 0, 0);
		ok("hard disk, off: the file ends with the id, and On is exactly 6 bytes longer", off_n > 0 && ends("id=SLUS_209.15\n") && !strstr(sf, "fix") && on_n == off_n + 6);
		keep(out, "off_v0", "hdd");
		ok("hard disk, On, with cheats: cheats=1, then fix=3", start_file(&G, 0, 1) > 0 && ends("id=SLUS_209.46\ncheats=1\nfix=3\n"));
		keep(out, "on_v0", "hdd_cheats");
		ok("hard disk, off, with cheats: cheats=1 is the last line", start_file(&G2, 0, 1) > 0 && ends("id=SLUS_209.15\ncheats=1\n") && !strstr(sf, "fix"));
		keep(out, "off_v0", "hdd_cheats");
		ok("USB, On: the USB lines, then fix=3", start_file(&U, 1, 0) > 0 && strstr(sf, "mode=iso\niso=/PS2ISO/a.iso\n") && strstr(sf, "\nusbhs=2\n") && ends("id=SLUS_209.46\nfix=3\n"));
		keep(out, "on_v0", "usb");
		ok("USB, On, with cheats", start_file(&U, 1, 1) > 0 && ends("id=SLUS_209.46\ncheats=1\nfix=3\n"));
		keep(out, "on_v0", "usb_cheats");
		lag_game_set(&U, 1);
		ok("USB, off: no line", start_file(&U, 1, 1) > 0 && ends("id=SLUS_209.46\ncheats=1\n") && !strstr(sf, "fix"));
		keep(out, "off_v0", "usb_cheats");
		lag_game_set(&U, 0);
#ifdef PRISM_NE_VIDEO
		/* with a picture size: video= stays the file's last line, fix= stands before it */
		ok("setup: the default is 1080p, the first game's own size 1080i", vid_default_set(VID_1080P) == 0 && vid_game_set(&G, VID_1080I) == 0);
		ok("hard disk, On, its own 1080i: fix=3, then video=3", start_file(&G, 0, 0) > 0 && ends("id=SLUS_209.46\nfix=3\nvideo=3\n"));
		keep(out, "on_v3", "hdd");
		ok("hard disk, On, cheats, its own 1080i: cheats=1, fix=3, video=3", start_file(&G, 0, 1) > 0 && ends("id=SLUS_209.46\ncheats=1\nfix=3\nvideo=3\n"));
		keep(out, "on_v3", "hdd_cheats");
		ok("hard disk, off, the 1080p default: video=4 and no fix line", start_file(&G2, 0, 0) > 0 && ends("id=SLUS_209.15\nvideo=4\n") && !strstr(sf, "fix"));
		keep(out, "off_v4", "hdd");
		ok("USB, On, cheats, the game's 1080i", start_file(&U, 1, 1) > 0 && ends("id=SLUS_209.46\ncheats=1\nfix=3\nvideo=3\n"));
		keep(out, "on_v3", "usb_cheats");
		ok("a new picture size does not touch the delay choice", vid_game_set(&G2, VID_720P) == 0 && lag_game_off(&G2) == 1 && vid_game_set(&G, VID_NATIVE) == 0 && lag_game_off(&G) == 0);
		ok("a new delay choice does not touch the picture size", lag_game_set(&G, 1) == 0 && vid_game(&G) == VID_NATIVE && lag_game_set(&G, 0) == 0 && vid_game(&G) == VID_NATIVE
			&& lag_game_set(&G2, 0) == 0 && vid_game(&G2) == VID_720P && lag_game_set(&G2, 1) == 0 && vid_game(&G2) == VID_720P);
		ok("both words stand in the game's file", gs_game_get(&G2, "video", t, sizeof t) == 1 && !strcmp(t, "720p") && gs_game_get(&G2, "delay", t, sizeof t) == 1 && !strcmp(t, "off"));
		ok("hard disk, off, its own 720p: video=2 and no fix line", start_file(&G2, 0, 0) > 0 && ends("id=SLUS_209.15\nvideo=2\n") && !strstr(sf, "fix"));
		keep(out, "off_v2", "hdd");
		ok("hard disk, On, Native: fix=3, then video=1", start_file(&G, 0, 0) > 0 && ends("id=SLUS_209.46\nfix=3\nvideo=1\n"));
		keep(out, "on_v1", "hdd");
		vid_game_set(&G, -1); vid_game_set(&G2, -1); vid_default_set(VID_AUTO);
#else
		ok("a package with the delay row and no picture size setting: never a video line", start_file(&G, 0, 0) > 0 && !strstr(sf, "video"));
#endif
	}

	/* --- Reset on the game page (main.c DO_GS_RESET: gs_game_reset) */
	ok("setup: a card choice and off in the game's file", gs_game_set(&G, "card", "A.VM2") == 0 && lag_game_set(&G, 1) == 0 && lag_game_off(&G) == 1 && fix_line(&G) == 0);
	ok("Reset: done", gs_game_reset(&G) == 0);
	ok("after Reset the game is On again and its card choice is gone too", lag_game_off(&G) == 0 && fix_line(&G) == 3 && gs_game_get(&G, "card", t, sizeof t) == 0 && gs_game_get(&G, "delay", t, sizeof t) == 0);
	ok("... and the other game, which is off, was not touched", lag_game_off(&G2) == 1 && fix_line(&G2) == 0);
#else
	/* a package without the row, on a console where an earlier package left a game's "off" */
	gs_game_set(&G2, "delay", "off");
	for (i = 0; i < 2; i++)
	{
		con(1, 1, 0, NE_INSTALLED, i);
		ok("no row in this package: the state says so", lag_state() == VID_ST_NO_BUILD);
		ok("no row in this package: a start gets NO line, whatever was saved before", lag_for(&G) == 0 && fix_line(&G) == 0 && lag_for(&G2) == 0 && fix_line(&G2) == 0);
	}
	(void)t; (void)keep; (void)ends; (void)out;
#endif
	printf("lagfix_test: %d checks, %d FAILED\n", checks, fails);
	return fails ? 1 : 0;
}
