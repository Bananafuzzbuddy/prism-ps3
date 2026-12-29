/* Host test of src/vidset_core.c (the picture size setting's rules) and of the line ne_cfg.c writes for it.
 * With a folder as argument it also writes one prism_ne.cfg per value there (vid_<n>.cfg), for the emulator's own
 * checker (lr/netemu_vid77/tools/vo_cfg_check.py). */
#include <stdio.h>
#include <string.h>
#include "vidset_core.h"
#include "ne_cfg.h"

static int checks, failed;

static void ok(const char *what, int cond)
{
	checks++;
	if (!cond)
	{
		failed++;
		printf("FAIL %s\n", what);
	}
}

int main(int argc, char **argv)
{
	static const char *const w[VID_N] = { "auto", "native", "720p", "1080i", "1080p" };
	static const char *const bad[] = { "", " ", "Auto", "AUTO", "1080", "1080p ", " 720p", "720P", "480p", "0", "4", "native\n", "auto1", "au" };
	char name[160];
	int v, i;

	for (v = 0; v < VID_N; v++)
	{
		snprintf(name, sizeof name, "value %d", v);
		ok(name, vid_word(v) && !strcmp(vid_word(v), w[v]) && vid_parse(w[v]) == v && vid_parse(vid_word(v)) == v);
		ok("every label is a word of its own", vid_label(v) && vid_label(v)[0] && strlen(vid_label(v)) <= 6);
		for (i = 0; i < v; i++)
			ok("no two values share a word or a label", strcmp(vid_word(v), vid_word(i)) && strcmp(vid_label(v), vid_label(i)));
	}
	/* the numbers are the emulators': they must never move */
	ok("the numbers are auto 0, native 1, 720p 2, 1080i 3, 1080p 4", VID_AUTO == 0 && VID_NATIVE == 1 && VID_720P == 2 && VID_1080I == 3 && VID_1080P == 4 && VID_N == 5);
	ok("no word outside 0..4", !vid_word(-1) && !vid_word(5) && !vid_word(100) && !vid_word(-100));
	ok("a label outside 0..4 is Auto's", !strcmp(vid_label(-1), "Auto") && !strcmp(vid_label(5), "Auto") && !strcmp(vid_label(0), "Auto"));
	ok("NULL is no word", vid_parse(NULL) == -1);
	for (i = 0; i < (int)(sizeof bad / sizeof bad[0]); i++)
	{
		snprintf(name, sizeof name, "\"%s\" is no word", bad[i]);
		ok(name, vid_parse(bad[i]) == -1);
	}
	/* one start: the game's own word wins, also "auto"; anything else follows the default; a broken default is auto */
	for (v = 0; v < VID_N; v++)
		for (i = -3; i < VID_N + 3; i++)
		{
			const int d = i >= 0 && i < VID_N ? i : VID_AUTO;

			ok("the game's own choice wins over every default", vid_resolve(w[v], i) == v);
			ok("no own choice: the default", vid_resolve(NULL, i) == d && vid_resolve("", i) == d);
			ok("a word that is none of the five: the default, never a guess", vid_resolve("1080", i) == d && vid_resolve("Auto", i) == d);
		}
	ok("a game set to auto is NOT following a 1080p default", vid_resolve("auto", VID_1080P) == VID_AUTO);
	/* the rows' steps */
	ok("the game row: default, auto, native, 720p, 1080i, 1080p, default", vid_next_game(-1) == 0 && vid_next_game(0) == 1 && vid_next_game(1) == 2
	   && vid_next_game(2) == 3 && vid_next_game(3) == 4 && vid_next_game(4) == -1);
	ok("the game row from a broken value", vid_next_game(-2) == -1 && vid_next_game(5) == -1 && vid_next_game(99) == -1);
	ok("the SETTINGS row: auto, native, 720p, 1080i, 1080p, auto", vid_next_default(0) == 1 && vid_next_default(1) == 2 && vid_next_default(2) == 3
	   && vid_next_default(3) == 4 && vid_next_default(4) == 0);
	ok("the SETTINGS row from a broken value", vid_next_default(-1) == 0 && vid_next_default(5) == 0);
	{
		int seen = 0, n = 0;

		for (v = -1; n < 6; v = vid_next_game(v), n++)
			seen |= 1 << (v + 1);
		ok("six presses of the game row show all six choices and come back", seen == 0x3f && v == -1);
	}
	ok("the game row backwards: default, 1080p, 1080i, 720p, native, auto, default", vid_prev_game(-1) == 4 && vid_prev_game(4) == 3 && vid_prev_game(3) == 2
	   && vid_prev_game(2) == 1 && vid_prev_game(1) == 0 && vid_prev_game(0) == -1);
	ok("the game row backwards from a broken value", vid_prev_game(-2) == -1 && vid_prev_game(5) == -1 && vid_prev_game(99) == -1);
	for (v = -1; v < VID_N; v++)
		ok("Left undoes Right and Right undoes Left", vid_prev_game(vid_next_game(v)) == v && vid_next_game(vid_prev_game(v)) == v);
	{
		/* may the setting be offered and used: every one of the 64 inputs */
		int b, nb, h, in, ol, ex, n_ok = 0;

		for (b = 0; b < 2; b++) for (nb = 0; nb < 2; nb++) for (h = 0; h < 2; h++) for (in = 0; in < 2; in++) for (ol = 0; ol < 2; ol++) for (ex = 0; ex < 2; ex++)
		{
			const int st = vid_rule(b, nb, h, in, ol, ex);
			const int want = !b ? VID_ST_NO_BUILD : (!nb || h) ? VID_ST_NO_MODEL : ol ? VID_ST_OLD_NETEMU : !in ? VID_ST_NO_NETEMU : !ex ? VID_ST_UNSURE : VID_ST_OK;

			snprintf(name, sizeof name, "rule build %d nonbc %d hen %d installed %d older %d exact %d", b, nb, h, in, ol, ex);
			ok(name, st == want);
			ok("OK only with everything: the build, the model, no HEN, installed, not older, exact", (st == VID_ST_OK) == (b && nb && !h && in && !ol && ex));
			n_ok += st == VID_ST_OK;
		}
		ok("exactly one of the 64 is OK", n_ok == 1);
	}
	{
		/* which games' starts read the setting: every model family, kind and place (games.h) */
		int fam, kind, where, n_yes = 0;

		for (fam = 0; fam <= 3; fam++) for (kind = 0; kind <= 6; kind++) for (where = 0; where <= 14; where++)
		{
			const int file_place = where == 2 || (where >= 3 && where <= 10) || where == 14;	/* hard disk, USB 0..7, a server */
			const int want = fam == 3 && kind <= 2 && file_place;

			snprintf(name, sizeof name, "a start reads the size: family %d kind %d where %d", fam, kind, where);
			ok(name, vid_game_ok(fam, kind, where) == want);
			n_yes += vid_game_ok(fam, kind, where);
		}
		ok("3 kinds in 10 places on one family read it, nothing else", n_yes == 30);
		ok("an image on the hard disk, on a USB drive, on a server: yes", vid_game_ok(3, 0, 2) && vid_game_ok(3, 0, 3) && vid_game_ok(3, 0, 10) && vid_game_ok(3, 0, 14));
		ok("the drive's disc, a disc shortcut, OPL: no", !vid_game_ok(3, 4, 11) && !vid_game_ok(3, 5, 2) && !vid_game_ok(3, 6, 2));
		ok("a game on a card or in the drive: no", !vid_game_ok(3, 0, 0) && !vid_game_ok(3, 0, 1) && !vid_game_ok(3, 0, 11) && !vid_game_ok(3, 0, 12) && !vid_game_ok(3, 0, 13));
		ok("a console with PS2 hardware: no", !vid_game_ok(1, 0, 2) && !vid_game_ok(2, 0, 2) && !vid_game_ok(0, 0, 2));
	}
	ok("OK has no reason; every other state has a sentence of its own", !vid_why(VID_ST_OK) && vid_why(VID_ST_NO_BUILD) && vid_why(VID_ST_NO_MODEL)
	   && vid_why(VID_ST_NO_NETEMU) && vid_why(VID_ST_OLD_NETEMU) && vid_why(VID_ST_UNSURE));
	for (v = VID_ST_NO_BUILD; v <= VID_ST_UNSURE; v++)
		for (i = VID_ST_NO_BUILD; i < v; i++)
			ok("no two states share a sentence", strcmp(vid_why(v), vid_why(i)) != 0);
	ok("an older netemu is sent to Update, a missing one to Install", strstr(vid_why(VID_ST_OLD_NETEMU), "Update") && !strstr(vid_why(VID_ST_OLD_NETEMU), "Install")
	   && strstr(vid_why(VID_ST_NO_NETEMU), "Install") && !strstr(vid_why(VID_ST_NO_NETEMU), "Update"));
	/* "cannot tell" must never point at the netemu row: on such an install it offers only Remove, which costs the
	 * netemu and the kept keys */
	ok("the cannot-tell sentence says to install the Prism .pkg again (the card rule's words) and names no Settings row", strstr(vid_why(VID_ST_UNSURE), "install the Prism .pkg again")
	   && !strstr(vid_why(VID_ST_UNSURE), "Settings") && !strstr(vid_why(VID_ST_UNSURE), "Update") && !strstr(vid_why(VID_ST_UNSURE), "Remove"));
	for (v = VID_720P; v < VID_N; v++)
	{
		char m[200];
		const int k = snprintf(m, sizeof m, VID_NOTE_FMT, vid_label(v));

		ok("the note about the PS3's Display Settings fits a toast (119 characters) for every size", k > 20 && k <= 119 && !strchr(m, '\n') && strstr(m, vid_label(v)) == m);
	}
	for (v = VID_ST_NO_BUILD; v <= VID_ST_UNSURE; v++)
		ok("every reason fits the game page's row (119 characters)", strlen(vid_why(v)) <= 119);

	/* what a start writes for each value, through the real ne_cfg.c */
	for (v = -1; v <= VID_N; v++)
	{
		char out[1100], want[32];
		const ne_launch_t l = { 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS_212.43", 0, NULL, 0, v, 0, 0 };	/* the last two fields: cheats (0.99) and fix (0.99 test 7), not this test's */
		const int r = ne_cfg_text(out, sizeof out, &l);

		snprintf(want, sizeof want, "video=%d\n", v);
		snprintf(name, sizeof name, "the start file for %d", v);
		if (v >= 1 && v <= 4)
			ok(name, r > 8 && !strcmp(out + r - 8, want) && strstr(out, "video=") == out + r - 8);
		else
			ok(name, r > 0 && !strstr(out, "video"));
		if (argc > 1 && v >= 0 && v < VID_N)
		{
			char p[600];
			FILE *f;

			snprintf(p, sizeof p, "%s/vid_%d.cfg", argv[1], v);
			f = fopen(p, "wb");
			if (f)
			{
				fwrite(out, 1, (size_t)r, f);
				fclose(f);
			}
			ok("the file for the emulator's checker was written", f != NULL);
		}
	}
	printf("vidset_test: %d checks, %d FAILED\n", checks, failed);
	return failed != 0;
}
