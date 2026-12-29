/* dnsfind.h: the screen and the one network question. The rules are in dnsfind_core.c (host/dnsfind_test.c) */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include "dnsfind.h"
#include "dnsfind_core.h"
#include "dnspre.h"
#include "cardpick.h"
#include "cardpop.h"
#include "games.h"
#include "gamesetio.h"
#include "screens.h"
#include "look.h"
#include "pad.h"
#include "gfx.h"
#ifndef SET_RENDER
#include <sysutil/sysutil.h>
#include <net/net.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include "webman.h"	/* wm_init: netInitialize, once */
#endif

#define DF_LINES	(DP_MAX + 1 + DF_GAMES)
#define DF_LOG		"/dev_hdd0/tmp/prism_dnsfind.log"

static df_line df_l[DF_LINES];
static cardpop_row df_rows[DF_LINES];
static int df_n;
static int df_st[DP_MAX], df_ms[DP_MAX];	/* by preset number */
static const game_t *df_g[DF_GAMES];
static int df_ng;
/* each listed game's server words, read from its settings file once when the list is made and again after a choice:
 * never per frame (the screen is drawn 60 times a second and each read opens a file) */
static char df_gv[DF_GAMES][sizeof ((cardpop_row *)0)->info];

/* a PS2 game is listed when it has a server: one the player chose on its page (also "Off": a choice to see), or one
 * the table knows for it */
static int df_listed(const game_t *g)
{
	char now[DP_NAME + 8];

	if (gs_game_get(g, "server", now, sizeof now) && strcmp(now, "Auto"))
		return 1;
	return dp_suggest(g->id) >= 0;
}

/* the game's Server row, without its "Auto: " (the column is narrow; the popup behind X shows which it is) */
static void df_game_text(int ref)
{
	char v[sizeof df_gv[0]];

	server_row_text(df_g[ref], v, sizeof v);
	snprintf(df_gv[ref], sizeof df_gv[ref], "%s", !strncmp(v, "Auto: ", 6) ? v + 6 : v);
}

static void df_fill(void)
{
	unsigned char has[DP_MAX];
	int k, np;

	server_table_ready();
	np = dp_count();
	if (np > DP_MAX)
		np = DP_MAX;
	for (k = 0; k < np; k++)
		has[k] = dp_get(k)->dns1[0] != 0;
	for (k = 0, df_ng = 0; k < n_games[P_PS2] && df_ng < DF_GAMES; k++)
		if (df_listed(&games[P_PS2][k]))
		{
			/* by the title shown, as the PS2 list has them */
			int at = df_ng++;

			for (; at > 0 && strcasecmp(df_g[at - 1]->shown, games[P_PS2][k].shown) > 0; at--)
				df_g[at] = df_g[at - 1];
			df_g[at] = &games[P_PS2][k];
		}
	for (k = 0; k < df_ng; k++)
		df_game_text(k);
	df_n = df_lines(df_l, DF_LINES, has, np, df_ng);
}

static void df_text(void)
{
	int k;

	memset(df_rows, 0, sizeof df_rows);
	for (k = 0; k < df_n; k++)
	{
		cardpop_row *r = &df_rows[k];
		const int ref = df_l[k].ref;

		if (df_l[k].kind == DF_L_SERVER)
		{
			snprintf(r->name, sizeof r->name, "%s", dp_get(ref)->name);
			df_state_text(df_st[ref], df_ms[ref], r->info, sizeof r->info);
			r->glow = df_st[ref] == DF_ST_UP;
		}
		else if (df_l[k].kind == DF_L_GAME)
		{
			snprintf(r->name, sizeof r->name, "%.95s", df_g[ref]->shown);
			snprintf(r->info, sizeof r->info, "%s", df_gv[ref]);
		}
		else
		{
			snprintf(r->name, sizeof r->name, "%s", ref ? "YOUR GAMES" : "YOUR GAMES: none yet");
			r->grey = 1;
		}
	}
}

static void df_draw(int sel, int top)
{
	char sub[96];
	const int kind = sel < df_n ? df_l[sel].kind : DF_L_HEAD;

	if (kind == DF_L_SERVER)
		snprintf(sub, sizeof sub, "DNS %s", dp_get(df_l[sel].ref)->dns1);
	else if (kind == DF_L_GAME)
		snprintf(sub, sizeof sub, "%s", df_g[df_l[sel].ref]->id[0] ? df_g[df_l[sel].ref]->id : "a PS2 game");
	else
		sub[0] = 0;
	cardpop_draw(df_rows, df_n, sel, top, "PS2 online servers", sub,
		kind == DF_L_SERVER ? "X asks it again  " DOT "  Circle: back" : kind == DF_L_GAME ? "X chooses its server  " DOT "  Circle: back" : "Circle: back");
}

#ifndef SET_RENDER
#define TB_HZ	79800000ULL
static u64 tb(void)
{
	u64 t;

	__asm__ volatile("mftb %0" : "=r"(t));
	return t;
}

static void df_log(const char *mode, const char *name, const char *ip, int st, int code, int ms)
{
	FILE *f = fopen(DF_LOG, mode);

	if (!f)
		return;
	if (name)
		fprintf(f, "%s %s: state %d code %d in %d ms\n", name, ip, st, code, ms);
	fclose(f);
}

/* the console's socket and clock for df_ask_core (dnsfind_core.h) */
typedef struct { int s; struct sockaddr_in sa; } df_sock;

static int ds_send(void *ctx, const unsigned char *q, int n)
{
	df_sock *d = (df_sock *)ctx;

	return sendto(d->s, q, (size_t)n, 0, (struct sockaddr *)&d->sa, sizeof d->sa) == n ? 0 : -1;
}

static int ds_recv(void *ctx, unsigned char *b, int size, unsigned char from[4])
{
	df_sock *d = (df_sock *)ctx;
	struct sockaddr_in fa;
	socklen_t fl = sizeof fa;
	int r;

	memset(&fa, 0, sizeof fa);
	r = (int)recvfrom(d->s, b, (size_t)size, 0, (struct sockaddr *)&fa, &fl);
	memcpy(from, &fa.sin_addr, 4);
	return r;
}

static unsigned ds_now(void *ctx)
{
	(void)ctx;
	return (unsigned)(tb() * 1000ULL / TB_HZ);
}

static void ds_nap(void *ctx)
{
	(void)ctx;
	usleep(20000);	/* nothing yet (or a socket that does not wait): look again */
}

/* one server asked once: DF_ST_UP (and *ms), DF_ST_DOWN, DF_ST_NONET (no socket, or the question could not be sent:
 * the console has no network), DF_ST_BADIP */
static int df_ask(const char *name, const char *ip, int *ms)
{
	static const df_ops ops = { ds_send, ds_recv, ds_now, ds_nap };
	unsigned char a[4];
	struct timeval tv = { 0, 250000 };
	df_sock d;
	int code = -1, st;

	*ms = 0;
	if (!df_ip(ip, a))
	{
		df_log("a", name, ip, DF_ST_BADIP, -1, 0);
		return DF_ST_BADIP;
	}
	wm_init();
	d.s = socket(AF_INET, SOCK_DGRAM, 0);
	if (d.s < 0)
	{
		df_log("a", name, ip, DF_ST_NONET, -1, 0);
		return DF_ST_NONET;
	}
	setsockopt(d.s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
	memset(&d.sa, 0, sizeof d.sa);
	d.sa.sin_len = sizeof d.sa;
	d.sa.sin_family = AF_INET;
	d.sa.sin_port = htons(53);
	memcpy(&d.sa.sin_addr, a, 4);
	st = df_ask_core(&ops, &d, a, (unsigned)(tb() >> 4) & 0xFFFF, ms, &code);
	close(d.s);
	df_log("a", name, ip, st, code, *ms);
	return st;
}

static void df_show(int sel, int top)
{
	df_text();
	ui_draw();
	df_draw(sel, top);
	gfx_present();
}

/* asks one server (line k), the screen saying so while it waits; 0 = the console has no network */
static int df_check(int k, int sel, int top)
{
	const int ref = df_l[k].ref;

	df_st[ref] = DF_ST_BUSY;
	df_show(sel, top);
	df_st[ref] = df_ask(dp_get(ref)->name, dp_get(ref)->dns1, &df_ms[ref]);
	return df_st[ref] != DF_ST_NONET;
}

void dns_search(void)
{
	unsigned before;
	int sel, top, k, wait;

	df_fill();
	memset(df_st, 0, sizeof df_st);
	memset(df_ms, 0, sizeof df_ms);
	sel = df_first(df_l, df_n);
	top = cardpop_top(sel, 0, df_n);
	df_log("w", NULL, NULL, 0, 0, 0);	/* this look's answers only */
	for (k = 0; k < df_n; k++)
		if (df_l[k].kind == DF_L_SERVER && !df_check(k, sel, top))
		{
			/* no network: the others are not asked, each would wait its whole time for nothing */
			for (k = 0; k < df_n; k++)
				if (df_l[k].kind == DF_L_SERVER)
					df_st[df_l[k].ref] = DF_ST_NONET;
			break;
		}
	before = pad_buttons();
	for (;;)
	{
		unsigned now = pad_buttons(), hit = now & ~before;

		before = now;
		sysUtilCheckCallback();
		frame++;
		if (gfx_dead)
			return;
		if (hit & PAD_UP)
			sel = df_step(df_l, df_n, sel, -1);
		if (hit & PAD_DOWN)
			sel = df_step(df_l, df_n, sel, 1);
		top = cardpop_top(sel, top, df_n);
		if (hit & (PAD_CIRCLE | PAD_TRIANGLE))
			break;
		if ((hit & PAD_CROSS) && sel < df_n && df_l[sel].kind == DF_L_SERVER)
		{
			df_check(sel, sel, top);
			before = pad_buttons();
		}
		else if ((hit & PAD_CROSS) && sel < df_n && df_l[sel].kind == DF_L_GAME)
		{
			if (server_choose(df_g[df_l[sel].ref]) == -2)
				ui_say("Could not save the choice.");
			df_game_text(df_l[sel].ref);	/* the one read after a choice */
			before = pad_buttons();
		}
		df_show(sel, top);
	}
	for (wait = 0; pad_buttons() && wait < 120; wait++)	/* back with the pad released (2 s at most) */
	{
		sysUtilCheckCallback();
		frame++;
		df_show(sel, top);
	}
}
#else
void dns_search(void)
{
}

int dns_search_test(const int *st, const int *ms, int n, int sel)
{
	int k, s = 0;

	df_fill();
	memset(df_st, 0, sizeof df_st);
	memset(df_ms, 0, sizeof df_ms);
	for (k = 0; k < df_n; k++)
		if (df_l[k].kind == DF_L_SERVER && s < n)
		{
			df_st[df_l[k].ref] = st[s];
			df_ms[df_l[k].ref] = ms[s++];
		}
	df_text();
	if (sel < 0)
		sel = df_first(df_l, df_n);
	df_draw(sel, cardpop_top(sel, 0, df_n));
	return df_n;
}

int dns_search_test_kind(int line)
{
	return line >= 0 && line < df_n ? df_l[line].kind : -1;
}

const char *dns_search_test_text(int line, int info)
{
	return line < 0 || line >= df_n ? "" : info ? df_rows[line].info : df_rows[line].name;
}
#endif
