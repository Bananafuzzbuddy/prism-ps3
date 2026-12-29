/* See cfgsrc.h. The rules are cfgsrc_core.c's. */
#ifdef PRISM_CONFIG_FETCH
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "cfgsrc.h"
#include "cfgsrc_core.h"
#include "cfgset.h"
#include "typebox.h"
#include "patchui.h"
#include "cht_launch.h"
#include "gamesetio.h"
#include "net.h"
#include "ne_cfg.h"
#include "ne_gate.h"
#include "check.h"
#include "gfx.h"
#include "pad.h"
#include "screens.h"

#define TITLE	"PS2 game configs"
#define NO_ADDRESS	"Set your address first: it is the first line of this list."
#define CFG_OFF	"PS2 game configs is off: turn it on to use"
#define NO_TLS	-3	/* net.c E_TLS, E_SLOW (cfgsrc_screen_test.sh looks) */
#define TOO_SLOW -7
static u8 body[CP_MAX + 1];
static game_t none;	/* the message box's second line is a game's name: none here */

static int there(const char *p)
{
	FILE *f = fopen(p, "rb");

	if (f)
		fclose(f);
	return f != NULL;
}

static void address(char *out, int n)	/* "" = not set */
{
	char t[1024];
	FILE *f = fopen(CS_FILE, "rb");
	size_t k = 0;

	if (f)
	{
		k = fread(t, 1, sizeof t - 1, f);
		fclose(f);
	}
	t[k] = 0;
	cs_file_line(t, out, n);
}

static void got_path(const game_t *g, char *p, int n)
{
	snprintf(p, (size_t)n, CP_GOT "/%s.CONFIG", g->id);
}

/* whole, read back, and only then in the old one's place. 0 = done */
static int keep(const char *path, const char *b, int n)
{
	const cl_ops ops = { gs_console.unlink, gs_console.rename, NULL };
	char in[300];

	snprintf(in, sizeof in, "%s.in", path);
	if (cht_launch_place(&ops, in, b, n, NULL) != 1)
		return -1;
	if (gs_console.unlink(path) || gs_console.rename(in, path))
	{
		gs_console.unlink(in);
		return -2;
	}
	return 0;
}

int configs_row_text(char *out, int n)
{
	char t[CS_TEXT + 80];
	cs_addr a;

	address(t, sizeof t);
	if (cs_parse(t, &a))
	{
		snprintf(out, (size_t)n, "%s", t[0] ? "Not usable" : "Not set");
		return 0;
	}
	snprintf(out, (size_t)n, "%s", a.host);
	return 1;
}

static void type_address(void)
{
	char t[CS_TEXT + 80], f[CS_TEXT + 260];
	const char *why;
	cs_addr a;

	address(t, sizeof t);
	if (!strncmp(t, "https://", 8))
		memmove(t, t + 8, strlen(t + 8) + 1);
	t[CS_TEXT] = 0;
	while (tb_run(t, CS_TEXT + 1, "Your address for .CONFIG files", "https://"))
	{
		if (!t[0])
		{
			pu_message(&none, TITLE, gs_console.unlink(CS_FILE) ? "Could not remove the address." : "The address is removed.");
			return;
		}
		why = cs_parse(t, &a);
		if (why)
		{
			pu_message(&none, TITLE, why);
			continue;
		}
		snprintf(f, sizeof f, "# Prism asks this address for PS2 .CONFIG files. Delete this file to remove it.\n%s%s\n", strncasecmp(t, "https://", 8) ? "https://" : "", t);
		if (keep(CS_FILE, f, (int)strlen(f)))
			pu_message(&none, TITLE, "Could not save the address.");
		return;
	}
}

static void note(const cs_addr *a, const char *id, int st, unsigned len, const char *verdict)
{
	FILE *f = fopen(CP_LOG, "ab");

	if (f && fseek(f, 0, SEEK_END) == 0 && ftell(f) > 65536)
	{
		fclose(f);
		f = fopen(CP_LOG, "wb");
	}
	if (!f)
		return;
	fprintf(f, "fetch %s.CONFIG from %s: %d, %u bytes, %s\n", id, a->host, st, len, verdict);
	fclose(f);
}

/* the site's clock, for its certificate. Under the limit set before */
static void site_time(const char *host)
{
	u64 now = net_time(host);

	https_time(now ? now : (u64)time(NULL));	/* a site with no plain web server gives no date: the console's clock */
}

enum { ASK_SAVED, ASK_NONE, ASK_REFUSED, ASK_FAILED, ASK_NOT_KEPT };

/* one game's file, asked for and kept. m: what to tell the player ("Saved." when it is) */
static int ask(const cs_addr *a, const game_t *g, char *m, int n)
{
	char req[CS_TEXT + 40], p[300];
	const char *why;
	u32 len = 0;
	int st, r;

	cs_request(a, g->id, req, sizeof req);
	st = https_req(a->host, req, 0, body, CP_MAX + 1, &len);
	why = st == 200 ? cs_accept(body, (int)len) : NULL;
	got_path(g, p, sizeof p);
	r = st == 404 ? ASK_NONE : st != 200 ? ASK_FAILED : why ? ASK_REFUSED
		: gs_console.mkdir(CP_GOT) || keep(p, (const char *)body, (int)len) ? ASK_NOT_KEPT : ASK_SAVED;
	note(a, g->id, st, (unsigned)len, r == ASK_SAVED ? "a config" : r == ASK_REFUSED ? "refused" : r == ASK_NOT_KEPT ? "could not be saved" : "nothing kept");
	if (st == NO_TLS)
		snprintf(m, (size_t)n, "No secure connection: the site's https certificate was not accepted, or the connection broke off. Prism only uses https.");
	else if (st == TOO_SLOW)
		snprintf(m, (size_t)n, "The site did not answer in time.");
	else if (st < 0)
		snprintf(m, (size_t)n, "Could not get it: %s.", https_err(st));
	else if (st >= 300 && st < 400)
		snprintf(m, (size_t)n, "The site points to another address. Prism does not follow that.");
	else if (st == 404)
		snprintf(m, (size_t)n, "The site has no config for %s.", g->id);
	else if (st != 200)
		snprintf(m, (size_t)n, "The site answered %d.", st);
	else if (why)
		snprintf(m, (size_t)n, "%s Nothing was kept.", why);
	else
		snprintf(m, (size_t)n, "%s", r == ASK_SAVED ? "Saved." : "Could not save the config.");
	return r;
}

static void fetch(const game_t *g)
{
	cardpop_row r[2];
	char t[CS_TEXT + 80], m[200];
	const char *why;
	cs_addr a;
	int sel = 0;

	address(t, sizeof t);
	why = cs_parse(t, &a);
	if (why)
	{
		pu_message(g, TITLE, t[0] ? why : NO_ADDRESS);
		return;
	}
	memset(r, 0, sizeof r);	/* the site; the file, and small beside it where it is ("..." or scrolling when long) */
	snprintf(r[0].name, sizeof r[0].name, "%s", a.host);
	snprintf(r[1].name, sizeof r[1].name, "%s.CONFIG", g->id);
	snprintf(r[1].info, sizeof r[1].info, "%s", a.path);
	if (strlen(a.path) >= sizeof r[1].info)
		strcpy(r[1].info + sizeof r[1].info - 4, "...");
	if (!pu_list(r, 2, &sel, "Ask this address?", g->shown, "X: fetch  " DOT "  Circle: back"))
		return;
	if (!net_online(m, sizeof m))
	{
		pu_message(g, TITLE, m);
		return;
	}
	pu_wait(g, TITLE, "Asking for the config...");
	https_limit(40);	/* the date too; not the name lookup and the connect */
	site_time(a.host);
	if (ask(&a, g, m, sizeof m) == ASK_SAVED)
		snprintf(m, sizeof m, "Saved. %s", !cfg_apply_on() ? CFG_OFF " it."
			 : cfg_players_there(g->where == 2 ? g->path : NE_CARRIER) ? "Another config stands beside the image Prism starts, and that one is used."
			 : "Used from the game's next start.");
	https_end();
	https_limit(0);
	pu_message(g, TITLE, m);
}

static int fetched(const game_t *g)
{
	char p[300];

	got_path(g, p, sizeof p);
	return there(p);
}

static void result(cardpop_row *r, int *n, const char *what, int count, int always)
{
	if (!count && !always)
		return;
	memset(&r[*n], 0, sizeof *r);
	snprintf(r[*n].name, sizeof r->name, "%s", what);
	snprintf(r[(*n)++].info, sizeof r->info, "%d", count);
}

/* every listed game (at[0..n-1], in games[P_PS2]) on one connection. A request has 20 s at most and the whole pass 60 s and 3 s a game
 * (https_limit's time: the name lookup and the connect come on top);
 * Circle, three failures in a row (a dead site, or one that has had enough) or a full disk end it */
static void fetch_all(const short *at, int n)
{
	static short who[MAX_GAMES];
	cardpop_row r[6];
	char t[CS_TEXT + 80], m[200], why_not[200] = "";
	const char *why, *stop = "Done.";
	const game_t *g;
	cs_addr a;
	time_t end;
	int i, k, todo = 0, had = 0, no_id = 0, again, sel = 0, done = 0, row = 0, x, left, cnt[ASK_NOT_KEPT + 1] = { 0 };

	address(t, sizeof t);
	why = cs_parse(t, &a);
	if (why)
	{
		pu_message(&none, TITLE, t[0] ? why : NO_ADDRESS);
		return;
	}
	for (i = 0; i < n; i++)
	{
		g = &games[P_PS2][at[i]];
		if (!cfg_serial_ok(g->id))
		{
			no_id++;
			continue;
		}
		for (k = 0; k < todo && strcmp(games[P_PS2][who[k]].id, g->id); k++)
			;
		if (k < todo)
			continue;	/* the same game twice in the list */
		who[todo++] = at[i];
		had += fetched(g);
	}
	if (!todo)
	{
		pu_message(&none, TITLE, "No game in this list has a known serial, so no config can be asked for.");
		return;
	}
	memset(r, 0, sizeof r);
	i = 0;
	if (had < todo)
	{
		snprintf(r[i].name, sizeof r->name, "Not fetched yet");
		snprintf(r[i++].info, sizeof r->info, "%d game%s", todo - had, todo - had == 1 ? "" : "s");
	}
	if (had)
	{
		snprintf(r[i].name, sizeof r->name, "All again");
		snprintf(r[i++].info, sizeof r->info, "%d game%s", todo, todo == 1 ? "" : "s");
	}
	if (!pu_list(r, i, &sel, "Ask this site for each game?", a.host, "X: fetch  " DOT "  Circle: back"))
		return;
	again = had == todo || sel == 1;
	if (!net_online(m, sizeof m))
	{
		pu_message(&none, TITLE, m);
		return;
	}
	if (!again)	/* drop the ones that are there */
	{
		for (i = k = 0; i < todo; i++)
			if (!fetched(&games[P_PS2][who[i]]))
				who[k++] = who[i];
		todo = k;
	}
	pu_wait(&none, TITLE, "Asking the site...");
	end = time(NULL) + 60 + 3 * todo;
	https_limit(20);
	site_time(a.host);
	for (; done < todo && !gfx_dead; )
	{
		g = &games[P_PS2][who[done]];
		memset(r, 0, sizeof *r);
		snprintf(r[0].name, sizeof r->name, "Asking: %d of %d", done + 1, todo);
		pu_wait_hint(g, TITLE, r, "Hold Circle: stop");
		if (pad_buttons() & PAD_CIRCLE)
		{
			stop = "Stopped by you.";
			break;
		}
		left = (int)(end - time(NULL));
		if (left <= 0)
		{
			stop = "Stopped: the site is too slow.";
			break;
		}
		https_limit(left < 20 ? left : 20);
		x = ask(&a, g, m, sizeof m);
		done++;
		cnt[x]++;
		row = x == ASK_FAILED ? row + 1 : 0;
		if (row == 3 || x == ASK_NOT_KEPT)
		{
			stop = row == 3 ? "Stopped: three failures in a row." : "Stopped: a config could not be saved.";
			snprintf(why_not, sizeof why_not, "%s", m);
			break;
		}
	}
	https_end();
	https_limit(0);
	if (why_not[0])
		pu_message(&none, TITLE, why_not);
	i = sel = 0;
	result(r, &i, "Saved", cnt[ASK_SAVED], 1);
	result(r, &i, "Not on the site", cnt[ASK_NONE], 1);
	result(r, &i, "Failed", cnt[ASK_REFUSED] + cnt[ASK_FAILED] + cnt[ASK_NOT_KEPT], 1);
	result(r, &i, "Had one already", again ? 0 : had, 0);
	result(r, &i, "No known serial", no_id, 0);
	result(r, &i, "Not asked", todo - done, 0);
	pu_list(r, i, &sel, TITLE, stop, "Circle: back");
	if (cnt[ASK_SAVED] && !cfg_apply_on())
		pu_message(&none, TITLE, CFG_OFF " them.");
}

static void one_game(const game_t *g)
{
	cardpop_row r[2];
	char p[300];
	int sel = 0;

	if (!cfg_serial_ok(g->id))
	{
		pu_message(g, TITLE, "This game's serial is not known, so no config can be asked for.");
		return;
	}
	got_path(g, p, sizeof p);
	if (there(p))
	{
		memset(r, 0, sizeof r);
		snprintf(r[0].name, sizeof r[0].name, "Fetch it again");
		snprintf(r[1].name, sizeof r[1].name, "Remove it");
		if (!pu_list(r, 2, &sel, TITLE, g->shown, "X: choose  " DOT "  Circle: back"))
			return;
		if (sel)
		{
			pu_message(g, TITLE, gs_console.unlink(p) ? "Could not remove it." : "The fetched config is removed.");
			return;
		}
	}
	fetch(g);
}

static int game_text(const game_t *g, char *out, int n)
{
	static const char *const w[3] = { "Fetched", "Pack: CUSTOM", "Pack: NET" };
	char p[300];
	int i;

	for (i = 0; i < 3 && cfg_serial_ok(g->id); i++)
	{
		if (i)
			snprintf(p, sizeof p, CP_PACK "/%s/%s.CONFIG", w[i] + 6, g->id);
		else
			got_path(g, p, sizeof p);
		if (there(p))
		{
			snprintf(out, (size_t)n, "%s", w[i]);
			return !i;
		}
	}
	snprintf(out, (size_t)n, "None");
	return 0;
}

void configs_browse(void)
{
	static cardpop_row lst[MAX_GAMES + 2];
	static short at[MAX_GAMES + 2];
	const game_t *g;
	int i, n = 2, sel = 0, w;

	memset(lst, 0, sizeof lst);
	snprintf(lst[0].name, sizeof lst[0].name, "Your address");
	lst[0].glow = configs_row_text(lst[0].info, sizeof lst[0].info);
	snprintf(lst[1].name, sizeof lst[1].name, "Fetch for all my games");
	for (i = 0; i < n_games[P_PS2] && i < MAX_GAMES; i++)
	{
		g = &games[P_PS2][i];
		if (ne_route(model_family(chk.model), 1, g->kind, g->where, NULL) != NE_ROUTE_NE)
			continue;
		snprintf(lst[n].name, sizeof lst[n].name, "%s", g->shown);
		lst[n].glow = game_text(g, lst[n].info, sizeof lst[n].info);
		at[n++] = (short)i;
	}
	while (!gfx_dead && pu_list(lst, n, &sel, TITLE, "From an address of your own", "X: choose  " DOT "  Circle: back"))
	{
		if (!sel)
		{
			type_address();
			lst[0].glow = configs_row_text(lst[0].info, sizeof lst[0].info);
			continue;
		}
		if (sel == 1)
			fetch_all(at + 2, n - 2);
		else
			one_game(&games[P_PS2][at[sel]]);
		for (i = 2; i < n; i++)	/* all of them: a game can be in the list twice */
			lst[i].glow = game_text(&games[P_PS2][at[i]], lst[i].info, sizeof lst[i].info);
	}
	for (w = 0; pad_buttons() && w < 120 && !gfx_dead; w++)
		gfx_present();
}
#endif
