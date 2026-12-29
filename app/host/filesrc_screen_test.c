/* filesrc.c on the PC, driven by buttons, with a stand-in site (the harness is cfgsrc_screen_test.c's). Exit code = failures. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/stat.h>
#include "filesrc.h"
#include "typebox.h"
#include "patchui.h"
#include "patchpick.h"
#include "patchpick_core.h"
#include "gamesetio.h"
#include "check.h"
#include "gfx.h"
#include "pad.h"
#include "screens.h"
#include "net.h"
game_t games[N_PLAT][MAX_GAMES]; int n_games[N_PLAT], gfx_dead; unsigned frame; check_t chk;
static int checks, fails, st_answer = 200, asked, blen; static const char *banswer; static char ahost[100], apath[400]; static u64 date, judged;
static void ok(const char *w, int g) { checks++; if (!g) fails++; printf("%s %s\n", g ? "PASS" : "FAIL", w); }
int model_family(int c) { (void)c; return 3; }
int cfg_apply_on(void) { return 1; }
void ui_draw(void) {}
void gfx_present(void) {}
static int gone_net;
int net_online(char *w, int n) { snprintf(w, (size_t)n, "This PS3 is not connected."); return !gone_net; }
static int lim, lim_ok = 1;
void https_limit(int s) { lim = s; }
u64 net_time(const char *h) { (void)h; lim_ok &= lim > 0 && lim <= 40; return date; }
void https_time(u64 t) { judged = t; }
void https_end(void) {}
const char *https_err(int r) { (void)r; return "the secure connection failed"; }
static int (*site)(const char *path);	/* a site with an answer per file; NULL = st_answer */
static int slow, stop_at, lim_max; static long clk; static char order[4000];
time_t time(time_t *t) { if (t) *t = 1800000000 + clk; return 1800000000 + clk; }
int https_req(const char *h, const char *p, int head, u8 *b, u32 cap, u32 *len) { (void)head; lim_ok &= lim > 0 && lim <= 40; asked++; if (site) st_answer = site(p); clk += slow; if (lim > lim_max) lim_max = lim; strncat(order, strstr(p, "SL"), 10); strcat(order, " "); strcpy(ahost, h); strcpy(apath, p); *len = 0; if (st_answer == 200) { if ((u32)blen > cap) return -5; memcpy(b, banswer, (size_t)blen); *len = (u32)blen; } return st_answer; }
static int c_unlink(const char *p) { return access(p, F_OK) ? 0 : unlink(p); }
static int c_mkdir(const char *p) { return access(p, F_OK) ? mkdir(p, 0755) : 0; }
static int c_rename(const char *a, const char *b) { return access(b, F_OK) ? rename(a, b) : -1; }
const gs_ops gs_console = { c_mkdir, c_unlink, c_rename, NULL };
/* the games' settings: one value a game, as the test sets one key only */
static char setv[MAX_GAMES][GS_VMAX]; static int set_fails;
int gs_game_get(const game_t *g, const char *k, char *out, int n) { int i = (int)(g - games[P_PS2]); if (strcmp(k, FS_KEY_PATCH) || !setv[i][0]) return 0; snprintf(out, (size_t)n, "%s", setv[i]); return 1; }
int gs_game_set(const game_t *g, const char *k, const char *v) { int i = (int)(g - games[P_PS2]); if (strcmp(k, FS_KEY_PATCH) || set_fails) return -1; snprintf(setv[i], sizeof setv[i], "%s", v ? v : ""); return 0; }
/* the game's program: its checksum by the game, or it cannot be read */
static int crc_calls, crc_dead;
int patches_game_crc(const game_t *g, unsigned *crc) { crc_calls++; *crc = !strcmp(g->id, "SLUS_212.43") ? 0x01B2FA7F : 0x00000A0B; return crc_dead || g->where == WHERE_NET ? -10 : 0; }
/* entries of a file with this name are on for a game */
static const char *used_name;
int patches_file_in_use(const char *file) { return used_name && !strcmp(file, used_name); }
int tb_fit(int f, const char *s, int room) { int n = (int)strlen(s); (void)f; return n < room / 10 ? n : room / 10; }
/* the keyboard's answer */
static const char *typed; static char shown_[300], tb_title[100]; static const char KEEP[] = "(the text as the keyboard opened)";
int tb_run(char *s, int size, const char *title, const char *before) { (void)before; snprintf(tb_title, sizeof tb_title, "%s", title); strcpy(shown_, s); if (!typed) return 0; if (typed != KEEP) snprintf(s, (size_t)size, "%s", typed); typed = NULL; return 1; }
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
	drawn = strcmp(hint, "Please wait") && strcmp(hint, "Hold Circle: stop");
}
unsigned pad_buttons(void)
{
	unsigned k;
	static int held;
	static unsigned last;
	if (held && !(stop_at && asked >= stop_at)) return --held ? last : 0;	/* a press lasts some frames, then it is let go */
	if (!drawn && stop_at && asked >= stop_at) { stop_at = 0; return PAD_CIRCLE; }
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

static void run(const char *w, const step *s) { test_ = w; st_ = s; drawn = gfx_dead = 0; files_browse(); ok(w, !st_->key && !gfx_dead); }
static void pick(const char *w, const game_t *g, int kind, const step *s) { test_ = w; st_ = s; drawn = gfx_dead = 0; files_search(g, kind); ok(w, !st_->key && !gfx_dead); }
#undef CH
#define TOP_ "Game files from your addresses"
#define X PAD_CROSS
#define O PAD_CIRCLE
#define D PAD_DOWN
static void put(const char *p, const char *s) { FILE *f = fopen(p, "wb"); fputs(s, f); fclose(f); }
static int rdf(const char *p, char *b, int n) { FILE *f = fopen(p, "rb"); int k; if (!f) return -1; k = (int)fread(b, 1, (size_t)n - 1, f); b[k] = 0; fclose(f); return k; }
#define PFILE "SLUS-21243_01B2FA7F.pnach"
#define GOTP FS_DIR_PATCH "/" PFILE
#define GOTC FS_DIR_CHEAT "/SLUS_212.43.cht"
#define PNACH "gametitle=MGS3\n[Widescreen 16:9]\nauthor=someone\npatch=1,EE,0019A3C0,word,00000001\n"
#define PNACH2 PNACH "[60 FPS]\npatch=1,EE,0019A3C4,word,00000002\n"
#define CHT "Infinite Health\n0019A3C0 00000001\nMoon Jump\n0019A3C4 00000002\n"
#define PAGE "<!DOCTYPE html><html></html>"
#define PP { D, "", NULL }, { X, ">Patch files (.pnach)", NULL }		/* into the patch files' page */
#define CC { D, "", NULL }, { D, "", NULL }, { X, ">Cheat files (.cht)", NULL }	/* into the cheat files' page */
#define G1 { D, "", NULL }, { D, "", NULL }, { X, ">MGS3", NULL }		/* the first game of a page */
#define OUT { O, "", NULL }, { O, "", NULL }
static void answer(const char *s) { banswer = s; blen = (int)strlen(s); }
/* SLUS_212.43 and SLUS_000.01 have a file, .02 a web page, .03 a file with nothing usable in it, the rest none */
static const char *good;
static int site_mixed(const char *p) { int w = strstr(p, "00002") || strstr(p, "000.02"), e = strstr(p, "00003") || strstr(p, "000.03"); answer(w ? PAGE : e ? "gametitle=x\n" : good); return w || e || strstr(p, "21243") || strstr(p, "212.43") || strstr(p, "00001") || strstr(p, "000.01") ? 200 : 404; }
int main(void)
{
	game_t *g = games[P_PS2]; char b[3000]; int i, kind;
	setvbuf(stdout, NULL, _IONBF, 0);
	strcpy(g[0].shown, "MGS3"); strcpy(g[0].id, "SLUS_212.43"); strcpy(g[0].path, "t/iso/MGS3D2.ISO"); g[0].where = 2;
	strcpy(g[1].shown, "No serial"); g[1].where = 3; g[2].kind = 4; g[2].where = WHERE_DISC; strcpy(g[2].shown, "Drive");
	strcpy(g[3].shown, "On a server"); strcpy(g[3].id, "SLUS_000.09"); g[3].where = WHERE_NET; n_games[P_PS2] = 4;
	ok("the folders are the pick screen's downloaded ones, not the player's own", !strcmp(FS_DIR_PATCH, "t/patches") && !strcmp(FS_DIR_CHEAT, "t/" PP_GOT_CHEATS) && strcmp(PP_GOT_CHEATS, "cheats") && strcmp(PP_GOT_CHEATS, "my_patches"));

	run("the first page: three kinds, none set", (step[]){ { O, TOP_ "|You type each address. Prism names no site.|X: choose  " DOT "  Circle: back|>Config files (.CONFIG)=Not set|Patch files (.pnach)=Not set|Cheat files (.cht)=Not set|", NULL }, {0} });
	ok("nothing set: the row says so, and no search is offered", !files_row_text(b, sizeof b) && !strcmp(b, "None set") && !files_can_search(FS_PATCH) && !files_can_search(FS_CHEAT));
	run("patches: no address, nothing is asked; a server's game is not listed", (step[]){ PP, { D, "PS2 patch files|From an address of your own|X: choose  " DOT "  Circle: back|>Your address=Not set|Fetch for all my games=|MGS3=None|No serial=None|", "On a server" }, { X, ">Fetch for all", NULL }, { O, "Set your address first", NULL }, { D, "", NULL }, { X, ">MGS3", NULL }, { O, "Set your address first", NULL }, OUT, {0} });
	run("cheats: a server's game is listed", (step[]){ CC, { O, "PS2 cheat files|From an address of your own|X: choose  " DOT "  Circle: back|>Your address=Not set|Fetch for all my games=|MGS3=None|No serial=None|On a server=None|", "Drive" }, { O, "", NULL }, {0} });
	ok("not asked, the game not read", !asked && !crc_calls);
	typed = "http://a.com"; run("a bad address: why, and the keyboard again", (step[]){ PP, { X, "Not set", NULL }, { O, "Prism only uses https. Type the address without http://", NULL }, { O, "Not set", NULL }, { O, "", NULL }, {0} });
	ok("not saved; the keyboard had the text and said what for", access(FS_ADDR_PATCH, F_OK) && !strcmp(shown_, "http://a.com") && !strcmp(tb_title, "Your address for .pnach patch files"));
	typed = "Patches.example.com/P?key=SECRET&f="; run("patches: typed", (step[]){ PP, { X, "Not set", NULL }, { O, "Your address=patches.example.com|", NULL }, { O, "Patch files (.pnach)=patches.example.com|Cheat files (.cht)=Not set|", NULL }, {0} });
	ok("one line in its own file", rdf(FS_ADDR_PATCH, b, sizeof b) > 0 && strstr(b, "\nhttps://Patches.example.com/P?key=SECRET&f=\n") && strstr(b, "patch files") && access(FS_ADDR_CHEAT, F_OK) && access(CS_FILE, F_OK));
	typed = "cheats.example.com/c"; run("cheats: typed", (step[]){ CC, { X, "Not set", NULL }, { O, "Your address=cheats.example.com|", NULL }, { O, "Cheat files (.cht)=cheats.example.com|", NULL }, {0} });
	ok("its own file; the keyboard said what for", rdf(FS_ADDR_CHEAT, b, sizeof b) > 0 && strstr(b, "\nhttps://cheats.example.com/c\n") && strstr(b, "cheat files") && !strcmp(tb_title, "Your address for .cht cheat files"));
	ok("two of three set; both searches are offered", files_row_text(b, sizeof b) && !strcmp(b, "2 of 3 set") && files_can_search(FS_PATCH) && files_can_search(FS_CHEAT));

	typed = NULL; run("an address that is set opens the keyboard as itself", (step[]){ PP, { X, "patches.example.com", NULL }, { O, "Your address=patches.example.com|", NULL }, { O, "", NULL }, {0} });
	ok("its own text, not the other kind's; Circle changes nothing", !strcmp(shown_, "Patches.example.com/P?key=SECRET&f=") && rdf(FS_ADDR_PATCH, b, sizeof b) > 0 && strstr(b, "\nhttps://Patches.example.com/P?key=SECRET&f=\n"));
	answer(PNACH); date = 1700000000;
	run("a patch file: site and file in two rows; Circle asks nothing", (step[]){ PP, G1, { O, "Ask this address?|MGS3|X: fetch  " DOT "  Circle: back|>patches.example.com=|" PFILE "=/P?key=SECRET&f=|", NULL }, { O, ">MGS3=None", NULL }, { O, "", NULL }, {0} });
	ok("nothing went out; the game was read for the name", !asked && crc_calls == 1);
	run("a patch file fetched", (step[]){ PP, G1, { X, "Ask this address", NULL }, { O, "Saved. Nothing is on yet: switch its entries on under Patches and cheats on the game's page.", NULL }, { O, ">MGS3=Fetched|", NULL }, { O, "", NULL }, {0} });
	ok("one request, kept where the pick screen lists it, judged by the site's date", asked == 1 && !strcmp(ahost, "patches.example.com") && !strcmp(apath, "/P?key=SECRET&f=" PFILE) && rdf(GOTP, b, sizeof b) == (int)strlen(PNACH) && !strcmp(b, PNACH) && judged == 1700000000);
	ok("the game remembers its file; no limit left on", !strcmp(setv[0], PFILE) && files_has(&g[0], FS_PATCH) && !lim);
	ok("the log has the site and the file, not the address", rdf(CP_LOG, b, sizeof b) > 0 && strstr(b, "fetch " PFILE " from patches.example.com: 200, 82 bytes, kept\n") && sizeof PNACH - 1 == 82 && !strstr(b, "SECRET") && !strstr(b, "P?"));
	asked = 0;
	run("the same file again: said, nothing written", (step[]){ PP, G1, { X, ">Fetch it again=|Remove it", NULL }, { X, "Ask this address", NULL }, { O, "The console has this file already.", NULL }, { O, "Fetched", NULL }, { O, "", NULL }, {0} });
	ok("asked once; no half file left", asked == 1 && access(GOTP ".in", F_OK));
	answer(PAGE); date = 0;
	run("again, a web page: the good one stays", (step[]){ PP, G1, { X, "", NULL }, { X, "", NULL }, { O, "not a patch file. Nothing was kept.", NULL }, { O, "Fetched", NULL }, { O, "", NULL }, {0} });
	ok("still the good one; the console's clock without a date", rdf(GOTP, b, sizeof b) == (int)strlen(PNACH) && judged > 1700000000);
	answer(CHT);
	run("a cheat file from the patch address is no patch file", (step[]){ PP, G1, { X, "", NULL }, { X, "", NULL }, { O, "no patch line in it, so there is nothing Prism can use. Nothing was kept.", NULL }, OUT, {0} });
	answer(PNACH2);
	run("a newer file takes the old one's place", (step[]){ PP, G1, { X, "", NULL }, { X, "", NULL }, { O, "Saved. Nothing is on yet", NULL }, OUT, {0} });
	ok("the new bytes, whole", rdf(GOTP, b, sizeof b) == (int)strlen(PNACH2) && !strcmp(b, PNACH2));
	for (i = 0; i < 5; i++)
	{
		static const int code[5] = { 302, 404, -3, -7, 500 }; static const char *const w[5] = { "does not follow", "no patch file for this version of SLUS_212.43", "https certificate was not accepted, or the connection broke off. Prism only uses https.", "The site did not answer in time.", "The site answered 500." };
		st_answer = code[i]; run("another answer", (step[]){ PP, G1, { X, "", NULL }, { X, "", NULL }, { O, w[i], NULL }, { O, "Fetched", NULL }, { O, "", NULL }, {0} });
	}
	st_answer = 200; ok("the file is still there after every one", rdf(GOTP, b, sizeof b) == (int)strlen(PNACH2));
	crc_dead = 1; asked = 0;
	run("the game cannot be read: said, nothing asked", (step[]){ PP, G1, { X, "", NULL }, { O, "Could not read this game's program, so its patch file cannot be asked for.", NULL }, OUT, {0} });
	crc_dead = 0; ok("not asked", !asked);
	gone_net = 1; run("no network: said, nothing asked", (step[]){ PP, G1, { X, "", NULL }, { X, "Ask this address", NULL }, { O, "not connected", NULL }, OUT, {0} }); gone_net = 0; ok("not asked", !asked);
	answer(PNACH); set_fails = 1;
	run("the game's setting cannot be written: not called saved", (step[]){ PP, G1, { X, "", NULL }, { X, "", NULL }, { O, "Could not save the patch file.", "Saved" }, OUT, {0} }); set_fails = 0;
	{
		static char bigp[100000]; struct stat sb;
		memset(bigp, ' ', sizeof bigp); memcpy(bigp, PNACH, sizeof PNACH - 1); bigp[sizeof bigp - 1] = '\n'; banswer = bigp; blen = (int)sizeof bigp;
		run("a file of 100,000 bytes is kept whole", (step[]){ PP, G1, { X, "", NULL }, { X, "", NULL }, { O, "Saved. Nothing is on yet", NULL }, OUT, {0} });
		ok("every byte", !stat(GOTP, &sb) && sb.st_size == (off_t)sizeof bigp);
		run("the same 100,000 bytes again: told as the same", (step[]){ PP, G1, { X, "", NULL }, { X, "", NULL }, { O, "The console has this file already.", NULL }, OUT, {0} });
		used_name = PFILE; answer(PNACH2); asked = 0;
		run("its entries are on for a game: not asked for again", (step[]){ PP, G1, { X, ">Fetch it again", NULL }, { O, "Entries of this file are switched on for a game. Switch them off under Patches and cheats", "Ask this address" }, OUT, {0} });
		run("its entries are on for a game: not removed", (step[]){ PP, G1, { D, "", NULL }, { X, ">Remove it", NULL }, { O, "Entries of this file are switched on for a game.", "removed" }, { O, ">MGS3=Fetched", NULL }, { O, "", NULL }, {0} });
		pick("its entries are on for a game: not asked for from the game's list either", &g[0], FS_PATCH, (step[]){ { O, "Entries of this file are switched on for a game.", NULL }, {0} });
		ok("nothing went out, the file is as it was", !asked && !stat(GOTP, &sb) && sb.st_size == (off_t)sizeof bigp);
		used_name = "SLUS-21243_01B2FA7E.pnach";
		run("another file's entries do not hold this one", (step[]){ PP, G1, { X, "", NULL }, { X, "Ask this address", NULL }, { O, "Saved. Nothing is on yet", NULL }, OUT, {0} });
		used_name = NULL;
	}
	run("removed", (step[]){ PP, G1, { D, "", NULL }, { X, ">Remove it", NULL }, { O, "The fetched patch file is removed.", NULL }, { O, "MGS3=None", NULL }, { O, "", NULL }, {0} });
	ok("gone, and forgotten", access(GOTP, F_OK) && !setv[0][0] && !files_has(&g[0], FS_PATCH));

	answer(CHT); asked = 0; date = 1700000000; i = crc_calls;
	run("a cheat file: site and file; fetched", (step[]){ CC, G1, { X, "Ask this address?|MGS3|X: fetch  " DOT "  Circle: back|>cheats.example.com=|SLUS_212.43.cht=/c/|", NULL }, { O, "Saved. Nothing is on yet", NULL }, { O, ">MGS3=Fetched|", NULL }, { O, "", NULL }, {0} });
	ok("one request; kept in the console's cheat folder; the game was not read", asked == 1 && !strcmp(ahost, "cheats.example.com") && !strcmp(apath, "/c/SLUS_212.43.cht") && rdf(GOTC, b, sizeof b) == (int)strlen(CHT) && !strcmp(b, CHT) && crc_calls == i && files_has(&g[0], FS_CHEAT));
	answer("Infinite Health\n");
	run("a cheat file without a code: refused, the good one stays", (step[]){ CC, G1, { X, ">Fetch it again", NULL }, { X, "", NULL }, { O, "no cheat code in it that Prism can read. Nothing was kept.", NULL }, OUT, {0} });
	answer(PNACH);
	run("a patch file from the cheat address is no cheat file", (step[]){ CC, G1, { X, "", NULL }, { X, "", NULL }, { O, "Nothing was kept.", "Saved" }, OUT, {0} });
	ok("still the good one", rdf(GOTC, b, sizeof b) == (int)strlen(CHT) && !strcmp(b, CHT));
	st_answer = 404; run("no cheat file on the site", (step[]){ CC, G1, { X, "", NULL }, { X, "", NULL }, { O, "The site has no cheat file for SLUS_212.43.", NULL }, OUT, {0} }); st_answer = 200;
	run("removed", (step[]){ CC, G1, { D, "", NULL }, { X, ">Remove it", NULL }, { O, "The fetched cheat file is removed.", NULL }, { O, "MGS3=None", NULL }, { O, "", NULL }, {0} });
	ok("gone", access(GOTC, F_OK));

	/* ---- the row in a game's "Patches and cheats" list ---- */
	answer(PNACH); asked = 0;
	pick("from the game's list: the patch file", &g[0], FS_PATCH, (step[]){ { X, "Ask this address?|MGS3|X: fetch  " DOT "  Circle: back|>patches.example.com=|" PFILE "=", NULL }, { O, "Saved. Nothing is on yet", NULL }, {0} });
	answer(CHT);
	pick("from the game's list: the cheat file", &g[0], FS_CHEAT, (step[]){ { X, ">cheats.example.com=|SLUS_212.43.cht=", NULL }, { O, "Saved. Nothing is on yet", NULL }, {0} });
	pick("from the game's list: a game without a serial", &g[1], FS_CHEAT, (step[]){ { O, "serial is not known", NULL }, {0} });
	ok("two requests, both kept", asked == 2 && !access(GOTP, F_OK) && !access(GOTC, F_OK));
	remove(GOTP); remove(GOTC); setv[0][0] = 0;

	/* ---- "Fetch for all my games", both kinds ---- */
	for (i = 4; i < 8; i++) { snprintf(g[i].id, sizeof g[i].id, "SLUS_000.%02d", i - 3); snprintf(g[i].shown, sizeof g[i].shown, "Game%d", i - 3); g[i].where = 3; }
	strcpy(g[8].id, "SLUS_212.43"); strcpy(g[8].shown, "MGS3 again"); g[8].where = 3; n_games[P_PS2] = 9;
	for (kind = 0; kind < FS_KINDS; kind++)
	{
#define KK { D, "", NULL }, { kind ? D : X, "", NULL }, { X, "", NULL }	/* into this kind's page: for cheats one row further down, then X */
#define ALL { D, "", NULL }, { X, ">Fetch for all my games", NULL }
		const char *host = kind ? "cheats.example.com" : "patches.example.com";
		char want[300];
		good = kind ? CHT : PNACH; site = site_mixed; asked = 0; order[0] = 0; judged = 0; date = 1700000000; remove(CP_LOG);
		snprintf(want, sizeof want, "Ask this site for each game?|%s|X: fetch  " DOT "  Circle: back|>Not fetched yet=5 games|", host);
		if (kind)	/* the cheat page lists the server's game too: six */
			snprintf(want, sizeof want, "Ask this site for each game?|%s|X: fetch  " DOT "  Circle: back|>Not fetched yet=6 games|", host);
		run("all: the site and how many; Circle asks nothing", (step[]){ KK, ALL, { O, want, "All again" }, OUT, {0} });
		ok("nothing went out", !asked);
		run("all: the result", (step[]){ KK, ALL, { X, "Not fetched yet", NULL }, { O, kind ? "Done.|Circle: back|>Saved=2|Not on the site=2|Failed=1|Nothing Prism can use=1|No known serial=1|" : "Done.|Circle: back|>Saved=2|Not on the site=1|Failed=1|Nothing Prism can use=1|No known serial=1|", "Had one" }, { O, kind ? "|MGS3=Fetched|No serial=None|On a server=None|Game1=Fetched|Game2=None|" : "|MGS3=Fetched|No serial=None|Game1=Fetched|Game2=None|", NULL }, { O, "", NULL }, {0} });
		ok("each serial once, in the list's order, judged by the site's date", asked == (kind ? 6 : 5) && !strncmp(order, kind ? "SLUS_212.4 SLUS_000.0 " : "SLUS-21243 SLUS-00001 ", 22) && judged == 1700000000);
		ok("a line for each, with the site", rdf(CP_LOG, b, sizeof b) > 0 && strstr(b, kind ? "fetch SLUS_212.43.cht from cheats.example.com: 200, 62 bytes, kept\n" : "fetch " PFILE " from patches.example.com: 200, 82 bytes, kept\n") && sizeof CHT - 1 == 62 && strstr(b, ": 200, 28 bytes, refused\n") && strstr(b, ": 200, 12 bytes, nothing usable\n") && strstr(b, ": 404, 0 bytes, nothing kept\n") && !strstr(b, "SECRET"));
		asked = 0; order[0] = 0;
		run("all, a second time: only those without, and it says so", (step[]){ KK, ALL, { X, kind ? ">Not fetched yet=4 games|All again=6 games|" : ">Not fetched yet=3 games|All again=5 games|", NULL }, { O, kind ? "Saved=0|Not on the site=2|Failed=1|Nothing Prism can use=1|Had one already=2|" : "Saved=0|Not on the site=1|Failed=1|Nothing Prism can use=1|Had one already=2|", NULL }, OUT, {0} });
		ok("the two there were not asked", asked == (kind ? 4 : 3) && !strstr(order, "2124") && !strstr(order, "00001") && !strstr(order, "000.01 "));
		asked = 0;
		run("all again when the player says so: the same bytes are told apart from new ones", (step[]){ KK, ALL, { D, ">Not fetched yet", NULL }, { X, ">All again", NULL }, { O, kind ? "Saved=0|Not on the site=2|Failed=1|Nothing Prism can use=1|Same as on the console=2|" : "Saved=0|Not on the site=1|Failed=1|Nothing Prism can use=1|Same as on the console=2|", "Had one" }, OUT, {0} });
		ok("all asked", asked == (kind ? 6 : 5));
		used_name = kind ? "SLUS_000.01.cht" : "SLUS-00001_00000A0B.pnach"; asked = 0; order[0] = 0;
		run("all again: a file whose entries are on is not asked for", (step[]){ KK, ALL, { D, "", NULL }, { X, ">All again", NULL }, { O, kind ? "Saved=0|Not on the site=2|Failed=1|Nothing Prism can use=1|Same as on the console=1|In use, not asked=1|" : "Saved=0|Not on the site=1|Failed=1|Nothing Prism can use=1|Same as on the console=1|In use, not asked=1|", NULL }, OUT, {0} });
		ok("one request fewer", asked == (kind ? 5 : 4) && !strstr(order, "00001") && !strstr(order, "000.01 "));
		used_name = NULL;
		site = NULL; st_answer = -3; asked = 0;
		run("a dead site: three tries, why, and what was not asked", (step[]){ KK, ALL, { D, "", NULL }, { X, ">All again", NULL }, { O, "Prism only uses https.", NULL }, { O, kind ? "Stopped: three failures in a row.|Circle: back|>Saved=0|Not on the site=0|Failed=3|No known serial=1|Not asked=3|" : "Stopped: three failures in a row.|Circle: back|>Saved=0|Not on the site=0|Failed=3|No known serial=1|Not asked=2|", NULL }, OUT, {0} });
		ok("three requests; the old files stay", asked == 3 && !access(kind ? GOTC : GOTP, F_OK));
		site = site_mixed; asked = 0; stop_at = 2;
		run("Circle stops it between two games", (step[]){ KK, ALL, { D, "", NULL }, { X, "", NULL }, { O, "Stopped by you.|Circle: back|", NULL }, OUT, {0} });
		ok("two asked", asked == 2);
		lim_max = 0; asked = 0; slow = 30;
		run("a slow site: the whole pass has an end", (step[]){ KK, ALL, { D, "", NULL }, { X, "", NULL }, { O, "Stopped: the site is too slow.|Circle: back|", NULL }, OUT, {0} });
		ok("it ended before every game was asked, 20 s at most for each", asked < (kind ? 6 : 5) && lim_max == 20); slow = 0;
		gone_net = 1; asked = 0; run("no network: said, nothing asked", (step[]){ KK, ALL, { D, "", NULL }, { X, "", NULL }, { O, "not connected", NULL }, OUT, {0} }); gone_net = 0; ok("not asked", !asked);
		site = NULL; st_answer = 200;
	}
	crc_dead = 1; good = PNACH; site = site_mixed; asked = 0;
	run("all: games that cannot be read are counted, not asked", (step[]){ PP, ALL, { D, "", NULL }, { X, ">All again", NULL }, { O, "Done.|Circle: back|>Saved=0|Not on the site=0|Failed=0|Game could not be read=5|No known serial=1|", NULL }, OUT, {0} });
	crc_dead = 0; ok("not asked", !asked); site = NULL;
	{ int k = n_games[P_PS2]; char keepid[12]; n_games[P_PS2] = 2; strcpy(keepid, g[0].id); g[0].id[0] = 0; asked = 0; run("no game with a serial", (step[]){ PP, ALL, { O, "No game in this list has a known serial", NULL }, OUT, {0} }); ok("not asked", !asked); strcpy(g[0].id, keepid); n_games[P_PS2] = k; }

	typed = ""; run("an empty address removes it", (step[]){ PP, { X, "patches.example.com", NULL }, { O, "The address is removed", NULL }, { O, "Not set", NULL }, { O, "Patch files (.pnach)=Not set|Cheat files (.cht)=cheats.example.com|", NULL }, {0} });
	ok("only that one's file is gone", access(FS_ADDR_PATCH, F_OK) && !access(FS_ADDR_CHEAT, F_OK) && !files_can_search(FS_PATCH) && files_can_search(FS_CHEAT));
	typed = NULL; run("no patch address yet: the keyboard starts from the cheat address; Circle saves nothing", (step[]){ PP, { X, "Not set", NULL }, { O, "Your address=Not set", NULL }, { O, "", NULL }, {0} });
	ok("the other address was in the keyboard, nothing was written", !strcmp(shown_, "cheats.example.com/c") && access(FS_ADDR_PATCH, F_OK));
	typed = KEEP; run("confirmed as it stands: one typing serves both", (step[]){ PP, { X, "Not set", NULL }, { O, "Your address=cheats.example.com|", NULL }, { O, "Patch files (.pnach)=cheats.example.com|Cheat files (.cht)=cheats.example.com|", NULL }, {0} });
	ok("saved as the patch address; the cheat address is as it was", rdf(FS_ADDR_PATCH, b, sizeof b) > 0 && strstr(b, "\nhttps://cheats.example.com/c\n") && strstr(b, "patch files") && rdf(FS_ADDR_CHEAT, b, sizeof b) > 0 && strstr(b, "\nhttps://cheats.example.com/c\n") && strstr(b, "cheat files"));
	typed = NULL; run("an address that is set opens as itself", (step[]){ CC, { X, "cheats.example.com", NULL }, { O, "", NULL }, { O, "", NULL }, {0} });
	ok("its own text", !strcmp(shown_, "cheats.example.com/c"));
	typed = ""; run("removed again", (step[]){ PP, { X, "cheats.example.com", NULL }, { O, "The address is removed", NULL }, { O, "Not set", NULL }, { O, "", NULL }, {0} });
	put(FS_ADDR_CHEAT, "# mine\nftp://x.example.com/\n");
	run("an address file that cannot be used: said so on both pages", (step[]){ { D, "Cheat files (.cht)=Not usable|", NULL }, { D, "", NULL }, { X, "", NULL }, { D, ">Your address=Not usable|", NULL }, { D, "", NULL }, { X, ">MGS3", NULL }, { X, "Fetch it again", NULL }, { O, "Prism only uses https addresses.", NULL }, OUT, {0} });
	ok("no search is offered for it", !files_can_search(FS_CHEAT));
	put(CS_FILE, "# mine\nhttps://Configs.example.com/cfg/\n");
	typed = NULL; run("no usable address of the other kind: the keyboard starts from the config address", (step[]){ PP, { X, "Not set", NULL }, { O, "Your address=Not set", NULL }, { O, "", NULL }, {0} });
	ok("the config address was in the keyboard, nothing was written", !strcmp(shown_, "Configs.example.com/cfg/") && access(FS_ADDR_PATCH, F_OK));
	put(CS_FILE, "# mine\nftp://y.example.com/\n");
	typed = NULL; run("neither of the others can be used: an empty keyboard", (step[]){ PP, { X, "Not set", NULL }, { O, "Your address=Not set", NULL }, { O, "", NULL }, {0} });
	ok("an address that cannot be used is not offered", !shown_[0]);
	remove(CS_FILE);
	typed = NULL; run("nothing typed anywhere: an empty keyboard", (step[]){ PP, { X, "Not set", NULL }, { O, "Your address=Not set", NULL }, { O, "", NULL }, {0} });
	ok("empty", !shown_[0]);
	typed = ""; run("an empty keyboard confirmed where nothing was set: no word of a removal", (step[]){ PP, { X, "Not set", NULL }, { O, "Your address=Not set", "removed" }, { O, "", NULL }, {0} });
	ok("a limit over every request, and none left after", lim_ok && !lim);
	printf("\n%d checks, %d failed\n", checks, fails);
	return fails;
}
