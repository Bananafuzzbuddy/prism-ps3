/* src/patchpick_core.c on the PC: a folder tree under t/, real files. Exit code = failures. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include "patchpick_core.h"
#include "cht_build.h"
#include "cht_apply.h"
#include "pnach.h"
#include "gamesetio.h"

static int checks, fails, no_rename, fail_nth;	/* fail_nth: that rename from now fails, once */
static void ok(const char *w, int g) { checks++; if (!g) fails++; printf("%s %s\n", g ? "PASS" : "FAIL", w); }
static int c_unlink(const char *p) { return access(p, F_OK) ? 0 : unlink(p); }
static int c_mkdir(const char *p) { return access(p, F_OK) ? mkdir(p, 0755) : 0; }
static int c_rename(const char *a, const char *b) { if (fail_nth && !--fail_nth) return -1; return no_rename || !access(b, F_OK) ? -1 : rename(a, b); }	/* as the console: never onto a file */
static void c_list(const char *dir, void (*each)(void *, const char *, unsigned long long), void *ctx)
{
	DIR *d = opendir(dir); struct dirent *e; struct stat st; char p[600];
	if (!d) return;
	while ((e = readdir(d))) { snprintf(p, sizeof p, "%s/%s", dir, e->d_name); if (e->d_name[0] != '.' && !stat(p, &st) && S_ISREG(st.st_mode)) each(ctx, e->d_name, (unsigned long long)st.st_size); }
	closedir(d);
}
static const pp_ops ops = { c_list, c_mkdir, c_unlink, c_rename };
int ne_prism_exact(void) { return 1; }
const gs_ops gs_console = { c_mkdir, c_unlink, c_rename, NULL };
void gs_game_key(const game_t *g, char *o, int n) { gs_key(g->id, g->name, 0, o, n); }
int gs_game_get(const game_t *g, const char *k, char *o, int n) { char key[GS_KEY_MAX]; gs_game_key(g, key, sizeof key); return gs_get_one("t/games", key, g->name, k, o, n); }
int gs_game_set(const game_t *g, const char *k, const char *v) { char key[GS_KEY_MAX]; gs_game_key(g, key, sizeof key); return gs_set_one(&gs_console, "t/games", key, g->name, k, v); }

static void put(const char *p, const char *s) { FILE *f = fopen(p, "wb"); if (!f) { printf("no %s\n", p); return; } fputs(s, f); fclose(f); }
static int is(const char *p, const char *s) { static char b[70000]; int n = pp_read(p, b, sizeof b); return n == (int)strlen(s) && !memcmp(b, s, (size_t)n); }
static pp_scan_t S;
static pp_offer *find(const char *name, int src) { int i; for (i = 0; i < S.n; i++) if (S.o[i].src == src && !strcmp(S.o[i].name, name)) return &S.o[i]; return NULL; }
static void scan(int crc) { S.serial = "SLUS_212.43"; S.game_path = "t/hdd/MGS3D2.ISO"; S.usb = "t/usb00"; S.has_crc = crc; S.crc = 0x01B2FA7F; pp_scan(&ops, &S); }

/* a small PS2 program: one function, its end near the end of the code */
static unsigned char elf[4096];
static void w32(int o, unsigned v) { int i; for (i = 0; i < 4; i++) elf[o + i] = (unsigned char)(v >> 8 * i); }
static void mk_elf(void)
{
	int i;
	memcpy(elf, "\177ELF\1\1", 6); w32(24, 0x100000); w32(28, 52); elf[44] = 1;
	w32(52, 1); w32(56, 1024); w32(60, 0x100000); w32(68, 2048);
	for (i = 0; i < 2048; i += 4) w32(1024 + i, 0x24020000u + (unsigned)i);
	w32(1024 + 2000, 0x27BDFFF0); w32(1024 + 2036, 0x03E00008); w32(1024 + 2040, 0x27BD0010);
}

#define PN "SLUS-21243_01B2FA7F.pnach"
#define PT "[Widescreen 16:9]\npatch=1,EE,202050AC,extended,3F400000\n[Once]\npatch=0,EE,20205000,extended,00000001\n"
#define CT "Ammo\n20300000 00000063\nBad\n80300000 00000001\nAmmo\n20300004 00000064\n"

int main(void)
{
	static game_t g;
	static cht_file f;
	static char conv[65536], out[65536], big[60000];
	static pn_info info;
	pp_offer *o;
	char name[PP_NAME], t[64];
	int i, k, n, why;

	setvbuf(stdout, NULL, _IONBF, 0);
	strcpy(g.id, "SLUS_212.43"); strcpy(g.name, "MGS3D2.ISO"); mk_elf();
	scan(0);
	ok("empty folders: nothing offered", S.n == 0 && !S.need_crc && !S.other && !S.more);
	put("t/my_patches/" PN, PT); put("t/usb000/PRISM_CHEATS/x.cht", "\"MGS3 /ID SLUS_212.43\"\n" CT);
	put("t/usb000/PRISM_CHEATS/other.cht", "\"X /ID SLUS_213.59\"\n" CT); put("t/usb000/PRISM_CHEATS/free.cht", CT);
	put("t/hdd/MGS3D2.cht", CT); put("t/hdd/GAME.cht", CT); put("t/hdd/MGS3D2.ISO", "x"); put("t/usb001/PRISM_PATCHES/01B2FA7F.PNACH", PT "// b\n");
	put("t/usb001/PRISM_PATCHES/SLUS-21243_11111111.pnach", PT); put("t/usb001/PRISM_PATCHES/SLUS-21359_053D2239.pnach", PT);
	put("t/cheats/SLUS_212.43 mine.cht", CT); put("t/patches/" PN, PT "// down\n"); put("t/patches/01B2FA7F.pnach", PT "// d2\n");
	scan(0);
	ok("without the checksum: no .pnach offered, and it is asked for", S.need_crc > 0 && !find(PN, PP_CONSOLE) && find("x.cht", PP_STICK));
	scan(1);
	ok("beside the game: the file named as the image", (o = find("MGS3D2.cht", PP_ISO)) && !strcmp(o->stored, "SLUS_212.43 MGS3D2.cht") && !o->pnach);
	ok("beside the game: another game's file is not offered", !find("GAME.cht", PP_ISO));
	ok("stick: by its /ID line, stored with the serial", (o = find("x.cht", PP_STICK)) && !strcmp(o->stored, "SLUS_212.43 x.cht") && !strcmp(o->path, "t/usb000/PRISM_CHEATS/x.cht"));
	ok("stick: another game's, and one that says nothing, are not", !find("other.cht", PP_STICK) && !find("free.cht", PP_STICK));
	ok("stick: .PNACH by checksum, stored in small letters", (o = find("01B2FA7F.PNACH", PP_STICK)) && o->pnach && !strcmp(o->stored, "01B2FA7F.pnach"));
	ok("another version is counted, another game is not", S.other == 1);
	ok("console: both kinds, names as they are", find(PN, PP_CONSOLE) && (o = find("SLUS_212.43 mine.cht", PP_CONSOLE)) && !strcmp(o->stored, o->name));
	ok("downloaded: left out where the player's own has that name", !find(PN, PP_DOWN) && find("01B2FA7F.pnach", PP_DOWN));
	ok("order", S.n == 6 && S.o[0].src == PP_ISO && S.o[1].src == PP_STICK && S.o[2].src == PP_STICK && S.o[3].src == PP_CONSOLE && S.o[5].src == PP_DOWN);
	S.game_path = NULL; pp_scan(&ops, &S);
	ok("no folder beside the game: no such offers", !find("MGS3D2.cht", PP_ISO) && S.n == 5);
	put("t/cheats/SLUS_212.43 x.cht", "\"MGS3 /ID SLUS_212.43\"\n" CT); scan(1);
	ok("the same file on stick and console: once", find("x.cht", PP_STICK) && !find("SLUS_212.43 x.cht", PP_CONSOLE));
	put("t/cheats/SLUS_212.43 x.cht", "\"MGS3 /ID SLUS_212.43\"\nY\n20300000 00000001\n"); scan(1);
	ok("same name, other content: both", find("x.cht", PP_STICK) && find("SLUS_212.43 x.cht", PP_CONSOLE));
	memset(big, 'a', 195); strcpy(big + 195, ".cht"); snprintf(out, sizeof out, "t/hdd/%s", big);	/* 199 long, and 12 more with the serial */
	put(out, "\"M /ID SLUS_212.43\"\n" CT); scan(1);
	ok("a name too long to store is not offered", !find(big, PP_ISO)); unlink(out);

	/* copy */
	scan(1); o = find("x.cht", PP_STICK);
	n = pp_read(o->path, conv, sizeof conv);
	ok("copy: a different file is there: asked, not written", pp_copy(&ops, o, conv, n, 0) == 1 && is("t/cheats/SLUS_212.43 x.cht", "\"MGS3 /ID SLUS_212.43\"\nY\n20300000 00000001\n"));
	no_rename = 1;
	ok("copy: a failure keeps the old file", pp_copy(&ops, o, conv, n, 1) < 0 && is("t/cheats/SLUS_212.43 x.cht", "\"MGS3 /ID SLUS_212.43\"\nY\n20300000 00000001\n"));
	no_rename = 0; fail_nth = 3;		/* copied, the old one aside, then not put in place */
	ok("copy: a late failure puts the old file back", pp_copy(&ops, o, conv, n, 1) < 0 && !fail_nth && is("t/cheats/SLUS_212.43 x.cht", "\"MGS3 /ID SLUS_212.43\"\nY\n20300000 00000001\n"));
	ok("copy: replaced when told to, nothing left behind", !pp_copy(&ops, o, conv, n, 1) && is("t/cheats/SLUS_212.43 x.cht", "\"MGS3 /ID SLUS_212.43\"\n" CT) && access("t/cheats/SLUS_212.43 x.cht.in", F_OK) && access("t/cheats/SLUS_212.43 x.cht.old", F_OK));
	ok("copy: the same file: nothing to do", !pp_copy(&ops, o, conv, n, 0));
	o = find("01B2FA7F.PNACH", PP_STICK); k = pp_read(o->path, conv, sizeof conv); rmdir("t/none");
	ok("copy: a patch goes to my_patches", !pp_copy(&ops, o, conv, k, 0) && is("t/my_patches/01B2FA7F.pnach", PT "// b\n"));

	/* .cht: pick, save, start */
	scan(1); o = find("x.cht", PP_STICK); n = pp_read(o->path, conv, sizeof conv);
	cht_parse(&f, conv, n);
	ok("nothing on: 0", pp_make(o, 0, &f, NULL, 0, conv, n, g.id, out, sizeof out, &why) == 0);
	ok("status: off", pp_status(&g, NULL) == 0);
	f.it[f.n - 1].on = 1;
	k = pp_make(o, 0, &f, NULL, 0, conv, n, g.id, out, sizeof out, &why);
	ok("the second of two with one name", k > 0 && !strcmp(out, "SLUS_212.43 x.cht\n1\tAmmo\n"));
	ok("saved, and a start applies it", !pp_commit(&ops, &g, o->stored, out, k) && cht_build_launch_file(&g) == 1 && is(CB_OUT, "\"Prism /ID SLUS_212.43\"\n20300004 00000064\n"));
	ok("status: 1 on, and which file", pp_status(&g, name) == 1 && !strcmp(name, "SLUS_212.43 x.cht"));
	for (i = 0; i < f.n; i++) f.it[i].on = 1;
	ok("one the engine cannot run is never saved as on", pp_make(o, 0, &f, NULL, 0, conv, n, g.id, out, sizeof out, &why) > 0 && !strstr(out, "Bad"));
	unlink("t/cheats/SLUS_212.43 x.cht");
	ok("status: its file is gone", pp_status(&g, NULL) == -1);

	/* .pnach */
	o = find(PN, PP_CONSOLE); n = pp_read(o->path, conv, sizeof conv);
	k = pn_convert(conv, n, big, sizeof big, &info); cht_parse(&f, big, k);
	for (i = 0; i < f.n; i++) f.it[i].on = 1;
	ok(".pnach without the program: refused, with the reason", pp_make(o, S.crc, &f, NULL, 0, conv, n, g.id, out, sizeof out, &why) == -1 && why == CA_NOWAIT);
	k = pp_make(o, S.crc, &f, elf, sizeof elf, conv, n, g.id, out, sizeof out, &why);
	ok(".pnach: checksum and wait words", k > 0 && strstr(out, PN "\n@crc 01B2FA7F\n@wait ") == out && strstr(out, "0\tWidescreen 16:9\n"));
	ok(".pnach: saved, and a start applies it", !pp_commit(&ops, &g, o->stored, out, k) && cht_build_launch_file(&g) == 1 && pp_status(&g, name) == 2 && !strcmp(name, PN));
	ok(".pnach: only a downloaded copy left still counts", !unlink("t/my_patches/" PN) && pp_status(&g, NULL) == 2);
	no_rename = 1; f.it[0].on = 0;
	ok("a save that fails: nothing applies", pp_commit(&ops, &g, o->stored, out, k) < 0 && cht_build_launch_file(&g) <= 0 && pp_status(&g, NULL) == 0);
	no_rename = 0; fail_nth = 2;
	ok("the setting fails after the picks: they go too", pp_commit(&ops, &g, "another.cht", out, k) < 0 && !fail_nth && access("t/patch_picks/SLUS_212.43.txt", F_OK));
	pp_commit(&ops, &g, o->stored, out, k); put("t/patch_picks/SLUS_212.43.txt", "SLUS-21243_01B2FA7G.pnach\n0\tW\n");
	ok("status: picks for another file are not on", pp_status(&g, NULL) == 0);
	ok("all off: setting and picks gone", !pp_commit(&ops, &g, o->stored, out, k) && !pp_commit(&ops, &g, NULL, NULL, 0) && !gs_game_get(&g, "cheat", name, sizeof name) && access("t/patch_picks/SLUS_212.43.txt", F_OK) && pp_status(&g, NULL) == 0);

	/* 0.99 test 9: a cheat file fetched from the player's address has a folder of its own, and a file whose entries are on is told */
	ok("no picks anywhere: no file is in use", !pp_in_use(&ops, "SLUS_212.43.cht") && !pp_in_use(&ops, PN));
	mkdir("t/" PP_GOT_CHEATS, 0755); put("t/" PP_GOT_CHEATS "/SLUS_212.43.cht", CT);
	scan(1); o = find("SLUS_212.43.cht", PP_DOWN);
	ok("a fetched cheat file is offered as downloaded", o && !o->pnach && !strcmp(o->stored, "SLUS_212.43.cht") && !strcmp(o->path, "t/" PP_GOT_CHEATS "/SLUS_212.43.cht") && !find("SLUS_212.43.cht", PP_CONSOLE));
	n = pp_read(o->path, conv, sizeof conv);
	ok("picked where it is: nothing goes into the player's own folder", !pp_copy(&ops, o, conv, n, 0) && access("t/cheats/SLUS_212.43.cht", F_OK));
	cht_parse(&f, conv, n); for (i = 0; i < f.n; i++) f.it[i].on = 0;
	f.it[0].on = 1; k = pp_make(o, 0, &f, NULL, 0, conv, n, g.id, out, sizeof out, &why);
	ok("its picks", k > 0 && !strcmp(out, "SLUS_212.43.cht\n0\tAmmo\n"));
	ok("saved, and a start applies it from that folder", !pp_commit(&ops, &g, o->stored, out, k) && cht_build_launch_file(&g) == 1 && is(CB_OUT, "\"Prism /ID SLUS_212.43\"\n20300000 00000063\n") && pp_status(&g, name) == 1 && !strcmp(name, "SLUS_212.43.cht"));
	ok("in use: that name, and no other", pp_in_use(&ops, "SLUS_212.43.cht") && !pp_in_use(&ops, "SLUS_212.44.cht") && !pp_in_use(&ops, "SLUS_212.43.ch") && !pp_in_use(&ops, "SLUS_212.43.cht2") && !pp_in_use(&ops, PN));
	put("t/patch_picks/another game.txt", PN "\n@crc 01B2FA7F\n@wait 00100000 00000000\n0\tWidescreen 16:9\n");
	ok("in use: the picks of a game that is not listed now count too", pp_in_use(&ops, PN));
	put("t/patch_picks/another game.txt", PN "\n@crc 01B2FA7F\n@wait 00100000 00000000\n");
	ok("picks with nothing on do not hold a file", !pp_in_use(&ops, PN));
	unlink("t/patch_picks/another game.txt");
	put("t/cheats/SLUS_212.43.cht", "Ammo\n20300000 00000001\n");
	ok("the player's own file of that name is the one a start reads", cht_build_launch_file(&g) == 1 && is(CB_OUT, "\"Prism /ID SLUS_212.43\"\n20300000 00000001\n"));
	scan(1);
	ok("and the one offered: the fetched one is left out", find("SLUS_212.43.cht", PP_CONSOLE) && !find("SLUS_212.43.cht", PP_DOWN));
	unlink("t/cheats/SLUS_212.43.cht"); unlink("t/" PP_GOT_CHEATS "/SLUS_212.43.cht");
	ok("status: both gone", pp_status(&g, NULL) == -1 && !pp_commit(&ops, &g, NULL, NULL, 0) && !pp_in_use(&ops, "SLUS_212.43.cht"));
	scan(1); o = find(PN, PP_DOWN);

	/* limits */
	k = sprintf(big, "Big\n"); for (i = 0; i < 1025; i++) k += sprintf(big + k, "%08X 00000001\n", 0x400000 + i);
	cht_parse(&f, big, k); f.it[0].on = 1; o->pnach = 0; strcpy(o->stored, "SLUS_212.43 b.cht");
	ok("too many lines is said at the pick", pp_make(o, 0, &f, NULL, 0, big, k, g.id, out, sizeof out, &why) == -1 && why == CA_TOOBIG);
	for (i = 0; i < 70; i++) { snprintf(t, sizeof t, "t/cheats/SLUS_212.43 n%02d.cht", i); put(t, CT); }
	scan(1);
	ok("more files than fit: said", S.n == PP_OFFERS && S.more);
	pp_status_text(2, t, sizeof t); k = !strcmp(t, "2 on"); pp_status_text(0, t, sizeof t); k += !strcmp(t, "Off"); pp_status_text(-1, t, sizeof t);
	ok("words", k == 2 && !strcmp(t, "File is gone"));
	printf("\n%d checks, %d failed\n", checks, fails);
	return fails;
}
