/* 0.97 test 4: the per-game settings file (src/gameset.c) on the PC.
 *   gameset_test <empty work folder>      exit code = failures */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/stat.h>
#include "gameset.h"

static int fails, checks;

static void is(int got, int want, const char *what)
{
	checks++;
	if (got != want)
	{
		printf("FAIL  %s: got %d, want %d\n", what, got, want);
		fails++;
	}
}

static void same(const char *got, const char *want, const char *what)
{
	checks++;
	if (strcmp(got ? got : "(null)", want ? want : "(null)"))
	{
		printf("FAIL  %s: got [%s], want [%s]\n", what, got ? got : "(null)", want ? want : "(null)");
		fails++;
	}
}

/* ---- the file operations, as the console's are: rename refuses an existing target ---- */
static int fail_rename, fail_mkdir, n_unlink, n_rename;

static int h_mkdir(const char *p)
{
	struct stat st;

	if (fail_mkdir)
		return -1;
	if (stat(p, &st) == 0)
		return S_ISDIR(st.st_mode) ? 0 : -1;
	return mkdir(p, 0777);
}

static int h_unlink(const char *p)
{
	n_unlink++;
	if (unlink(p) == 0 || errno == ENOENT)
		return 0;
	return -1;
}

static int h_rename(const char *a, const char *b)
{
	struct stat st;

	n_rename++;
	if (fail_rename || stat(b, &st) == 0)
		return -1;
	return rename(a, b);
}

static int spoil;

/* the disk gives back something else than was written: the .new loses its last byte */
static void h_written(const char *tmp)
{
	if (spoil)
		truncate(tmp, 3);
}

static const gs_ops ops = { h_mkdir, h_unlink, h_rename, h_written };

static int exists(const char *p)
{
	struct stat st;

	return stat(p, &st) == 0;
}

static void put(const char *p, const char *s)
{
	FILE *f = fopen(p, "wb");

	fputs(s, f);
	fclose(f);
}

static void get(const char *p, char *out, int n)
{
	FILE *f = fopen(p, "rb");
	int k = 0;

	out[0] = 0;
	if (f)
	{
		k = (int)fread(out, 1, (size_t)n - 1, f);
		fclose(f);
	}
	out[k] = 0;
}

int main(int argc, char **argv)
{
	char D[300], p[400], k[GS_KEY_MAX], b[4096], v[GS_VMAX], cpf[400], plf[400];
	gs_t s, t;
	int i, r;

	if (argc < 2)
		return 99;
	snprintf(D, sizeof D, "%s/games", argv[1]);

	/* ---- keys ---- */
	gs_key("SLUS_212.43", "Metal Gear Solid 3.iso", 0, k, sizeof k);
	same(k, "SLUS_212.43", "key: an ID as it is");
	gs_key("SL/S:21", "x", 0, k, sizeof k);
	same(k, "SL_S_21", "key: unsafe characters made _");
	gs_key("..AB", "x", 0, k, sizeof k);
	is(k[0] != '.', 1, "key: never starts with a dot");
	gs_key("", "Tiny Tees.iso", 0, k, sizeof k);
	is(!strncmp(k, "N_", 2) && strlen(k) == 10, 1, "key: no ID = N_ + 8 hex");
	gs_key("SLUS_212.43", "OPL SD", 1, k, sizeof k);
	is(!strncmp(k, "OPL_", 4) && strlen(k) == 12, 1, "key: OPL entry = OPL_ + hash, even with an ID");
	is(gs_fnv("") == 2166136261u, 1, "fnv of empty");
	is(gs_fnv("a") == 0xE40C292Cu, 1, "fnv of a (FNV-1a 32 reference)");
	gs_key(NULL, "A", 0, k, sizeof k);
	{
		char k2[GS_KEY_MAX];

		gs_key(NULL, "B", 0, k2, sizeof k2);
		is(strcmp(k, k2) != 0, 1, "key: different names, different keys");
	}

	/* ---- set / get ---- */
	memset(&s, 0, sizeof s);
	is(gs_set(&s, "card", "MAIN32_2.VM2"), 0, "set card");
	same(gs_get(&s, "card"), "MAIN32_2.VM2", "get card");
	is(gs_set(&s, "card", "-"), 0, "set card again");
	is(s.n, 1, "set again: one line");
	same(gs_get(&s, "card"), "-", "get card replaced");
	is(gs_set(&s, "pspl", "ppsspp"), 0, "set pspl");
	is(gs_set(&s, "card", ""), 0, "clear card");
	is(gs_get(&s, "card") == NULL, 1, "cleared = NULL");
	same(gs_get(&s, "pspl"), "ppsspp", "the other line kept after a clear");
	is(gs_set(&s, "a=b", "x"), -1, "key with = refused");
	is(gs_set(&s, "", "x"), -1, "empty key refused");
	is(gs_set(&s, "x", "a\nb"), -1, "value with newline refused");
	is(gs_set(&s, "ver", "2"), -1, "ver is not a setting");
	is(gs_set(&s, "name", "x"), -1, "name is not a setting");
	{
		char big[GS_VMAX + 8];

		memset(big, 'a', sizeof big);
		big[GS_VMAX - 1] = 0;
		is(gs_set(&s, "x", big), 0, "value of GS_VMAX-1 kept");
		big[GS_VMAX - 1] = 'a';
		big[GS_VMAX] = 0;
		is(gs_set(&s, "x", big), -1, "value of GS_VMAX refused");
		gs_set(&s, "x", "");
	}
	memset(&t, 0, sizeof t);
	for (i = 0; i < GS_LINES; i++)
	{
		char kk[16];

		snprintf(kk, sizeof kk, "k%d", i);
		gs_set(&t, kk, "1");
	}
	is(gs_set(&t, "one_more", "1"), -1, "full refused");
	is(gs_set(&t, "k3", "2"), 0, "full: an existing line can still change");

	/* ---- save / load ---- */
	gs_key("SLUS_212.43", NULL, 0, k, sizeof k);
	memset(&s, 0, sizeof s);
	gs_set(&s, "card", "MAIN32_2.VM2");
	is(gs_save(&ops, D, k, "MGS3", &s), 0, "save (folder made)");
	snprintf(p, sizeof p, "%s/%s.txt", D, k);
	get(p, b, sizeof b);
	same(b, "ver=1\nname=MGS3\ncard=MAIN32_2.VM2\n", "file text");
	snprintf(p, sizeof p, "%s/%s.txt.new", D, k);
	is(exists(p), 0, "no .new left");
	is(gs_load(D, k, NULL, &t), 0, "load");
	same(gs_get(&t, "card"), "MAIN32_2.VM2", "loaded card");
	gs_set(&s, "pspl", "minis");
	is(gs_save(&ops, D, k, "MGS3", &s), 0, "save over an existing file");
	is(gs_load(D, k, NULL, &t), 0, "load 2");
	same(gs_get(&t, "pspl"), "minis", "loaded pspl");
	is(t.n, 2, "two lines");
	is(gs_load(D, "SCUS_000.00", NULL, &t), 1, "no file = 1");
	is(t.n, 0, "no file = empty");

	/* rename fails: the old file is ... gone (unlink first, as savefiles.c), the .new removed, -1 */
	fail_rename = 1;
	gs_set(&s, "pspl", "remaster");
	is(gs_save(&ops, D, k, "MGS3", &s), -1, "rename fails = -1");
	snprintf(p, sizeof p, "%s/%s.txt.new", D, k);
	is(exists(p), 0, "rename fails: no .new left");
	fail_rename = 0;
	is(gs_save(&ops, D, k, "MGS3", &s), 0, "save again after");
	is(gs_get_one(D, k, NULL, "pspl", v, sizeof v), 1, "get_one found");
	same(v, "remaster", "get_one value");
	is(gs_get_one(D, k, NULL, "nothing", v, sizeof v), 0, "get_one not set");
	same(v, "", "get_one not set = empty");

	/* the read-back differs: -1, no .new left, the file that was there is untouched */
	spoil = 1;
	gs_set(&s, "pspl", "ppsspp");
	is(gs_save(&ops, D, k, "MGS3", &s), -1, "read-back differs = -1");
	spoil = 0;
	snprintf(p, sizeof p, "%s/%s.txt.new", D, k);
	is(exists(p), 0, "read-back differs: no .new left");
	is(gs_get_one(D, k, NULL, "pspl", v, sizeof v), 1, "read-back differs: old file still there");
	same(v, "remaster", "read-back differs: old value kept");

	/* mkdir fails */
	fail_mkdir = 1;
	is(gs_save(&ops, D, "SCUS_971.13", "x", &s), -1, "mkdir fails = -1");
	fail_mkdir = 0;

	/* nothing set: the file goes */
	memset(&t, 0, sizeof t);
	is(gs_save(&ops, D, k, "MGS3", &t), 0, "save empty");
	snprintf(p, sizeof p, "%s/%s.txt", D, k);
	is(exists(p), 0, "save empty = file removed");
	is(gs_save(&ops, D, k, "MGS3", &t), 0, "save empty with no file = 0");

	/* reset */
	is(gs_set_one(&ops, D, k, NULL, "card", "-"), 0, "set_one");
	is(exists(p), 1, "set_one wrote");
	is(gs_reset(&ops, D, k), 0, "reset");
	is(exists(p), 0, "reset removed");

	/* hashed key: name must match */
	gs_key(NULL, "Tiny Tees.iso", 0, k, sizeof k);
	is(gs_set_one(&ops, D, k, "Tiny Tees.iso", "card", "A.VM2"), 0, "hashed set_one");
	is(gs_get_one(D, k, "Tiny Tees.iso", "card", v, sizeof v), 1, "hashed: right name reads");
	is(gs_get_one(D, k, "Other.iso", "card", v, sizeof v), 0, "hashed: another name (a collision) reads nothing");
	is(gs_load(D, k, "Other.iso", &t), -1, "hashed: collision = -1");
	/* a collision is replaced by the asking game's own file, not merged */
	is(gs_set_one(&ops, D, k, "Other.iso", "pspl", "minis"), 0, "collision: set_one replaces");
	is(gs_get_one(D, k, "Other.iso", "card", v, sizeof v), 0, "collision: the other game's card not inherited");
	is(gs_get_one(D, k, "Other.iso", "pspl", v, sizeof v), 1, "collision: own line there");

	/* broken files */
	snprintf(p, sizeof p, "%s/BADV_000.01.txt", D);
	put(p, "ver=2\ncard=X\n");
	is(gs_load(D, "BADV_000.01", NULL, &t), -1, "ver 2 = -1");
	is(t.n, 0, "ver 2 = empty");
	snprintf(p, sizeof p, "%s/NOVR_000.01.txt", D);
	put(p, "card=X\n");
	is(gs_load(D, "NOVR_000.01", NULL, &t), -1, "no ver = -1");
	snprintf(p, sizeof p, "%s/CRLF_000.01.txt", D);
	put(p, "ver=1\r\nname=\r\n# a note\r\n\r\njunk line\r\ncard=Y.VM2\r\n");
	is(gs_load(D, "CRLF_000.01", NULL, &t), 0, "CRLF, comments, junk: read");
	same(gs_get(&t, "card"), "Y.VM2", "CRLF value clean");
	is(t.n, 1, "junk passed over");
	snprintf(p, sizeof p, "%s/BIGG_000.01.txt", D);
	{
		FILE *f = fopen(p, "wb");

		fputs("ver=1\n", f);
		for (i = 0; i < 300; i++)
			fputs("# padding padding\n", f);
		fclose(f);
	}
	is(gs_load(D, "BIGG_000.01", NULL, &t), -1, "too big = -1");
	is(gs_set_one(&ops, D, "BIGG_000.01", NULL, "card", "Z.VM2"), 0, "set_one over a broken file");
	is(gs_load(D, "BIGG_000.01", NULL, &t), 0, "replaced by a good file");
	is(t.n, 1, "only the new line");

	/* ---- ids in the old files ---- */
	is(gs_looks_like_id("SLUS_212.43"), 1, "id: PS2");
	is(gs_looks_like_id("ULUS10041"), 1, "id: PSP");
	is(gs_looks_like_id("SLUS-21243"), 1, "id: with -");
	is(gs_looks_like_id("Ico.iso"), 0, "id: a file name");
	is(gs_looks_like_id("TINY_TEES.ISO"), 0, "id: capitals file name");
	is(gs_looks_like_id("SLUS_2124"), 0, "id: too few digits");
	is(gs_looks_like_id("SLUS_212.43.iso"), 0, "id: too long");
	is(gs_looks_like_id("slus_212.43"), 0, "id: lower case");

	/* ---- migration ---- */
	snprintf(D, sizeof D, "%s/mig", argv[1]);
	mkdir(D, 0777);
	snprintf(cpf, sizeof cpf, "%s/card_pick.txt", argv[1]);
	snprintf(plf, sizeof plf, "%s/psp_launcher.txt", argv[1]);
	put(cpf, "SLUS_212.43\tMAIN32_2.VM2\nTiny Tees.iso\t-\nOPL:OPL SD\tMAIN32_1.VM2\nbroken line\n\tnokey\nSCUS_973.99\tOLD.VM2\nSCUS_973.99\tNEW.VM2\n");
	put(plf, "default=ppsspp\nULUS10041=remaster\nGame.cso=minis\nULES00151=weird\n");
	snprintf(D, sizeof D, "%s/mig/games", argv[1]);
	/* SCUS_973.99 already has a card in the new file: the new file wins */
	mkdir(D, 0777);
	is(gs_set_one(&ops, D, "SCUS_973.99", NULL, "card", "KEEP.VM2"), 0, "pre-existing new setting");
	r = gs_migrate(&ops, D, cpf, plf);
	is(r, 5, "migrated: 3 cards (the 4th set already) + 2 launchers");
	is(gs_get_one(D, "SLUS_212.43", NULL, "card", v, sizeof v), 1, "mig: id card");
	same(v, "MAIN32_2.VM2", "mig: id card value");
	gs_key(NULL, "Tiny Tees.iso", 0, k, sizeof k);
	is(gs_get_one(D, k, "Tiny Tees.iso", "card", v, sizeof v), 1, "mig: name card");
	same(v, "-", "mig: XMB's card value");
	gs_key(NULL, "OPL SD", 1, k, sizeof k);
	is(gs_get_one(D, k, "OPL SD", "card", v, sizeof v), 1, "mig: OPL card");
	same(v, "MAIN32_1.VM2", "mig: OPL value");
	is(gs_get_one(D, "SCUS_973.99", NULL, "card", v, sizeof v), 1, "mig: existing kept");
	same(v, "KEEP.VM2", "mig: the new file wins over the old");
	is(gs_get_one(D, "ULUS10041", NULL, "pspl", v, sizeof v), 1, "mig: psp id");
	same(v, "remaster", "mig: psp value");
	gs_key(NULL, "Game.cso", 0, k, sizeof k);
	is(gs_get_one(D, k, "Game.cso", "pspl", v, sizeof v), 1, "mig: psp name");
	is(gs_get_one(D, "ULES00151", NULL, "pspl", v, sizeof v), 0, "mig: unknown launcher passed over");
	snprintf(p, sizeof p, "%s/default.txt", D);
	is(exists(p), 0, "mig: the default is not a game");
	get(cpf, b, sizeof b);
	is(strstr(b, "SLUS_212.43\tMAIN32_2.VM2") != NULL, 1, "mig: old file untouched");
	snprintf(p, sizeof p, "%s/" GS_MIGRATED, D);
	is(exists(p), 1, "mig: marked");
	/* once only: a change after does not come back from the old file */
	is(gs_set_one(&ops, D, "SLUS_212.43", NULL, "card", ""), 0, "player clears the card");
	is(gs_migrate(&ops, D, cpf, plf), 0, "mig again = 0 (marked)");
	is(gs_get_one(D, "SLUS_212.43", NULL, "card", v, sizeof v), 0, "mig again: the cleared card stays cleared");
	/* no old files at all: marked, 0 */
	snprintf(D, sizeof D, "%s/mig2", argv[1]);
	is(gs_migrate(&ops, D, "/nonexistent/a", "/nonexistent/b"), 0, "mig with no old files = 0");
	snprintf(p, sizeof p, "%s/" GS_MIGRATED, D);
	is(exists(p), 1, "mig with no old files: marked");
	/* a write failure: not marked, so it is tried again */
	snprintf(D, sizeof D, "%s/mig3", argv[1]);
	mkdir(D, 0777);
	fail_rename = 1;
	put(p, "");	/* (p is mig2's marker; harmless) */
	is(gs_migrate(&ops, D, cpf, NULL), -1, "mig: a write fails = -1");
	snprintf(p, sizeof p, "%s/" GS_MIGRATED, D);
	is(exists(p), 0, "mig: a write fails = not marked");
	fail_rename = 0;
	is(gs_migrate(&ops, D, cpf, NULL) > 0, 1, "mig: tried again, works");
	is(exists(p), 1, "mig: marked after");

	printf("gameset: %d checks, %d failed\n", checks, fails);
	return fails;
}
