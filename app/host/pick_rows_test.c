/* 0.99 test 9: the two rows on a game's "Patches and cheats" list that ask the player's own addresses (patchpick.c under
 * PRISM_FILE_FETCH). The harness is pick_screen_test.c's; the fetch itself is filesrc_screen_test.sh's and is a stand-in here.
 * Exit code = failures. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include "patchpick.h"
#include "patchpick_core.h"
#include "filesrc.h"
#include "patchimg.h"
#include "patchui.h"
#include "cht_build.h"
#include "gamesetio.h"
#include "dirlist.h"
#include "check.h"
#include "gfx.h"
#include "pad.h"
#include "screens.h"

game_t games[N_PLAT][MAX_GAMES];
int n_games[N_PLAT];
int gfx_dead;
unsigned frame;
check_t chk;
static int checks, fails, exact = 1, img_fail, img_opens;
static void ok(const char *w, int g) { checks++; if (!g) fails++; printf("%s %s\n", g ? "PASS" : "FAIL", w); }
int model_family(int c) { (void)c; return 3; }
int ne_prism_exact(void) { return exact; }
void ui_draw(void) {}
void gfx_present(void) {}
static char said[200];
void ui_say(const char *s) { snprintf(said, sizeof said, "%s", s); }
static int c_unlink(const char *p) { return access(p, F_OK) ? 0 : unlink(p); }
static int c_mkdir(const char *p) { return access(p, F_OK) ? mkdir(p, 0755) : 0; }
static int c_rename(const char *a, const char *b) { return access(b, F_OK) ? rename(a, b) : -1; }
const gs_ops gs_console = { c_mkdir, c_unlink, c_rename, NULL };
void gs_game_key(const game_t *g, char *o, int n) { gs_key(g->id, g->name, 0, o, n); }
int gs_game_get(const game_t *g, const char *k, char *o, int n) { char key[GS_KEY_MAX]; gs_game_key(g, key, sizeof key); return gs_get_one("t/games", key, g->name, k, o, n); }
int gs_game_set(const game_t *g, const char *k, const char *v) { char key[GS_KEY_MAX]; gs_game_key(g, key, sizeof key); return gs_set_one(&gs_console, "t/games", key, g->name, k, v); }
int dir_list(const char *dir, dl_ent **out)
{
	DIR *d = opendir(dir); struct dirent *e; struct stat st; char p[600]; dl_ent *v = calloc(200, sizeof *v); int n = 0;
	*out = v;
	if (!d) return -1;
	while ((e = readdir(d)) && n < 200) { snprintf(p, sizeof p, "%s/%s", dir, e->d_name); stat(p, &st); strcpy(v[n].name, e->d_name); v[n].dir = S_ISDIR(st.st_mode); v[n++].size = (u64)st.st_size; }
	closedir(d);
	return n;
}

/* ---- a disc: volume at sector 16, root at 20, the program (5000 bytes) at 30 ---- */
static unsigned char iso[40 * 2048];
#define ELF (iso + 30 * 2048)
static void w32(unsigned char *p, unsigned v) { int i; for (i = 0; i < 4; i++) p[i] = (unsigned char)(v >> 8 * i); }
static unsigned mk_iso(void)
{
	unsigned char *r = iso + 20 * 2048, *v = iso + 16 * 2048; unsigned c = 0; int i;
	v[0] = 1; memcpy(v + 1, "CD001", 5); w32(v + 158, 20); w32(v + 166, 2048);
	r[0] = 50; w32(r + 2, 30); w32(r + 10, 5000); r[32] = 13; memcpy(r + 33, "SLUS_212.43;1", 13);
	memcpy(ELF, "\177ELF\1\1", 6); w32(ELF + 24, 0x100000); w32(ELF + 28, 52); ELF[44] = 1;
	w32(ELF + 52, 1); w32(ELF + 56, 1024); w32(ELF + 60, 0x100000); w32(ELF + 68, 3976);
	for (i = 0; i < 3976; i += 4) w32(ELF + 1024 + i, 0x24020000u + (unsigned)i * 7);
	w32(ELF + 1024 + 3900, 0x27BDFFF0); w32(ELF + 1024 + 3936, 0x03E00008); w32(ELF + 1024 + 3940, 0x27BD0010);
	for (i = 0; i < 5000; i += 4) c ^= ELF[i] | ELF[i+1] << 8 | ELF[i+2] << 16 | (unsigned)ELF[i+3] << 24;
	return c;
}
int img_open(img_t *m, const game_t *g) { (void)m; (void)g; img_opens++; return img_fail; }
void img_close(img_t *m) { (void)m; }
int img_rd(void *ctx, unsigned long long off, unsigned char *b, unsigned n) { (void)ctx; if (off + n > sizeof iso) return -1; memcpy(b, iso + off, n); return 0; }

/* ---- the screen and the buttons ---- */
typedef struct { unsigned key; const char *see, *not; } step;
static const step *st_; static int drawn; static char scr[30000], flat[30000]; static const char *test_;
int cardpop_top(int sel, int top, int n) { (void)n; return sel < top ? sel : sel >= top + CARDPOP_ROWS ? sel - CARDPOP_ROWS + 1 : top; }
void cardpop_draw(const cardpop_row *r, int n, int sel, int top, const char *title, const char *sub, const char *hint)
{
	int i, j = 0, k = snprintf(scr, sizeof scr, "%s|%s|%s|", title, sub, hint);
	(void)top;
	for (i = 0; i < n; i++) k += snprintf(scr + k, sizeof scr - (size_t)k, "%s%s%s=%s|", i == sel ? ">" : "", r[i].grey ? "#" : "", r[i].name, r[i].info);
	for (i = 0; i < n; i++) j += snprintf(flat + j, sizeof flat - (size_t)j, "%s ", r[i].name);	/* a message, unwrapped */
	drawn = strcmp(hint, "Please wait") != 0;
}
unsigned pad_buttons(void)
{
	unsigned k;
	static int held;
	static unsigned last;
	if (held) return --held ? last : 0;	/* a press lasts some frames, then it is let go */
	if (!drawn) return 0;
	drawn = 0;
	if (!st_->key) { printf("FAIL %s: still a screen after the last button: %s\n", test_, scr); fails++; gfx_dead = 1; return 0; }
	checks++;
	if ((!strstr(scr, st_->see) && !strstr(flat, st_->see)) || (st_->not && strstr(scr, st_->not))) { fails++; printf("FAIL %s: wanted [%s] not [%s] on: %s\n", test_, st_->see, st_->not ? st_->not : "", scr); }
	k = st_++->key;
	held = 4;
	last = k;
	return k;
}
static void run(const char *w, const game_t *g, const step *s)
{
	test_ = w; st_ = s; drawn = gfx_dead = 0;
	if (g) patches_pick(g); else patches_browse();
	ok(w, !st_->key && !gfx_dead);
}
#undef CH
#define X PAD_CROSS
#define O PAD_CIRCLE
#define D PAD_DOWN
static void put(const char *p, const char *s) { FILE *f = fopen(p, "wb"); fputs(s, f); fclose(f); }
static int has(const char *p, const char *s) { static char b[70000]; int n = pp_read(p, b, sizeof b - 1); if (n < 0) return 0; b[n] = 0; return strstr(b, s) != NULL; }
#define PICKS "t/patch_picks/SLUS_212.43.txt"
#define CH "\"M /ID SLUS_212.43\"\nAmmo\n20300000 00000063\nBad\n80300000 00000001\nLife\n20300004 00000064\n"

/* the fetch, stood in: which addresses are set, which files are there, and what was asked */
static int can[FS_KINDS], hasf[FS_KINDS], asked_n, asked_kind = -1; static const game_t *asked_g;
int files_can_search(int kind) { return can[kind]; }
int files_has(const game_t *g, int kind) { (void)g; return hasf[kind]; }
void files_search(const game_t *g, int kind) { asked_g = g; asked_kind = kind; asked_n++; }

int main(void)
{
	game_t *p = games[P_PS2], *g = &p[0], *net = &p[1];

	setvbuf(stdout, NULL, _IONBF, 0);
	mk_iso();
	strcpy(g->shown, "MGS3 disc 2"); strcpy(g->id, "SLUS_212.43"); strcpy(g->name, "MGS3D2.ISO"); strcpy(g->path, "t/hdd/MGS3D2.ISO"); g->where = 2;
	strcpy(net->shown, "On a server"); strcpy(net->id, "SLUS_212.43"); strcpy(net->name, "N.ISO"); strcpy(net->path, "/net0/PS2ISO/N.ISO"); net->where = WHERE_NET;
	n_games[P_PS2] = 2;

	run("no address set, no file: the old message, no row", g, (step[]){ { O, "No file for SLUS_212.43", "Search for" }, {0} });
	can[FS_CHEAT] = 1;
	run("a cheat address only: one row, and X asks for a cheat file", g, (step[]){ { X, "Patches and cheats|MGS3 disc 2|X: choose  " DOT "  Circle: back|>Search for a cheat file=Your address|", "patch file" }, { O, ">Search for a cheat file=Your address|", NULL }, {0} });
	ok("asked once, for this game, a cheat file", asked_n == 1 && asked_g == g && asked_kind == FS_CHEAT);
	can[FS_PATCH] = 1; can[FS_CHEAT] = 0; asked_n = 0;
	run("a patch address only: one row, and X asks for a patch file", g, (step[]){ { X, ">Search for a patch file=Your address|", "cheat file" }, { O, "", NULL }, {0} });
	ok("asked once, a patch file", asked_n == 1 && asked_g == g && asked_kind == FS_PATCH);
	can[FS_CHEAT] = 1; asked_n = 0;
	run("both: the patch row, then the cheat row", g, (step[]){ { D, ">Search for a patch file=Your address|Search for a cheat file=Your address|", NULL }, { X, ">Search for a cheat file=Your address|", NULL }, { O, "", NULL }, {0} });
	ok("the second row asks for a cheat file", asked_n == 1 && asked_kind == FS_CHEAT);
	asked_n = 0;
	run("both: X on the first", g, (step[]){ { X, ">Search for a patch file", NULL }, { O, "", NULL }, {0} });
	ok("the first row asks for a patch file", asked_n == 1 && asked_kind == FS_PATCH);
	hasf[FS_PATCH] = hasf[FS_CHEAT] = 1;
	run("a fetched file is there: the rows say again", g, (step[]){ { O, ">Fetch the patch file again=Your address|Fetch the cheat file again=Your address|", "Search for" }, {0} });
	hasf[FS_PATCH] = hasf[FS_CHEAT] = 0; asked_n = 0;
	run("a game on a server: no patch row, its program cannot be read", net, (step[]){ { X, ">Search for a cheat file=Your address|", "patch file" }, { O, "", NULL }, {0} });
	ok("asked for the server's game, a cheat file", asked_n == 1 && asked_g == net && asked_kind == FS_CHEAT && !img_opens);

	/* with files and with something on: the rows come last, and every row still does its own thing */
	put("t/usb000/PRISM_CHEATS/x.cht", CH); asked_n = 0;
	run("a file and the rows: the file's entries open as before", g, (step[]){ { X, ">x.cht=USB drive|Search for a patch file=Your address|Search for a cheat file=Your address|", NULL }, { D, ">Ammo=Off|#Bad=Cannot run here|Life=Off|", NULL }, { D, "", NULL }, { X, ">Life=Off", NULL },
		{ O, ">Life=On", NULL }, { O, "1 on. Used from", NULL }, { O, "Turn everything off=1 on|x.cht=USB drive: 1 on|Search for a patch file=Your address|Search for a cheat file=Your address|", NULL }, {0} });
	ok("picked and saved, nothing asked", has(PICKS, "0\tLife") && !asked_n);
	run("with the off row first: the third row is still the patch row", g, (step[]){ { D, ">Turn everything off", NULL }, { D, ">x.cht", NULL }, { X, ">Search for a patch file", NULL }, { D, ">Search for a patch file", NULL }, { X, ">Search for a cheat file", NULL }, { O, "", NULL }, {0} });
	ok("asked twice: a patch file, then a cheat file; the picks are as they were", asked_n == 2 && asked_kind == FS_CHEAT && has(PICKS, "0\tLife"));
	asked_n = 0;
	run("the file's row is still the file", g, (step[]){ { D, "", NULL }, { X, ">x.cht=USB drive: 1 on", NULL }, { O, "Ammo=Off|#Bad=Cannot run here|Life=On|", NULL }, { O, "", NULL }, {0} });
	run("the off row is still the off row", g, (step[]){ { X, ">Turn everything off=1 on", NULL }, { O, "Everything is off", NULL }, { O, ">x.cht=USB drive|Search for a patch file=Your address|", "Turn everything" }, {0} });
	ok("off, nothing asked", access(PICKS, F_OK) && !asked_n);
	can[FS_PATCH] = can[FS_CHEAT] = 0;
	run("no address: the list is the files only", g, (step[]){ { O, ">x.cht=USB drive|", "Search for" }, {0} });
	printf("\n%d checks, %d failed\n", checks, fails);
	return fails;
}
