/* See filesrc.h. The rules are filesrc_core.c's and cfgsrc_core.c's. The config files' own screen is cfgsrc.c. */
#ifdef PRISM_FILE_FETCH
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "filesrc.h"
#include "typebox.h"
#include "patchui.h"
#include "patchpick.h"
#include "patchpick_core.h"
#include "cht_launch.h"
#include "gamesetio.h"
#include "net.h"
#include "ne_gate.h"
#include "check.h"
#include "gfx.h"
#include "pad.h"
#include "screens.h"

#define TOP	"Game files from your addresses"
#define NO_ADDRESS	"Set your address first: it is the first line of this list."
#define NO_TLS	-3	/* net.c E_TLS, E_SLOW (filesrc_screen_test.sh looks) */
#define TOO_SLOW -7
static const char *const title[FS_KINDS] = { "PS2 patch files", "PS2 cheat files" };
static const char *const noun[FS_KINDS] = { "patch file", "cheat file" };
static const char *const box[FS_KINDS] = { "Your address for .pnach patch files", "Your address for .cht cheat files" };
static const char *const addr_file[FS_KINDS] = { FS_ADDR_PATCH, FS_ADDR_CHEAT };
static const char *const dir[FS_KINDS] = { FS_DIR_PATCH, FS_DIR_CHEAT };
static u8 body[FS_BODY_MAX + 2], old[FS_BODY_MAX + 2];
typedef char fs_cap_is_the_pick_screens[FS_BODY_MAX == PP_SRC_MAX - 1 ? 1 : -1];	/* what is kept is offered */
#define IN_USE	"Entries of this file are switched on for a game. Switch them off under Patches and cheats on the game's page, then try again. Nothing was changed."
static game_t none;	/* the message box's second line is a game's name: none here */

static int there(const char *p)
{
	FILE *f = fopen(p, "rb");

	if (f)
		fclose(f);
	return f != NULL;
}

static void address_in(const char *path, char *out, int n)	/* "" = not set */
{
	char t[1024];
	FILE *f = fopen(path, "rb");
	size_t k = 0;

	if (f)
	{
		k = fread(t, 1, sizeof t - 1, f);
		fclose(f);
	}
	t[k] = 0;
	cs_file_line(t, out, n);
}

static void address(int kind, char *out, int n)
{
	address_in(addr_file[kind], out, n);
}

/* whole, read back, and only then in the old one's place. 0 = done */
static int keep(const char *path, const char *b, int n)
{
	const cl_ops ops = { gs_console.unlink, gs_console.rename, NULL };
	char in[320];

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

static int same_there(const char *path, const u8 *b, u32 len)
{
	FILE *f = fopen(path, "rb");
	size_t k;

	if (!f)
		return 0;
	k = fread(old, 1, sizeof old, f);
	fclose(f);
	return k == (size_t)len && !memcmp(old, b, k);
}

static int row_text(int kind, char *out, int n)
{
	char t[CS_TEXT + 80];
	cs_addr a;

	address(kind, t, sizeof t);
	if (cs_parse(t, &a))
	{
		snprintf(out, (size_t)n, "%s", t[0] ? "Not usable" : "Not set");
		return 0;
	}
	snprintf(out, (size_t)n, "%s", a.host);
	return 1;
}

int files_can_search(int kind)
{
	char v[80];

	return row_text(kind, v, sizeof v);
}

int files_row_text(char *out, int n)
{
	char v[80];
	int k = configs_row_text(v, sizeof v) + row_text(FS_PATCH, v, sizeof v) + row_text(FS_CHEAT, v, sizeof v);

	if (k)
		snprintf(out, (size_t)n, "%d of 3 set", k);
	else
		snprintf(out, (size_t)n, "None set");
	return k > 0;
}

static void type_address(int kind)
{
	char t[CS_TEXT + 80], f[CS_TEXT + 260];
	const char *why;
	cs_addr a;
	int had;

	address(kind, t, sizeof t);
	had = t[0] != 0;
	if (!had)	/* none yet: the keyboard starts from an address typed before (the other kind's, else the config files'), so one site
			 * needs one typing and at most its last part changed. Nothing is saved unless the keyboard is confirmed */
	{
		address(!kind, t, sizeof t);
		if (cs_parse(t, &a))
			address_in(CS_FILE, t, sizeof t);
		if (cs_parse(t, &a))
			t[0] = 0;
	}
	if (!strncmp(t, "https://", 8))
		memmove(t, t + 8, strlen(t + 8) + 1);
	t[CS_TEXT] = 0;
	while (tb_run(t, CS_TEXT + 1, box[kind], "https://"))
	{
		if (!t[0])
		{
			if (had)
				pu_message(&none, title[kind], gs_console.unlink(addr_file[kind]) ? "Could not remove the address." : "The address is removed.");
			return;
		}
		why = cs_parse(t, &a);
		if (why)
		{
			pu_message(&none, title[kind], why);
			continue;
		}
		snprintf(f, sizeof f, "# Prism asks this address for PS2 %ss. Delete this file to remove it.\n%s%s\n", noun[kind], strncasecmp(t, "https://", 8) ? "https://" : "", t);
		if (keep(addr_file[kind], f, (int)strlen(f)))
			pu_message(&none, title[kind], "Could not save the address.");
		return;
	}
}

static void note(const cs_addr *a, const char *file, int st, unsigned len, const char *verdict)
{
	FILE *f = fopen(CP_LOG, "ab");

	if (f && fseek(f, 0, SEEK_END) == 0 && ftell(f) > 65536)
	{
		fclose(f);
		f = fopen(CP_LOG, "wb");
	}
	if (!f)
		return;
	fprintf(f, "fetch %s from %s: %d, %u bytes, %s\n", file, a->host, st, len, verdict);
	fclose(f);
}

/* the site's clock, for its certificate. Under the limit set before */
static void site_time(const char *host)
{
	u64 now = net_time(host);

	https_time(now ? now : (u64)time(NULL));	/* a site with no plain web server gives no date: the console's clock */
}

/* the game's file on the console, "" = none known. 1 = it is there */
static int got_path(const game_t *g, int kind, char *p, int n)
{
	char v[GS_VMAX];

	p[0] = 0;
	if (!cfg_serial_ok(g->id))
		return 0;
	if (kind == FS_CHEAT)
		snprintf(p, (size_t)n, "%s/%s.cht", dir[kind], g->id);
	else if (gs_game_get(g, FS_KEY_PATCH, v, sizeof v) && !strchr(v, '/') && v[0] != '.' && strlen(v) < FS_NAME)
		snprintf(p, (size_t)n, "%s/%s", dir[kind], v);
	return p[0] && there(p);
}

int files_has(const game_t *g, int kind)
{
	char p[320];

	return got_path(g, kind, p, sizeof p);
}

/* the file to ask for. A patch file's name holds the program's checksum, so the game is read. 0 = file set; else m says why not */
static int which(const game_t *g, int kind, char *file, int fn, char *m, int n)
{
	unsigned crc = 0;

	if (kind == FS_PATCH && patches_game_crc(g, &crc))
	{
		snprintf(m, (size_t)n, "Could not read this game's program, so its patch file cannot be asked for.");
		return -1;
	}
	if (fs_file_name(kind, g->id, crc, file, fn) < 0)
	{
		snprintf(m, (size_t)n, "This game's serial is not one a file can be asked for by.");
		return -2;
	}
	return 0;
}

/* ASK_EMPTY: the site has a file with nothing Prism can use. ASK_INUSE: not asked, entries of the file on the console are on */
enum { ASK_SAVED, ASK_NONE, ASK_REFUSED, ASK_EMPTY, ASK_FAILED, ASK_NOT_KEPT, ASK_SAME, ASK_NOREAD, ASK_INUSE, ASK_N };

/* one game's file, asked for and kept. m: what to tell the player ("Saved." when it is) */
static int ask(const cs_addr *a, const game_t *g, int kind, const char *file, char *m, int n)
{
	char req[CS_TEXT + FS_NAME + 8], p[320];
	const char *why;
	u32 len = 0;
	int st, r, what = FS_OK;

	if (fs_request(a, file, req, sizeof req) < 0)
	{
		snprintf(m, (size_t)n, "The address is too long with the file's name.");
		return ASK_NOREAD;
	}
	st = https_req(a->host, req, 0, body, FS_BODY_MAX + 1, &len);
	if (st == 200)
		what = fs_accept(kind, (const char *)body, (int)len);
	why = fs_why(kind, what);
	snprintf(p, sizeof p, "%s/%s", dir[kind], file);
	r = st == 404 ? ASK_NONE : st != 200 ? ASK_FAILED : what == FS_EMPTY || what == FS_ENCRYPTED ? ASK_EMPTY : why ? ASK_REFUSED : same_there(p, body, len) ? ASK_SAME
		: gs_console.mkdir(dir[kind]) || keep(p, (const char *)body, (int)len) ? ASK_NOT_KEPT : ASK_SAVED;
	if ((r == ASK_SAVED || r == ASK_SAME) && kind == FS_PATCH && gs_game_set(g, FS_KEY_PATCH, file))
		r = ASK_NOT_KEPT;
	note(a, file, st, (unsigned)len, r == ASK_SAVED ? "kept" : r == ASK_SAME ? "the same as on the console" : r == ASK_REFUSED ? "refused" : r == ASK_EMPTY ? "nothing usable"
	     : r == ASK_NOT_KEPT ? "could not be saved" : "nothing kept");
	if (st == NO_TLS)
		snprintf(m, (size_t)n, "No secure connection: the site's https certificate was not accepted, or the connection broke off. Prism only uses https.");
	else if (st == TOO_SLOW)
		snprintf(m, (size_t)n, "The site did not answer in time.");
	else if (st < 0)
		snprintf(m, (size_t)n, "Could not get it: %s.", https_err(st));
	else if (st >= 300 && st < 400)
		snprintf(m, (size_t)n, "The site points to another address. Prism does not follow that.");
	else if (st == 404)
		snprintf(m, (size_t)n, kind == FS_PATCH ? "The site has no patch file for this version of %s." : "The site has no cheat file for %s.", g->id);
	else if (st != 200)
		snprintf(m, (size_t)n, "The site answered %d.", st);
	else if (why)
		snprintf(m, (size_t)n, "%s Nothing was kept.", why);
	else if (r == ASK_SAME)
		snprintf(m, (size_t)n, "The console has this file already.");
	else if (r == ASK_SAVED)
		snprintf(m, (size_t)n, "Saved.");
	else
		snprintf(m, (size_t)n, "Could not save the %s.", noun[kind]);
	return r;
}

static void fetch(const game_t *g, int kind)
{
	cardpop_row r[2];
	char t[CS_TEXT + 80], m[240], file[FS_NAME];
	const char *why;
	cs_addr a;
	int sel = 0, x;

	if (!cfg_serial_ok(g->id))
	{
		pu_message(g, title[kind], "This game's serial is not known, so no file can be asked for.");
		return;
	}
	address(kind, t, sizeof t);
	why = cs_parse(t, &a);
	if (why)
	{
		pu_message(g, title[kind], t[0] ? why : NO_ADDRESS);
		return;
	}
	if (kind == FS_PATCH)
		pu_wait(g, title[kind], "Reading the game...");
	if (which(g, kind, file, sizeof file, m, sizeof m))
	{
		pu_message(g, title[kind], m);
		return;
	}
	if (patches_file_in_use(file))	/* other bytes under this name would run in a start without a pick */
	{
		pu_message(g, title[kind], IN_USE);
		return;
	}
	memset(r, 0, sizeof r);	/* the site; the file, and small beside it where it is ("..." when long) */
	snprintf(r[0].name, sizeof r[0].name, "%s", a.host);
	snprintf(r[1].name, sizeof r[1].name, "%s", file);
	snprintf(r[1].info, sizeof r[1].info, "%.*s", (int)sizeof r[1].info - 1, a.path);
	if (strlen(a.path) >= sizeof r[1].info)
		strcpy(r[1].info + sizeof r[1].info - 4, "...");
	if (!pu_list(r, 2, &sel, "Ask this address?", g->shown, "X: fetch  " DOT "  Circle: back"))
		return;
	if (!net_online(m, sizeof m))
	{
		pu_message(g, title[kind], m);
		return;
	}
	pu_wait(g, title[kind], kind == FS_PATCH ? "Asking for the patch file..." : "Asking for the cheat file...");
	https_limit(40);	/* the date too; not the name lookup and the connect */
	site_time(a.host);
	x = ask(&a, g, kind, file, m, sizeof m);
	https_end();
	https_limit(0);
	if (x == ASK_SAVED)
		snprintf(m, sizeof m, "Saved. Nothing is on yet: switch its entries on under Patches and cheats on the game's page.");
	pu_message(g, title[kind], m);
}

void files_search(const game_t *g, int kind)
{
	int w;

	fetch(g, kind);
	for (w = 0; pad_buttons() && w < 120 && !gfx_dead; w++)
		gfx_present();
}

static void result(cardpop_row *r, int *n, const char *what, int count, int always)
{
	if (!count && !always)
		return;
	memset(&r[*n], 0, sizeof *r);
	snprintf(r[*n].name, sizeof r->name, "%s", what);
	snprintf(r[(*n)++].info, sizeof r->info, "%d", count);
}

/* every listed game (at[0..n-1], in games[P_PS2]) on one connection. A request has 20 s at most and the whole pass 60 s and 6 s a game
 * (a patch file's game is read first; https_limit's time: the name lookup and the connect come on top);
 * Circle, three failures in a row (a dead site, or one that has had enough) or a full disk end it */
static void fetch_all(int kind, const short *at, int n)
{
	static short who[MAX_GAMES];
	cardpop_row r[10];
	char t[CS_TEXT + 80], m[240], why_not[240] = "", file[FS_NAME];
	const char *why, *stop = "Done.";
	const game_t *g;
	cs_addr a;
	time_t end;
	int i, k, todo = 0, had = 0, no_id = 0, again, sel = 0, done = 0, row = 0, x, left, cnt[ASK_N] = { 0 };

	address(kind, t, sizeof t);
	why = cs_parse(t, &a);
	if (why)
	{
		pu_message(&none, title[kind], t[0] ? why : NO_ADDRESS);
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
		had += files_has(g, kind);
	}
	if (!todo)
	{
		pu_message(&none, title[kind], "No game in this list has a known serial, so no file can be asked for.");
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
		pu_message(&none, title[kind], m);
		return;
	}
	if (!again)	/* drop the ones that are there */
	{
		for (i = k = 0; i < todo; i++)
			if (!files_has(&games[P_PS2][who[i]], kind))
				who[k++] = who[i];
		todo = k;
	}
	pu_wait(&none, title[kind], "Asking the site...");
	end = time(NULL) + 60 + 6 * todo;
	https_limit(20);
	site_time(a.host);
	for (; done < todo && !gfx_dead; )
	{
		g = &games[P_PS2][who[done]];
		memset(r, 0, sizeof *r);
		snprintf(r[0].name, sizeof r->name, "Asking: %d of %d", done + 1, todo);
		pu_wait_hint(g, title[kind], r, "Hold Circle: stop");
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
		x = which(g, kind, file, sizeof file, m, sizeof m) ? ASK_NOREAD : patches_file_in_use(file) ? ASK_INUSE : ask(&a, g, kind, file, m, sizeof m);
		done++;
		cnt[x]++;
		row = x == ASK_FAILED ? row + 1 : 0;
		if (row == 3 || x == ASK_NOT_KEPT)
		{
			stop = row == 3 ? "Stopped: three failures in a row." : "Stopped: a file could not be saved.";
			snprintf(why_not, sizeof why_not, "%s", m);
			break;
		}
	}
	https_end();
	https_limit(0);
	if (why_not[0])
		pu_message(&none, title[kind], why_not);
	i = sel = 0;
	result(r, &i, "Saved", cnt[ASK_SAVED], 1);
	result(r, &i, "Not on the site", cnt[ASK_NONE], 1);
	result(r, &i, "Failed", cnt[ASK_REFUSED] + cnt[ASK_FAILED] + cnt[ASK_NOT_KEPT], 1);
	result(r, &i, "Nothing Prism can use", cnt[ASK_EMPTY], 0);
	result(r, &i, "Same as on the console", cnt[ASK_SAME], 0);
	result(r, &i, "In use, not asked", cnt[ASK_INUSE], 0);
	result(r, &i, "Game could not be read", cnt[ASK_NOREAD], 0);
	result(r, &i, "Had one already", again ? 0 : had, 0);
	result(r, &i, "No known serial", no_id, 0);
	result(r, &i, "Not asked", todo - done, 0);
	pu_list(r, i, &sel, title[kind], stop, "Circle: back");
}

static void one_game(const game_t *g, int kind)
{
	cardpop_row r[2];
	char p[320];
	int sel = 0;

	if (!cfg_serial_ok(g->id))
	{
		pu_message(g, title[kind], "This game's serial is not known, so no file can be asked for.");
		return;
	}
	if (got_path(g, kind, p, sizeof p))
	{
		memset(r, 0, sizeof r);
		snprintf(r[0].name, sizeof r[0].name, "Fetch it again");
		snprintf(r[1].name, sizeof r[1].name, "Remove it");
		if (!pu_list(r, 2, &sel, title[kind], g->shown, "X: choose  " DOT "  Circle: back"))
			return;
		if (sel)
		{
			if (patches_file_in_use(strrchr(p, '/') + 1))
				pu_message(g, title[kind], IN_USE);
			else if (gs_console.unlink(p))
				pu_message(g, title[kind], "Could not remove it.");
			else
			{
				if (kind == FS_PATCH)
					gs_game_set(g, FS_KEY_PATCH, NULL);
				pu_message(g, title[kind], kind == FS_PATCH ? "The fetched patch file is removed." : "The fetched cheat file is removed.");
			}
			return;
		}
	}
	fetch(g, kind);
}

static int game_text(const game_t *g, int kind, char *out, int n)
{
	int has = files_has(g, kind);

	snprintf(out, (size_t)n, "%s", has ? "Fetched" : "None");
	return has;
}

static void browse(int kind)
{
	static cardpop_row lst[MAX_GAMES + 2];
	static short at[MAX_GAMES + 2];
	const game_t *g;
	int i, n = 2, sel = 0;

	memset(lst, 0, sizeof lst);
	snprintf(lst[0].name, sizeof lst[0].name, "Your address");
	lst[0].glow = row_text(kind, lst[0].info, sizeof lst[0].info);
	snprintf(lst[1].name, sizeof lst[1].name, "Fetch for all my games");
	for (i = 0; i < n_games[P_PS2] && i < MAX_GAMES; i++)
	{
		g = &games[P_PS2][i];
		if (ne_route(model_family(chk.model), 1, g->kind, g->where, NULL) != NE_ROUTE_NE)
			continue;
		if (kind == FS_PATCH && g->where == WHERE_NET)
			continue;	/* its program cannot be read: no patch file can be told to be its */
		snprintf(lst[n].name, sizeof lst[n].name, "%s", g->shown);
		lst[n].glow = game_text(g, kind, lst[n].info, sizeof lst[n].info);
		at[n++] = (short)i;
	}
	while (!gfx_dead && pu_list(lst, n, &sel, title[kind], "From an address of your own", "X: choose  " DOT "  Circle: back"))
	{
		if (!sel)
		{
			type_address(kind);
			lst[0].glow = row_text(kind, lst[0].info, sizeof lst[0].info);
			continue;
		}
		if (sel == 1)
			fetch_all(kind, at + 2, n - 2);
		else
			one_game(&games[P_PS2][at[sel]], kind);
		for (i = 2; i < n; i++)	/* all of them: a game can be in the list twice */
			lst[i].glow = game_text(&games[P_PS2][at[i]], kind, lst[i].info, sizeof lst[i].info);
	}
}

void files_browse(void)
{
	cardpop_row r[3];
	int sel = 0, w;

	for (;;)
	{
		memset(r, 0, sizeof r);
		snprintf(r[0].name, sizeof r[0].name, "Config files (.CONFIG)");
		r[0].glow = configs_row_text(r[0].info, sizeof r[0].info);
		snprintf(r[1].name, sizeof r[1].name, "Patch files (.pnach)");
		r[1].glow = row_text(FS_PATCH, r[1].info, sizeof r[1].info);
		snprintf(r[2].name, sizeof r[2].name, "Cheat files (.cht)");
		r[2].glow = row_text(FS_CHEAT, r[2].info, sizeof r[2].info);
		if (gfx_dead || !pu_list(r, 3, &sel, TOP, "You type each address. Prism names no site.", "X: choose  " DOT "  Circle: back"))
			break;
		if (!sel)
			configs_browse();
		else
			browse(sel - 1);
	}
	for (w = 0; pad_buttons() && w < 120 && !gfx_dead; w++)
		gfx_present();
}
#endif
