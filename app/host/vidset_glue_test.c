/* 0.99: a PC test of src/vidset.c: the glue between the picture size rule (vidset_core.c, which host/vidset_test.c
 * covers) and the console: the state from chk and ne_prism_exact(), the default's file, a game's own word in its
 * settings file, which games' starts read it, and what a start is given. From the independent review of 0.99
 * test 2 and test 3 (2026-12-25); before it this file was compiled by the PS3 compiler only.
 *
 * Real code under test: src/vidset.c (through vidset_glue_pc.c), src/vidset_core.c, src/ne_gate.c (the route rule),
 * src/gameset.c (the per-game file, written to a work folder with the PC file operations of host/gameset_test.c),
 * src/ne_cfg.c (the start file), and the console model table with model_family() cut out of src/check.c as they are
 * (host/model_cut.py). Stand-ins: chk, ne_prism_exact(), and gs_game_* (gamesetio.c's three lines each).
 * Built twice by host/vidset_glue.sh: with -DPRISM_NE_VIDEO=1 (as 0.99) and without (a package with no such setting).
 *
 * arg: a work folder (empty) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>
#include "vidset.h"
#include "gameset.h"
#include "gamesetio.h"
#include "check.h"
#include "ne_install.h"
#include "ne_prism.h"
#include "ne_cfg.h"
#include "ne_gate.h"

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
/* what a start of g puts into netemu's start file, through the real ne_cfg.c: the number of its video= line, 0 = no
 * line at all, -1 = a line that is not the file's last or is not 1..4 */
static int glue_line(const game_t *g)
{
	char out[1100];
	ne_launch_t l;
	const char *p;
	int r;

	memset(&l, 0, sizeof l);
	l.mounted = "/dev_hdd0/PS2ISO/a.iso"; l.serial = g->id; l.video = vid_for(g);
	r = ne_cfg_text(out, sizeof out, &l);
	p = r > 0 ? strstr(out, "video") : NULL;
	if (!p) return 0;
	if (strncmp(p, "video=", 6) || p[6] < '1' || p[6] > '4' || p[7] != '\n' || p[8]) return -1;
	return p[6] - '0';
}
static void file_put(const char *s) { FILE *f = fopen(glue_vid_file, "wb"); if (f) { fputs(s, f); fclose(f); } }
static int file_is(const char *s) { char b[64] = ""; FILE *f = fopen(glue_vid_file, "rb"); size_t n; if (!f) return s == NULL; n = fread(b, 1, sizeof b - 1, f); b[n] = 0; fclose(f); return s && !strcmp(b, s); }

int main(int c, char **v)
{
	static const char *const w[VID_N] = { "auto", "native", "720p", "1080i", "1080p" };
	char name[200], t[64];
	int i, d;

	if (c < 2) return 3;
	snprintf(dir, sizeof dir, "%s/games", v[1]);
	snprintf(glue_vid_file, sizeof glue_vid_file, "%s/video.txt", v[1]);
	snprintf(G.name, sizeof G.name, "GTASA.ISO"); snprintf(G.id, sizeof G.id, "SLUS_209.46"); G.where = 2;
	snprintf(G2.name, sizeof G2.name, "MGS3D1.ISO"); snprintf(G2.id, sizeof G2.id, "SLUS_209.15"); G2.where = 2;
#ifdef PRISM_NE_VIDEO
	printf("built WITH the picture size setting (as 0.99 test 3)\n");

	/* --- the default's file */
	con(1, 1, 0, NE_INSTALLED, 1);
	ok("no file: the default is Auto", vid_default() == VID_AUTO && file_is(NULL));
	for (i = 0; i < 2 * VID_N; i++)
	{
		const int x = (i + 1) % VID_N;
		snprintf(name, sizeof name, "the default set to %s: saved, holds at once, and after a restart of Prism", w[x]);
		snprintf(t, sizeof t, "%s\n", w[x]);
		ok(name, vid_default_set(x) == 0 && vid_default() == x && (glue_vid_restart(), vid_default()) == x);
		snprintf(name, sizeof name, "the file for %s: %s", w[x], x ? "its one word" : "no file");
		ok(name, x ? file_is(t) : file_is(NULL));
	}
	ok("a value outside 0..4 is refused and changes nothing", vid_default_set(4) == 0 && vid_default_set(5) == -1 && vid_default_set(-1) == -1 && vid_default() == 4 && file_is("1080p\n"));
	{
		static const struct { const char *text; int want; } f[] = {
			{ "1080p\n", 4 }, { "1080p\r\n", 4 }, { "720p", 2 }, { "native\n\n", 1 }, { "auto\n", 0 },
			{ "", 0 }, { "\n", 0 }, { "1080p \n", 0 }, { " 1080p\n", 0 }, { "AUTO\n", 0 }, { "1080\n", 0 }, { "4\n", 0 },
			{ "\xef\xbb\xbf" "1080p\n", 0 }, { "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx1080p\n", 0 }, { "1080pxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx\n", 0 },
		};
		for (i = 0; i < (int)(sizeof f / sizeof f[0]); i++)
		{
			file_put(f[i].text); glue_vid_restart();
			snprintf(name, sizeof name, "a default file of %d bytes (case %d) reads as %s", (int)strlen(f[i].text), i, w[f[i].want]);
			ok(name, vid_default() == f[i].want);
		}
	}
	/* a file that cannot be written: the message says "it holds until Prism closes" */
	unlink(glue_vid_file); glue_vid_restart();
	snprintf(glue_vid_file, sizeof glue_vid_file, "%s/no_such_folder/video.txt", v[1]);
	ok("the file cannot be written: -1, and the choice holds while Prism runs", vid_default_set(3) == -1 && vid_default() == 3);
	glue_vid_restart();
	ok("... and is gone after a restart, as the message says", vid_default() == VID_AUTO);
	snprintf(glue_vid_file, sizeof glue_vid_file, "%s/video.txt", v[1]);
	/* Auto must take the file away; one that cannot be removed is reported */
	mkdir(glue_vid_file, 0777); snprintf(name, sizeof name, "%s/x", glue_vid_file); { FILE *f = fopen(name, "wb"); if (f) fclose(f); }
	glue_vid_restart();
	ok("Auto with a file that cannot be removed: -1 (not reported as saved)", vid_default_set(VID_AUTO) == -1);
	unlink(name); rmdir(glue_vid_file); glue_vid_restart();

	/* --- one game's own word */
	ok("a game with no file follows the default", vid_game(&G) == -1);
	for (i = 0; i < VID_N; i++)
	{
		snprintf(name, sizeof name, "the game set to %s: saved and read back, the other game still follows the default", w[i]);
		ok(name, vid_game_set(&G, i) == 0 && vid_game(&G) == i && gs_game_get(&G, VID_KEY, t, sizeof t) == 1 && !strcmp(t, w[i]) && vid_game(&G2) == -1);
	}
	ok("a value outside -1..4 is refused and changes nothing", vid_game_set(&G, 5) == -1 && vid_game_set(&G, -2) == -1 && vid_game(&G) == 4);
	ok("back to the default: the line is gone from the game's file", vid_game_set(&G, -1) == 0 && vid_game(&G) == -1 && gs_game_get(&G, VID_KEY, t, sizeof t) == 0);
	ok("the game's own Auto is NOT \"follow the default\"", vid_game_set(&G, VID_AUTO) == 0 && vid_game(&G) == 0 && vid_game(&G) != -1);
	ok("a word in the game's file that is none of the five: the page shows \"follow the default\"", gs_game_set(&G, VID_KEY, "1080") == 0 && vid_game(&G) == -1);
	vid_game_set(&G, -1);

	/* --- what a start is given: only on exactly this package's emulator */
	ok("setup: default 1080p, the game's own 1080i", vid_default_set(VID_1080P) == 0 && vid_game_set(&G, VID_1080I) == 0);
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
			ok(name, vid_state() == s[i].st);
			snprintf(name, sizeof name, "%s: the start of a game with its own 1080i %s", s[i].what, s[i].st == VID_ST_OK ? "gets video=3" : "gets NO line");
			ok(name, vid_for(&G) == (s[i].st == VID_ST_OK ? 3 : 0) && glue_line(&G) == (s[i].st == VID_ST_OK ? 3 : 0));
			snprintf(name, sizeof name, "%s: the start of a game that follows the 1080p default %s", s[i].what, s[i].st == VID_ST_OK ? "gets video=4" : "gets NO line");
			ok(name, vid_for(&G2) == (s[i].st == VID_ST_OK ? 4 : 0) && glue_line(&G2) == (s[i].st == VID_ST_OK ? 4 : 0));
		}
	}
	con(1, 1, 0, NE_INSTALLED, 1);
	for (d = 0; d < VID_N; d++)
	{
		vid_default_set(d);
		snprintf(name, sizeof name, "default %s: a game with no word of its own gets %s", w[d], d ? "that line" : "no line");
		ok(name, vid_game(&G2) == -1 && vid_for(&G2) == d && glue_line(&G2) == d);
		for (i = 0; i < VID_N; i++)
		{
			vid_game_set(&G, i);
			snprintf(name, sizeof name, "default %s, the game's own %s: the game's own wins", w[d], w[i]);
			ok(name, vid_for(&G) == i && glue_line(&G) == i);
		}
		gs_game_set(&G, VID_KEY, "1080");
		snprintf(name, sizeof name, "default %s, a word that is none of the five in the game's file: the default", w[d]);
		ok(name, vid_for(&G) == d && glue_line(&G) == d);
	}
	ok("default 1080p and the game's own Auto: NO line (not the default's 1080p)", vid_default_set(VID_1080P) == 0 && vid_game_set(&G, VID_AUTO) == 0 && vid_for(&G) == 0 && glue_line(&G) == 0);

	/* --- test 3: only a game whose start Prism makes on its own netemu route has the row and gets the line */
	con(1, 1, 0, NE_INSTALLED, 1);
	ok("setup: the default is 1080p", vid_default_set(VID_1080P) == 0);
	{
		int kind, where, n_yes = 0, m;
		game_t X;

		for (kind = 0; kind <= 6; kind++) for (where = 0; where <= 14; where++)
		{
			const int file_place = where == 2 || (where >= 3 && where <= 10) || where == 14;	/* hard disk, USB 0..7, a server */
			const int want = kind <= 2 && file_place;

			X = G; X.kind = (unsigned char)kind; X.where = where;
			vid_game_set(&X, VID_1080I);
			snprintf(name, sizeof name, "a slim, kind %d in place %d, its own 1080i: %s", kind, where, want ? "the row, and the start gets video=3" : "no row, and the start gets NO line");
			ok(name, vid_game(&X) == VID_1080I && vid_game_can(&X) == want && vid_for(&X) == (want ? 3 : 0) && glue_line(&X) == (want ? 3 : 0));
			vid_game_set(&X, -1);
			snprintf(name, sizeof name, "a slim, kind %d in place %d, following the 1080p default: %s", kind, where, want ? "video=4" : "NO line");
			ok(name, vid_for(&X) == (want ? 4 : 0) && glue_line(&X) == (want ? 4 : 0));
			snprintf(name, sizeof name, "kind %d in place %d: the row is there exactly when launch.c's own question sends this start to netemu", kind, where);
			ok(name, vid_game_can(&X) == (ne_route(model_family(chk.model), chk.ne == NE_INSTALLED, kind, where, NULL) == NE_ROUTE_NE));
			n_yes += vid_game_can(&X);
		}
		ok("on a slim 30 of the 105 kinds and places can have it (3 kinds of image in 10 places)", n_yes == 30);
		/* the same games on a console that is not exact: never a line */
		{
			static const struct { const char *what; int ne, exact; } s[] = { { "cannot tell", NE_INSTALLED, 0 }, { "older", NE_OLDER, 0 }, { "stock", NE_STOCK, 0 } };
			int bad = 0;

			for (i = 0; i < 3; i++)
			{
				bad = 0;
				con(1, 1, 0, s[i].ne, s[i].exact);
				for (kind = 0; kind <= 6; kind++) for (where = 0; where <= 14; where++)
				{
					X = G; X.kind = (unsigned char)kind; X.where = where;
					vid_game_set(&X, VID_1080I);
					bad += vid_for(&X) != 0 || glue_line(&X) != 0;
					vid_game_set(&X, -1);
				}
				snprintf(name, sizeof name, "netemu %s: none of the 105 kinds and places gets a line", s[i].what);
				ok(name, bad == 0);
			}
		}
		/* every model code check.c can meet, with chk.nonbc as check.c sets it from the same table */
		ok("the model table: 1 = PS2 chips, 2 and 3 = GS only, 4 to 7 and every later code = no PS2 hardware, 0 and \"not read\" = unknown",
		   model_family(1) == 1 && model_family(2) == 2 && model_family(3) == 2 && model_family(4) == 3 && model_family(5) == 3 && model_family(6) == 3
		   && model_family(7) == 3 && model_family(8) == 3 && model_family(0x0B) == 3 && model_family(0) == 0 && model_family(-1) == 0);
		for (m = -1; m <= 0x10; m++)
		{
			const int fam = model_family(m);

			memset(&chk, 0, sizeof chk);
			chk.model = m; chk.nonbc = fam == 3; chk.cobra = 1; chk.ne = NE_INSTALLED; glue_exact = 1;
			X = G;
			vid_game_set(&X, VID_1080I);
			snprintf(name, sizeof name, "model code %d (family %d), an image on the hard disk with its own 1080i: %s", m, fam, fam == 3 ? "the row and video=3" : "no row, no line");
			ok(name, vid_game_can(&X) == (fam == 3) && (vid_state() == VID_ST_OK) == (fam == 3) && vid_for(&X) == (fam == 3 ? 3 : 0) && glue_line(&X) == (fam == 3 ? 3 : 0));
		}
		/* two states check.c cannot make (chk.nonbc and the model code disagree): either way no line */
		memset(&chk, 0, sizeof chk); chk.model = 0x03; chk.nonbc = 1; chk.cobra = 1; chk.ne = NE_INSTALLED; glue_exact = 1;
		ok("chk.nonbc says no PS2 hardware and the model code says CECHE: no row, no line", !vid_game_can(&X) && vid_for(&X) == 0);
		memset(&chk, 0, sizeof chk); chk.model = 0x0B; chk.nonbc = 0; chk.cobra = 1; chk.ne = NE_INSTALLED; glue_exact = 1;
		ok("the model code says slim and chk.nonbc does not: no line", vid_state() == VID_ST_NO_MODEL && vid_for(&X) == 0);
		vid_game_set(&X, -1);
		con(1, 1, 0, NE_INSTALLED, 1);
	}

	/* --- Reset on the game page (main.c DO_GS_RESET: gs_game_reset) */
	ok("setup: a card choice and a picture size in the game's file", gs_game_set(&G, "card", "A.VM2") == 0 && vid_game_set(&G, VID_720P) == 0 && vid_game(&G) == VID_720P);
	ok("Reset: done", gs_game_reset(&G) == 0);
	ok("after Reset the game follows the default again, its card choice is gone too, and the default itself is untouched",
	   vid_game(&G) == -1 && gs_game_get(&G, "card", t, sizeof t) == 0 && vid_for(&G) == VID_1080P && vid_default() == VID_1080P && file_is("1080p\n"));
	{
		char key[GS_KEY_MAX], p[400]; struct stat s;
		gs_game_key(&G, key, sizeof key); snprintf(p, sizeof p, "%s/%s.txt", dir, key);
		ok("and its settings file is gone from the folder", stat(p, &s) != 0);
	}
#else
	printf("built WITHOUT the picture size setting\n");
	/* a package without the setting, on a console where an earlier package left a default and a game's own word */
	file_put("1080p\n");
	gs_game_set(&G, VID_KEY, "1080i");
	for (i = 0; i < 2; i++)
	{
		con(1, 1, 0, NE_INSTALLED, i);
		ok("no setting in this package: the state says so", vid_state() == VID_ST_NO_BUILD);
		ok("no setting in this package: a start gets NO line, whatever was saved before", vid_for(&G) == 0 && glue_line(&G) == 0 && vid_for(&G2) == 0 && glue_line(&G2) == 0);
	}
#endif
	printf("vidset_glue_test: %d checks, %d FAILED\n", checks, fails);
	return fails ? 1 : 0;
}
