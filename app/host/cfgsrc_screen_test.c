/* cfgsrc.c on the PC, driven by buttons, with a stand-in site. Exit code = failures. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/stat.h>
#include "cfgsrc.h"
#include "typebox.h"
#include "patchui.h"
#include "gamesetio.h"
#include "check.h"
#include "gfx.h"
#include "pad.h"
#include "screens.h"
#include "net.h"
game_t games[N_PLAT][MAX_GAMES]; int n_games[N_PLAT], gfx_dead; unsigned frame; check_t chk;
static int checks, fails, on = 1, st_answer = 200, asked, blen; static const char *banswer; static char ahost[100], apath[300]; static u64 date, judged;
static void ok(const char *w, int g) { checks++; if (!g) fails++; printf("%s %s\n", g ? "PASS" : "FAIL", w); }
int model_family(int c) { (void)c; return 3; }
int cfg_apply_on(void) { return on; }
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
int https_req(const char *h, const char *p, int head, u8 *b, u32 cap, u32 *len) { (void)head; lim_ok &= lim > 0 && lim <= 40; asked++; if (site) st_answer = site(p); clk += slow; if (lim > lim_max) lim_max = lim; strncat(order, strstr(p, "SL"), 11); strcat(order, " "); strcpy(ahost, h); strcpy(apath, p); *len = 0; if (st_answer == 200) { if ((u32)blen > cap) return -5; memcpy(b, banswer, (size_t)blen); *len = (u32)blen; } return st_answer; }
static int c_unlink(const char *p) { return access(p, F_OK) ? 0 : unlink(p); }
static int c_mkdir(const char *p) { return access(p, F_OK) ? mkdir(p, 0755) : 0; }
static int c_rename(const char *a, const char *b) { return access(b, F_OK) ? rename(a, b) : -1; }
const gs_ops gs_console = { c_mkdir, c_unlink, c_rename, NULL };
int tb_fit(int f, const char *s, int room) { int n = (int)strlen(s); (void)f; return n < room / 10 ? n : room / 10; }	/* 23 letters */
/* the keyboard's answer */
static const char *typed; static char shown_[300];
int tb_run(char *s, int size, const char *title, const char *before) { (void)title; (void)before; strcpy(shown_, s); if (!typed) return 0; snprintf(s, (size_t)size, "%s", typed); typed = NULL; return 1; }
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

static void run(const char *w, const step *s) { test_ = w; st_ = s; drawn = gfx_dead = 0; configs_browse(); ok(w, !st_->key && !gfx_dead); }
#undef CH
#define X PAD_CROSS
#define O PAD_CIRCLE
#define D PAD_DOWN
static void put(const char *p, const char *s) { FILE *f = fopen(p, "wb"); fputs(s, f); fclose(f); }
static int rdf(const char *p, char *b, int n) { FILE *f = fopen(p, "rb"); int k; if (!f) return -1; k = (int)fread(b, 1, (size_t)n - 1, f); b[k] = 0; fclose(f); return k; }
#define GOT CP_GOT "/SLUS_212.43.CONFIG"
static const char CONF[] = "\x3d\0\0\0\x07\0\0\0\x01\0\0\0";
static int site_mixed(const char *p) { int w = strstr(p, "SLUS_000.02") != NULL; banswer = w ? "<!DOCTYPE html><html></html>" : CONF; blen = w ? 28 : 12; return w || strstr(p, "212.43") || strstr(p, "000.01") ? 200 : 404; }
static int site_gaps(const char *p) { banswer = CONF; blen = 12; return strstr(p, "SLUS_000.02") ? 200 : 503; }
static int site_pages(const char *p) { (void)p; banswer = "<!DOCTYPE html><html></html>"; blen = 28; return 200; }
int main(void)
{
	game_t *g = games[P_PS2]; char b[3000]; int i;
	setvbuf(stdout, NULL, _IONBF, 0);
	strcpy(g[0].shown, "MGS3"); strcpy(g[0].id, "SLUS_212.43"); strcpy(g[0].path, "t/iso/MGS3D2.ISO"); g[0].where = 2;
	strcpy(g[1].shown, "No serial"); g[1].where = 3; g[2].kind = 4; g[2].where = WHERE_DISC; strcpy(g[2].shown, "Drive"); n_games[P_PS2] = 3;
	put("t/pack/NET/SLUS_212.43.CONFIG", "x");
	run("no address: nothing is asked", (step[]){ { D, ">Your address=Not set|Fetch for all my games=|MGS3=Pack: NET|No serial=None|", "Drive" }, { D, ">Fetch for all", NULL }, { X, ">MGS3", NULL }, { O, "Set your address first", NULL }, { D, ">MGS3", NULL }, { X, ">No serial", NULL }, { O, "serial is not known", NULL }, { O, "", NULL }, {0} });
	ok("not asked", !asked);
	typed = "http://a.com"; run("a bad address: why, and the keyboard again", (step[]){ { X, "Not set", NULL }, { O, "Prism only uses https. Type the address without http://", NULL }, { O, "Not set", NULL }, {0} });
	ok("not saved; the keyboard had the text", access(CS_FILE, F_OK) && !strcmp(shown_, "http://a.com"));
	typed = "Example.com/Cfg?key=SECRET&id="; run("typed", (step[]){ { X, "Not set", NULL }, { O, "Your address=example.com|", NULL }, {0} });
	ok("one line in a file", rdf(CS_FILE, b, sizeof b) > 0 && strstr(b, "\nhttps://Example.com/Cfg?key=SECRET&id=\n"));
	banswer = CONF; blen = 12; date = 1700000000;
	run("site and file in two rows; Circle asks nothing", (step[]){ { D, "", NULL }, { D, "", NULL }, { X, "", NULL }, { O, "Ask this address?|MGS3|X: fetch  " DOT "  Circle: back|>example.com=|SLUS_212.43.CONFIG=/Cfg?key=SECRET&id=|", NULL }, { O, ">MGS3=Pack: NET", NULL }, {0} });
	ok("nothing went out", !asked);
	run("fetched", (step[]){ { D, "", NULL }, { D, "", NULL }, { X, "", NULL }, { X, "Ask this address", NULL }, { O, "Saved. Used from the game's next start.", NULL }, { O, ">MGS3=Fetched|", NULL }, {0} });
	ok("one request, kept, judged by the site's date", asked == 1 && !strcmp(ahost, "example.com") && !strcmp(apath, "/Cfg?key=SECRET&id=SLUS_212.43.CONFIG") && rdf(GOT, b, sizeof b) == 12 && !memcmp(b, CONF, 12) && judged == 1700000000);
	ok("no limit left on after one", !lim);
	ok("and used", cfg_place_launch_file(&g[0], g[0].path, 1) == CP_PLACED && rdf("t/iso/MGS3D2.ISO.CONFIG", b, sizeof b) == 12);
	ok("the log has the site, not the address", rdf(CP_LOG, b, sizeof b) > 0 && strstr(b, "fetch SLUS_212.43.CONFIG from example.com: 200, 12 bytes, a config") && !strstr(b, "SECRET") && !strstr(b, "Cfg"));
	date = 0; banswer = "<!DOCTYPE html><html></html>"; blen = 28;
	run("again, a web page: the good one stays", (step[]){ { D, "", NULL }, { D, "", NULL }, { X, "", NULL }, { X, ">Fetch it again=|Remove it", NULL }, { X, "", NULL }, { O, "not a config file. Nothing was kept.", NULL }, { O, "Fetched", NULL }, {0} });
	ok("still the good one; the console's clock without a date", rdf(GOT, b, sizeof b) == 12 && judged > 1700000000);
	for (i = 0; i < 4; i++)
	{
		static const int code[4] = { 302, 404, -3, -7 }; static const char *const w[4] = { "does not follow", "no config for SLUS_212.43", "https certificate was not accepted, or the connection broke off. Prism only uses https.", "The site did not answer in time." };
		st_answer = code[i]; run("another answer", (step[]){ { D, "", NULL }, { D, "", NULL }, { X, "", NULL }, { X, "", NULL }, { X, "", NULL }, { O, w[i], NULL }, { O, "Fetched", NULL }, {0} });
	}
	st_answer = 200; banswer = CONF; blen = 12; on = 0;
	run("the setting is off: said", (step[]){ { D, "", NULL }, { D, "", NULL }, { X, "", NULL }, { X, "", NULL }, { X, "", NULL }, { O, "is off: turn it on", "Used from" }, { O, "", NULL }, {0} });
	on = 1; put("t/iso/MGS3D2.ISO.CONFIG", "the player's");
	run("the player's own beside the image: said", (step[]){ { D, "", NULL }, { D, "", NULL }, { X, "", NULL }, { X, "", NULL }, { X, "", NULL }, { O, "Another config stands beside", "Used from" }, { O, "", NULL }, {0} });
	run("removed", (step[]){ { D, "", NULL }, { D, "", NULL }, { X, "", NULL }, { D, "", NULL }, { X, ">Remove it", NULL }, { O, "is removed", NULL }, { O, "MGS3=Pack: NET", NULL }, {0} });
	ok("gone", access(GOT, F_OK));
#include "cfgsrc_all_cases.h"
	typed = ""; run("an empty address removes it", (step[]){ { X, "example.com", NULL }, { O, "The address is removed", NULL }, { O, "Not set", NULL }, {0} });
	ok("the file is gone", access(CS_FILE, F_OK));
	ok("a limit over every request, and none left after", lim_ok && !lim);
	printf("\n%d checks, %d failed\n", checks, fails);
	return fails;
}
