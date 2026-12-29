/* patchpick.c + patchui.c on the PC, driven by button presses: each step says what must be on the screen when the button is pressed.
 * The disc image is a small ISO in memory; the files are real ones under t/. Exit code = failures. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include "patchpick.h"
#include "patchpick_core.h"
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

int main(void)
{
	game_t *p = games[P_PS2], *g = &p[1];
	unsigned crc = mk_iso();
	char pn[64], path[200];
	int i;

	setvbuf(stdout, NULL, _IONBF, 0);
	run("no games at all", NULL, (step[]){ {0} });
	ok("no games: said", strstr(said, "No PS2 games") != NULL);
	strcpy(p[0].shown, "Disc in the drive"); p[0].kind = 4; p[0].where = WHERE_DISC;
	strcpy(g->shown, "MGS3 disc 2"); strcpy(g->id, "SLUS_212.43"); strcpy(g->name, "MGS3D2.ISO"); strcpy(g->path, "t/hdd/MGS3D2.ISO"); g->where = 2;
	strcpy(p[2].shown, "No serial"); strcpy(p[2].name, "a.iso"); strcpy(p[2].path, "t/hdd/a.iso"); p[2].where = 2;
	n_games[P_PS2] = 3;

	run("list: only games whose start reads the file; nothing found; no image read", NULL, (step[]){
		{ X, ">MGS3 disc 2=Off|No serial=Off|", "Disc in" }, { O, "No file for", NULL }, { D, "Choose a game", NULL }, { X, ">No serial", NULL }, { O, "serial is not known", NULL }, { O, ">No serial", NULL }, {0} });
	ok("the image was not opened", !img_opens);

	put("t/usb000/PRISM_CHEATS/x.cht", CH);
	run("a cheat from a stick", g, (step[]){ { X, ">x.cht=USB drive|", NULL }, { D, ">Ammo=Off|#Bad=Cannot run here|Life=Off|", NULL }, { X, ">#Bad", NULL }, { D, ">#Bad=Cannot run here", NULL }, { X, ">Life=Off", NULL },
		{ O, ">Life=On", NULL }, { O, "1 on. Used from", NULL }, { O, "Turn everything off=1 on|x.cht=USB drive: 1 on|", NULL }, {0} });
	ok("copied, saved, applied", has("t/cheats/SLUS_212.43 x.cht", CH) && has(PICKS, "0\tLife") && cht_build_launch_file(g) == 1 && has(CB_OUT, "20300004 00000064") && !has(CB_OUT, "20300000") && !img_opens);
	unlink(PICKS ".x"); i = has(PICKS, "Life");
	run("look and leave: nothing changes", g, (step[]){ { D, "Turn everything off", NULL }, { X, ">x.cht", NULL }, { O, "Ammo=Off|#Bad=Cannot run here|Life=On|", NULL }, { O, "x.cht=USB drive: 1 on", NULL }, {0} });
	ok("still the same", i && has(PICKS, "0\tLife"));

	run("only a greyed entry pressed: nothing to save", g, (step[]){ { D, "Turn everything off", NULL }, { X, ">x.cht", NULL }, { D, ">Ammo", NULL }, { X, ">#Bad", NULL }, { O, ">#Bad", NULL }, { O, "Turn everything off", NULL }, {0} });

	put("t/usb000/PRISM_CHEATS/x.cht", CH "New\n20300008 00000001\n");
	run("the stick's file changed: Circle at the question keeps everything", g, (step[]){ { D, "x.cht=USB drive|SLUS_212.43 x.cht=On the console: 1 on|", NULL }, { X, ">x.cht", NULL }, { D, ">Ammo=Off", NULL }, { D, "", NULL }, { D, "", NULL },
		{ X, ">New=Off", NULL }, { O, ">New=On", NULL }, { O, "Replace the file", NULL }, { O, "New=Off", NULL }, { O, "Turn everything", NULL }, {0} });
	ok("kept", !has("t/cheats/SLUS_212.43 x.cht", "New") && has(PICKS, "0\tLife") && !has(PICKS, "New"));
	run("and X replaces it", g, (step[]){ { D, "", NULL }, { X, ">x.cht", NULL }, { X, ">Ammo=Off", NULL }, { O, ">Ammo=On", NULL }, { X, "Replace the file", NULL }, { O, "2 on.", NULL }, { O, "x.cht=USB drive: 2 on|", "On the console" }, {0} });
	ok("replaced", has("t/cheats/SLUS_212.43 x.cht", "New") && has(PICKS, "Ammo"));
	run("everything off", g, (step[]){ { X, ">Turn everything off=2 on", NULL }, { O, "Everything is off", NULL }, { O, "x.cht=USB drive|", "Turn everything" }, {0} });
	ok("gone", access(PICKS, F_OK) && cht_build_launch_file(g) == 0);
	unlink("t/usb000/PRISM_CHEATS/x.cht"); unlink("t/cheats/SLUS_212.43 x.cht");

	put("t/usb000/PRISM_PATCHES/SLUS-21243_11111111.pnach", "[W]\npatch=1,EE,20300000,extended,00000001\n");
	run("a patch for another version", g, (step[]){ { O, "The patch file here is for another version of this game. This one is ", NULL }, {0} });
	snprintf(pn, sizeof pn, "SLUS-21243_%08X.pnach", crc); snprintf(path, sizeof path, "t/usb000/PRISM_PATCHES/%s", pn);
	put(path, "[Widescreen 16:9]\ngsaspectratio=16:9\npatch=1,EE,20300000,extended,3F400000\n[Sound]\npatch=1,IOP,20300000,extended,00000001\n");
	run("a patch: the program is read, wait words saved", g, (step[]){ { X, pn, "11111111" }, { X, ">Widescreen 16:9=Widescreen: Off|#Sound=Cannot run here|", NULL }, { O, "Widescreen: On", NULL }, { O, "1 on. ", NULL }, { O, "Turn everything", NULL }, {0} });
	ok("saved and applied", has(PICKS, "@wait ") && has(PICKS, "@crc ") && cht_build_launch_file(g) == 1 && has(CB_OUT, "20300000 3F400000") && has(CB_OUT, "@wait "));
	exact = 0;
	run("another emulator in flash: never said to be used", g, (step[]){ { D, "", NULL }, { X, "", NULL }, { X, "Widescreen: On", NULL }, { O, "Widescreen: Off", NULL }, { O, "Everything is off", NULL }, { X, "", NULL }, { X, "", NULL }, { O, "Widescreen: On", NULL }, { O, "They need this Prism's PS2 netemu: Settings, PS2 netemu. The picture must fill a 16:9 screen.", "Used from" }, { O, "", NULL }, {0} });
	img_fail = -1; exact = 1;
	snprintf(path, sizeof path, "t/my_patches/%s", pn); unlink(path); unlink(PICKS); unlink("t/games/SLUS_212.43.txt");
	run("an image that cannot be read", g, (step[]){ { O, "Could not read this game'", NULL }, {0} });
	ok("messages end: nothing cut", strlen(scr) > 0);
	img_fail = 0; g->where = WHERE_NET;
	run("a server game: a patch cannot be checked", g, (step[]){ { O, "A .pnach file", NULL }, {0} });
	printf("\n%d checks, %d failed\n", checks, fails);
	return fails;
}
