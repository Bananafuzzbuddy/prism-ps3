/* 0.97 test (Bananafuzzbuddy 12-17, through the manager): at a PS2 start, which part of a 32 MB card the game sees (vmcbank.h).
 * Shown only when the hard disk holds a complete 32 MB card; otherwise nothing changes (slot 1 as the XMB set it).
 * The choice goes into slot 1 of the start block (ps2cap.h ps2cap_card_set) and is remembered per game in
 * CP_FILE. First choice: the remembered part; else the part with the game's newest save; else the XMB's card.
 * Never a lock: the player can always pick another part or the XMB's card. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sysutil/sysutil.h>
#include "cardpick.h"
#include "vmc.h"
#include "vmcbank.h"
#include "ps2cap.h"
#include "ne_direct.h"
#include "gfx.h"
#include "look.h"
#include "pad.h"
#include "screens.h"
#include "check.h"
#include "netcopy.h"	/* 0.97 test 3: network settings onto the chosen part */
#include "ne_prism.h"
#include <unistd.h>
#include "gamesetio.h"	/* 0.97 test 4: the choice lives in the game's settings file */
#include "cardpop.h"	/* 0.97 test 8: the popup */
#include "dnspre.h"	/* 0.97 test 9: the Server row */
#include "cardpend.h"	/* 0.98 item 24: the card's network writes wait for the Circle window */
#include "card32.h"	/* the true 32 MB card (one file): where a game may get it */
#include "ne_gate.h"	/* ne_route: is this start one through Prism's netemu route */
#include "card2.h"	/* 0.99: slot 2's card, per game */

#define CP_FILE		"/dev_hdd0/game/PRSM00001/USRDIR/card_pick.txt"	/* "<game key>\t<card file or ->\n" */
#define CP_MAX		(MC_CARDS + 1)	/* 0.97 test 8: every PS2 card (8 MB cards and each 32 MB card's parts), then the XMB's card */

static vmc_bank_info cp[CP_MAX + 1];	/* + the "Ask at start" row (0.97 test 4), all zero */
static char cp_base[CP_MAX][64];	/* a part's card name ("SOCOM"), or an 8 MB card's own name */
static int cp_part[CP_MAX];		/* 1..4 for a part of a 32 MB card, 0 for an 8 MB card */
static unsigned char cp_read[CP_MAX];	/* 0.97 test 8: read whole (free space and this game's save known) */
/* the true 32 MB card (vmc.h): cp_big = this row is one; cp_no = why it cannot be chosen now (0 = it can):
 * a card32.h state, or CP_NO_SLOT2 = the XMB has the same file in slot 2 (netemu would mix two saves) */
static unsigned char cp_big[CP_MAX + 1], cp_no[CP_MAX + 1];	/* + the "Ask at start" row */
#define CP_NO_SLOT2	100
static char cp_xmb2[0x81];
static cardpop_row cp_rows[CP_MAX + 1];
static int cp_n;
static card_t cp_card;

static void key_of(const game_t *g, char *k, int n)
{
	snprintf(k, (size_t)n, "%s%s", g->kind == KIND_OPL ? "OPL:" : "", g->id[0] && g->kind != KIND_OPL ? g->id : g->name);
}

/* the remembered card file for this game ("-" = the XMB's card), "" none */
static void remembered(const game_t *g, const char *key, char *out, int n)
{
	FILE *f;
	char ln[400];
	size_t kl = strlen(key);

	out[0] = 0;
	if (gs_game_get(g, "card", out, n) || !gs_old_live())
		return;	/* 0.97 test 4: card_pick.txt only until the one-time move has worked */
	f = fopen(CP_FILE, "r");
	if (!f)
		return;
	while (fgets(ln, sizeof ln, f))
		if (!strncmp(ln, key, kl) && ln[kl] == '\t')
		{
			char *v = ln + kl + 1;

			v[strcspn(v, "\r\n")] = 0;
			snprintf(out, (size_t)n, "%s", v);
		}
	fclose(f);
}

/* 0.97 test 4: only the game's settings file is written now (card_pick.txt stays as it was, for a downgrade) */
static void remember(const game_t *g, const char *file)
{
	if (gs_game_set(g, "card", file))
	{
		FILE *f = fopen("/dev_hdd0/tmp/prism_cardpick.log", "a");

		if (f)
		{
			fprintf(f, "card choice for %s not saved\n", g->id[0] ? g->id : g->name);
			fclose(f);
		}
	}
}

static void sheet(float x0, float y0, float x1, float y1)
{
	rect(LX0, 0.0f, LX1, 448.0f, RGBA(0x02, 0x04, 0x0C, 0x58));
	rect(x0, y0, x1, y1, RGBA(0x0D, 0x14, 0x33, 0x80));
	frame_rect(x0, y0, x1, y1, 1.0f, LINE);
	spectrum_bar(x0, x1, y0, 2.0f, 6, 0x80);
}

static int cp_ask = -1;	/* 0.97 test 4: from the game's page, one more row: "Ask at start" (index cp_n) */

/* 0.97 test 8: a row's two texts (the popup, cardpop.h) */
static void cp_row(int i, const char *xmb1, cardpop_row *r)
{
	memset(r, 0, sizeof *r);
	if (i == cp_ask)
	{
		snprintf(r->name, sizeof r->name, "Ask at start");
		snprintf(r->info, sizeof r->info, "this list at every start");
	}
	else if (!cp[i].file[0])
	{
		snprintf(r->name, sizeof r->name, "The XMB's card");
		snprintf(r->info, sizeof r->info, "%s", xmb1[0] ? xmb1 : "as set at the XMB");
	}
	else
	{
		if (cp_part[i])
			snprintf(r->name, sizeof r->name, "%s  " DOT "  part %d", cp_base[i], cp_part[i]);
		else
			snprintf(r->name, sizeof r->name, "%s", cp_base[i]);
		if (cp_no[i])
		{
			snprintf(r->info, sizeof r->info, "%s", cp_no[i] == CP_NO_SLOT2 ? "32 MB card: it is also the XMB's card for slot 2" : card32_why(cp_no[i]));
			r->grey = 1;
		}
		else if (!cp[i].ok)
		{
			snprintf(r->info, sizeof r->info, "cannot be read");
			r->grey = 1;
		}
		else if (cp_read[i] && cp[i].has_game)
		{
			snprintf(r->info, sizeof r->info, "this game's save %s", cp[i].newest);
			r->glow = 1;
		}
		else if (cp_read[i])
			snprintf(r->info, sizeof r->info, "%d KB free", cp[i].free_kb);
		else
			snprintf(r->info, sizeof r->info, "%s", cp_part[i] || cp_big[i] ? "32 MB card" : "8 MB card");
	}
}

/* the popup over the game page (from the page) or the backdrop (at a start) */
static void draw(const game_t *g, int sel, int top, const char *xmb1)
{
	int i, rows = cp_n + (cp_ask >= 0);

	if (cp_ask >= 0)
		ui_draw();
	else
		backdrop();
	for (i = top; i < rows && i < top + CARDPOP_ROWS; i++)
		cp_row(i, xmb1, &cp_rows[i]);
	cardpop_draw(cp_rows, rows, sel, top, "Memory card for this game", g->shown,
		cp_ask >= 0 ? "X keeps this for the game  " DOT "  Circle: back" : "X starts with this card  " DOT "  Circle: not now");
	gfx_present();
}

/* 0.97 test 3 (Bananafuzzbuddy 12-17: SOCOM II online on part 2 said "settings not set up"). Auto (decided 12-17): when the
 * chosen part has no BWNETCNF, copy one onto it before the game starts (netcopy.h). One line to CP_LOG; the
 * STARTING line says what was copied. Only with the PS2 network adapter on (netemu: Settings; the BC models: always). */
#define CP_LOG	"/dev_hdd0/tmp/prism_cardpick.log"
static char cp_names[NETCOPY_SRC_MAX][80];

static void cp_log(const char *ln)
{
	FILE *f = fopen(CP_LOG, "a");

	if (f)
	{
		fprintf(f, "%s\n", ln);
		fclose(f);
	}
}

static void net_to_part(const game_t *g, const char *last, const char *xmb1, const char *part, int k)
{
	const char *all[NETCOPY_SRC_MAX], *src[NETCOPY_SRC_MAX];
	char used[80], why[160], ln[400], say[160];
	int i, na = 0, n, r;

	if (chk.nonbc && !ne_online_on())
		return;
	for (i = 0; i < n_cards && na < NETCOPY_SRC_MAX; i++)
		if (!cards[i].ps1)
		{
			snprintf(cp_names[na], sizeof cp_names[na], "%s.VM2", cards[i].name);
			all[na] = cp_names[na];
			na++;
		}
	n = netcopy_order(part, last, xmb1, all, na, src, NETCOPY_SRC_MAX);
	progress(g, "STARTING", g->shown, 0.25f, "Network settings on the card part");
	r = netcopy(VMC_DIR, part, src, n, used, sizeof used, why, sizeof why);
	netcopy_line(ln, sizeof ln, used, part, r, why);
	cp_log(ln);
	if (r == NETCOPY_COPIED)
		snprintf(say, sizeof say, "Network settings copied to part %d (backup kept)", k);
	else if (r == NETCOPY_FULL)
		snprintf(say, sizeof say, "Part %d is full: network settings not copied", k);
	else if (r == NETCOPY_FAILED)
		snprintf(say, sizeof say, "Network settings not copied to part %d: %s", k, why);
	else
		return;	/* had one, or no card has any: nothing to say */
	progress(g, "STARTING", g->shown, 0.3f, say);
	usleep(r == NETCOPY_COPIED ? 1500000 : 2500000);	/* long enough to read */
}

static char cp_xmb1[0x81];

/* 0.97 test 4: the hard disk's cards and the XMB's card into cp[]; the number of 32 MB cards (0 = none).
 * 0.97 test 8 (Bananafuzzbuddy 12-18: every card, and no loading screen): every PS2 card from the folder's LIST (no card is
 * read), each 8 MB card and each part of each 32 MB card, A-Z. read = also read the 32 MB parts whole, for the first
 * choice (the part with the game's newest save) at a first start: only then the "Reading" line shows. */
static int cp_scan(const game_t *g, int read)
{
	int i, groups = 0;

	vmc_load_all();	/* lists the folder: no card is read */
	for (i = 0; i < n_cards; i++)
		if (cards[i].bank == 1)
			groups++;
	if (read && groups)
		progress(g, "ONE MOMENT", g->shown, 0.2f, "Reading the 32 MB memory cards");
	cp_n = 0;
	for (i = 0; i < n_cards && cp_n < CP_MAX - 1; i++)
	{
		vmc_bank_info *p = &cp[cp_n];
		int s;

		if (cards[i].ps1 || strlen(cards[i].name) + 5 > sizeof p->file)
			continue;	/* a PS1 card, or a name too long for a slot's file name here (left out, never cut) */
		memset(p, 0, sizeof *p);
		cp_read[cp_n] = 0;
		snprintf(p->file, sizeof p->file, "%s.VM2", cards[i].name);
		cp_big[cp_n] = (unsigned char)vmc_listed32(i);	/* the file's size and mark: the card is not read */
		cp_no[cp_n] = 0;
		if (cards[i].bank)
			cp_part[cp_n] = vmc_bank_part(cards[i].name, cp_base[cp_n], sizeof cp_base[cp_n]);
		else
		{
			cp_part[cp_n] = 0;
			snprintf(cp_base[cp_n], sizeof cp_base[cp_n], "%s", cards[i].name);
		}
		p->ok = 1;	/* listed; a saved choice is read before a start (cp_check) */
		if (read && cards[i].bank)
		{
			cp_read[cp_n] = 1;
			p->ok = 0;
			if (vmc_load(&cp_card, cards[i].path) == 0)
			{
				p->ok = 1;
				p->free_kb = cp_card.free_kb;
				for (s = 0; s < cp_card.n; s++)
					if (g->kind != KIND_OPL && vmc_bank_save_is_game(cp_card.saves[s].dir, g->id))
					{
						p->has_game = 1;
						if (strcmp(cp_card.saves[s].when, p->newest) > 0)
							snprintf(p->newest, sizeof p->newest, "%s", cp_card.saves[s].when);
					}
			}
			vmc_free(&cp_card);
		}
		cp_n++;
	}
	memset(&cp[cp_n], 0, sizeof cp[cp_n]);	/* the XMB's card: file "" */
	cp_part[cp_n] = 0;
	cp_read[cp_n] = 0;
	cp_big[cp_n] = cp_no[cp_n] = 0;
	cp_n++;
	memset(&cp[cp_n], 0, sizeof cp[cp_n]);	/* the "Ask at start" row, when shown */
	cp_big[cp_n] = cp_no[cp_n] = 0;
	if ((chk.nonbc ? ne_direct_slots(cp_xmb1, cp_xmb2) : ps2cap_xmb_slots(cp_xmb1, cp_xmb2)) != 0)
		cp_xmb1[0] = cp_xmb2[0] = 0;
	/* a true 32 MB card can be chosen only where a game can use it (card32.h), and never while the XMB has the
	 * same file in slot 2: a row that cannot be chosen is grey and says why; a saved choice of it falls back to
	 * the default for that start, as an unreadable card does */
	for (i = 0; i < cp_n; i++)
		if (cp_big[i])
		{
			cp_no[i] = (unsigned char)card32_for_start(chk.nonbc, chk.hen, chk.ne, ne_prism_exact(),
				ne_route(model_family(chk.model), 1, g->kind, g->where, NULL) == NE_ROUTE_NE);
			if (!cp_no[i] && cp_xmb2[0] && !strcasecmp(cp[i].file, cp_xmb2))
				cp_no[i] = CP_NO_SLOT2;
			if (cp_no[i])
				cp[i].ok = 0;
		}
	return groups;
}

/* 0.97 test 8: a saved card, read once before its start (as test 4 did for every part): usable or not */
static void cp_check(int i)
{
	char path[256];

	if (i < 0 || i >= cp_n || !cp[i].file[0] || cp_read[i] || cp_no[i])
		return;	/* (cp_no: a 32 MB card that cannot be used here stays "not ok") */
	snprintf(path, sizeof path, "%s/%s", VMC_DIR, cp[i].file);
	if (cp_big[i])
		cp[i].ok = vmc_file_is32(path);	/* its size and mark, looked at again: 34 MB are not read for a yes or no */
	else
	{
		cp[i].ok = vmc_load(&cp_card, path) == 0;
		vmc_free(&cp_card);
	}
	cp_read[i] = 1;
}

/* the row of a saved choice ("-" = the XMB's card, "ask" = the Ask row); -1 = not in the list */
static int cp_find(const char *want)
{
	int i;

	if (!want[0])
		return -1;
	if (!strcmp(want, "ask"))
		return cp_ask;
	/* 0.99: the saved spelling first: two files may differ in case alone (hand copies), and each is its own card */
	for (i = 0; i < cp_n; i++)
		if (cp[i].file[0] ? !strcmp(cp[i].file, want) : !strcmp(want, "-"))
			return i;
	for (i = 0; i < cp_n; i++)
		if (cp[i].file[0] && !strcasecmp(cp[i].file, want))
			return i;
	return -1;
}

static int cp_default(void)
{
	int sel = vmc_bank_suggest(cp, cp_n);

	return sel >= 0 ? sel : cp_n - 1;
}

/* the sheet; the row chosen, or -1 = Circle / Triangle */
static int cp_sheet(const game_t *g, int sel)
{
	int rows = cp_n + (cp_ask >= 0), top = cardpop_top(sel, 0, rows);
	unsigned before = pad_buttons();

	for (;;)
	{
		unsigned now = pad_buttons(), hit = now & ~before;

		before = now;
		sysUtilCheckCallback();
		frame++;
		if (gfx_dead)
			return -1;
		if (hit & PAD_UP)
			sel = sel ? sel - 1 : rows - 1;
		if (hit & PAD_DOWN)
			sel = sel < rows - 1 ? sel + 1 : 0;
		top = cardpop_top(sel, top, rows);	/* 0.97 test 8 */
		if (hit & (PAD_CIRCLE | PAD_TRIANGLE))
			return -1;
		if ((hit & PAD_CROSS) && (sel == cp_ask || cp[sel].ok || !cp[sel].file[0]))
			return sel;
		draw(g, sel, top, cp_xmb1);
	}
}

static const char *cp_saved_as(int i)
{
	return i == cp_ask ? "ask" : cp[i].file[0] ? cp[i].file : "-";
}

/* ---- 0.97 test 9: the Server row (lr/game_settings/SPEC_dns_preset_row.md, dnspre.h) ----
 * The game's "server=" names a preset. At start, after the network copy, the chosen card gets a setting of that name
 * (dp_apply: ADDED once, then READY with nothing written). The player picks it in the game's own network list: Prism
 * cannot choose it inside the game. Only with the PS2 network adapter on, as netcopy. */
#define DP_FILE	"/dev_hdd0/game/PRSM00001/USRDIR/dns_servers.txt"	/* optional: replaces the built-in table */
static int dp_loaded;

static void dp_ready(void)
{
	if (!dp_loaded)
	{
		dp_load(DP_FILE);
		dp_loaded = 1;
	}
}

/* 0.99: the NETWORK page's server list (dnsfind.c) reads the same table */
void server_table_ready(void)
{
	dp_ready();
}

/* 0.98 L1 (resume/PLAN_1.00_dns_auto_2026-12-20.md; Bananafuzzbuddy 12-20: Auto ON by default). The game's "server=" is "Auto"
 * (or not there: the default), "Off" (the 0.97 behaviour with nothing chosen: nothing written), or a preset's name.
 * Auto = the table's server for this game (dnspre.c dp_suggest: the game lines, then the presets' lists), if any.
 * want[] gets the preset's name to use; returns 1 = a preset to put on the card, 0 = none; *autom = 1 if by Auto */
#define DP_AUTO	"Auto"
#define DP_OFF	"Off"
static int server_want(const game_t *g, char *want, int n, int *autom)
{
	char now[DP_NAME + 8];
	int sug;

	*autom = 0;
	dp_ready();
	if (gs_game_get(g, "server", now, sizeof now) && strcmp(now, DP_AUTO))
	{
		if (!strcmp(now, DP_OFF))
			return 0;
		snprintf(want, (size_t)n, "%s", now);
		return 1;
	}
	sug = dp_suggest(g->id);
	if (sug < 0)
		return 0;
	snprintf(want, (size_t)n, "%s", dp_get(sug)->name);
	*autom = 1;
	return 1;
}

static void server_to_card(const game_t *g, int sel)
{
	char want[DP_NAME + 8], first[64], why[160], card[96], say[300], ln[400];
	int k, r, autom;

	if (chk.nonbc && !ne_online_on())
		return;
	if (!server_want(g, want, sizeof want, &autom))
		return;	/* 0.98: Off, or Auto with no server known for this game */
	k = dp_find(want);
	if (cp_part[sel])
		snprintf(card, sizeof card, "%s part %d", cp_base[sel], cp_part[sel]);
	else
		snprintf(card, sizeof card, "%s", cp_base[sel]);
	if (k < 0)
	{
		snprintf(say, sizeof say, "Server \"%s\" is no longer in the list: nothing written", want);
		r = DP_FAILED;
	}
	else
	{
		progress(g, "STARTING", g->shown, 0.32f, "Network: the server's setting on the card");
		r = dp_apply(VMC_DIR, cp[sel].file, k, ui_now_s, first, sizeof first, why, sizeof why);
		if ((r == DP_ADDED || r == DP_FIXED) && autom)
			snprintf(say, sizeof say, "Network: %s " DOT " setting \"%s\" (automatic). In the game, choose %s.", card, want, want);
		else if (r == DP_ADDED || r == DP_FIXED || r == DP_READY)
			snprintf(say, sizeof say, "Network: %s " DOT " setting \"%s\"", card, want);
		else if (r == DP_ROUTER_FIRST)
			snprintf(say, sizeof say, "Network: %s " DOT " setting \"%s\"", card, first);
		else
			dp_say(say, sizeof say, r, want, card, first, why);
	}
	snprintf(ln, sizeof ln, "server: %s%s -> %s: r %d %s", want, autom ? " (auto)" : "", cp[sel].file, r, why);
	cp_log(ln);
	progress(g, "STARTING", g->shown, 0.34f, say);
	usleep(r == DP_READY || r == DP_ROUTER_FIRST ? 800000 : r == DP_ADDED || r == DP_FIXED ? 1800000 : 2500000);
}

/* the game page's Server popup: 0.98: Auto first, every preset (the table's one marked), Off last. 0 saved, -1 back,
 * -2 not saved */
static cardpop_row dp_rows[DP_MAX + 2];

int server_choose(const game_t *g)
{
	char now[DP_NAME + 8];
	int n, np, sel, top, i, sug;
	unsigned before = pad_buttons();

	dp_ready();
	np = dp_count();
	n = np + 2;
	sug = dp_suggest(g->id);
	if (!gs_game_get(g, "server", now, sizeof now) || !strcmp(now, DP_AUTO))
		sel = 0;
	else if (!strcmp(now, DP_OFF))
		sel = n - 1;
	else
		sel = dp_find(now) >= 0 ? 1 + dp_find(now) : 0;
	memset(dp_rows, 0, sizeof dp_rows);
	if (sug >= 0)
		snprintf(dp_rows[0].name, sizeof dp_rows[0].name, "Auto: %s", dp_get(sug)->name);
	else
		snprintf(dp_rows[0].name, sizeof dp_rows[0].name, "Auto");
	snprintf(dp_rows[0].info, sizeof dp_rows[0].info, "%s", sug >= 0 ? "the server known for this game" : "no server known for this game yet");
	dp_rows[0].glow = 1;
	for (i = 0; i < np; i++)
	{
		const dp_preset *p = dp_get(i);

		snprintf(dp_rows[1 + i].name, sizeof dp_rows[1 + i].name, "%s", p->name);
		snprintf(dp_rows[1 + i].info, sizeof dp_rows[1 + i].info, "%s", p->dns1[0] ? p->dns1 : "the router's DNS");
	}
	snprintf(dp_rows[n - 1].name, sizeof dp_rows[n - 1].name, "Off");
	snprintf(dp_rows[n - 1].info, sizeof dp_rows[n - 1].info, "nothing is added to the card");
	top = cardpop_top(sel, 0, n);
	for (;;)
	{
		unsigned b = pad_buttons(), hit = b & ~before;

		before = b;
		sysUtilCheckCallback();
		frame++;
		if (gfx_dead)
			return -1;
		if (hit & PAD_UP)
			sel = sel ? sel - 1 : n - 1;
		if (hit & PAD_DOWN)
			sel = sel < n - 1 ? sel + 1 : 0;
		top = cardpop_top(sel, top, n);
		if (hit & (PAD_CIRCLE | PAD_TRIANGLE))
			return -1;
		if (hit & PAD_CROSS)
			return gs_game_set(g, "server", sel == 0 ? DP_AUTO : sel == n - 1 ? DP_OFF : dp_get(sel - 1)->name) ? -2 : 0;
		ui_draw();
		cardpop_draw(dp_rows, n, sel, top, "Online server for this game", g->shown,
			"X keeps this for the game  " DOT "  Circle: back");
		gfx_present();
	}
}

/* the row's value, from the game's settings file only; 1 = chosen (not the default) */
int server_row_text(const game_t *g, char *out, int n)
{
	char now[DP_NAME + 8];
	int sug;

	if (gs_game_get(g, "server", now, sizeof now) && strcmp(now, DP_AUTO))
	{
		snprintf(out, (size_t)n, "%s", now);	/* a preset's name, or "Off" */
		return 1;
	}
	dp_ready();
	sug = dp_suggest(g->id);
	if (sug >= 0)
		snprintf(out, (size_t)n, "Auto: %s", dp_get(sug)->name);	/* 0.98 L1 */
	else
		snprintf(out, (size_t)n, "Auto: none known");
	return 0;
}

/* 0.97 test 4 (DESIGN_per_game_settings.md section 6): at start, the game's saved choice is used with no sheet.
 * "Ask at start" shows the sheet every time. A game with nothing saved shows it once and the answer is saved.
 * A saved part that can no longer be used (gone, unreadable): the default rule for this start, said on the
 * STARTING screen; the saved choice is kept (the card may come back). */
static cardpend_t cp_pend;	/* 0.98 item 24: card_pick's network writes, waiting for the Circle window (cardpend.h) */

void card_pick_drop(void)
{
	cardpend_clear(&cp_pend);
}

void card_pick_commit(const game_t *g)
{
	char want[80];
	int sel;

	if (!cardpend_take(&cp_pend, g->path, cp_n, &sel, want, (int)sizeof want))
		return;
	if (cp[sel].file[0] && cp[sel].ok && cp_part[sel])
		net_to_part(g, want, cp_xmb1, cp[sel].file, cp_part[sel]);	/* 0.97 test 3 (a part of a 32 MB card only, as before) */
	if (cp[sel].file[0] && cp[sel].ok)
		server_to_card(g, sel);	/* 0.97 test 9 */
}

/* ---- 0.99: slot 2 (card2.h) ----
 * The game's "card2=". Slot 1's rules above are not touched. No start asks about slot 2; a choice that cannot be used
 * at this start is said on the STARTING screen and in CP_LOG, and the saved choice is kept (the card may come back). */

/* the card32.h state of a true 32 MB card at this game's start, 0 = it can be used (the same call as cp_scan's) */
static int c2_big_no(const game_t *g)
{
	return card32_for_start(chk.nonbc, chk.hen, chk.ne, ne_prism_exact(),
		ne_route(model_family(chk.model), 1, g->kind, g->where, NULL) == NE_ROUTE_NE);
}

/* a card file's name as the rows show it: "SOCOM part 2", or the name without .VM2 */
static void c2_name(const char *file, char *out, int n)
{
	char base[0x88], nm[0x88];	/* a slot's file name is 0x7F letters at most: never cut here */
	int part;

	snprintf(nm, sizeof nm, "%s", file);
	if (strlen(nm) > 4 && !strcasecmp(nm + strlen(nm) - 4, ".VM2"))
		nm[strlen(nm) - 4] = 0;
	part = vmc_bank_part(nm, base, sizeof base);
	if (part > 0)
		snprintf(out, (size_t)n, "%s part %d", base, part);
	else
		snprintf(out, (size_t)n, "%s", nm);
}

/* at a start, after slot 1 is decided (ps2cap_card_get: "" = the XMB's card, cp_xmb1) and cp_scan has listed the cards */
static void card2_ready(const game_t *g)
{
	char want[80], nm[96], say[200];
	const char *s1 = ps2cap_card_get(), *file;
	int i, why;

	ps2cap_card2_set(C2_XMB, NULL);
	if (!gs_game_get(g, CARD2_KEY, want, sizeof want))
		want[0] = 0;
	if (card2_mode(want) != C2_FILE)
	{
		ps2cap_card2_set(card2_mode(want), NULL);
		return;
	}
	i = cp_find(want);
	if (i >= 0 && !cp[i].file[0])
		i = -1;	/* (the XMB's row: never a file's name) */
	why = card2_why(want, i >= 0, s1[0] ? s1 : cp_xmb1, i >= 0 && cp_big[i] ? c2_big_no(g) : 0);
	file = i >= 0 ? cp[i].file : want;	/* the file's own spelling, as slot 1 hands it over (the disk tells cases apart) */
	ps2cap_card2_set(card2_fallback(why), file);
	if (why == C2_OK)
		return;
	c2_name(file, nm, sizeof nm);
	snprintf(say, sizeof say, why == C2_SAME ? "Slot 2 is empty: %s is slot 1's card"
		: why == C2_GONE ? "Slot 2 left to the XMB: %s is not there"
		: "Slot 2 left to the XMB: %s cannot be used", nm);
	cp_log(say);
	progress(g, "STARTING", g->shown, 0.23f, say);
	usleep(2500000);	/* long enough to read */
}

int card_pick(const game_t *g)
{
	char key[200], want[80], say[200];
	int sel;

	int groups;

	card_pick_drop();	/* 0.98 item 24: a note from a start that did not happen is never used for this one */
	ps2cap_card_set("");
	ps2cap_card2_set(C2_XMB, NULL);	/* 0.99: slot 2 as the XMB set it until card2_ready says otherwise */
	cp_ask = -1;
	groups = cp_scan(g, 0);	/* 0.97 test 8: the list only; the saved card alone is read (cp_check) */
	key_of(g, key, sizeof key);
	remembered(g, key, want, sizeof want);
	if (!groups && (!want[0] || !strcmp(want, "-")))
	{
		card2_ready(g);	/* 0.99: slot 2 has its own choice, whatever slot 1's is */
		return 0;	/* no 32 MB card and nothing else chosen: the start is as it always was */
	}
	sel = strcmp(want, "ask") ? cp_find(want) : -1;
	cp_check(sel);
	if (sel >= 0 && (cp[sel].ok || !cp[sel].file[0]))
	{
		if (cp[sel].file[0] && cp_part[sel])
			snprintf(say, sizeof say, "Card %s part %d", cp_base[sel], cp_part[sel]);
		else if (cp[sel].file[0])
			snprintf(say, sizeof say, "Card %s", cp_base[sel]);	/* 0.97 test 8: an 8 MB card */
		else
			snprintf(say, sizeof say, "The XMB's card");
		progress(g, "STARTING", g->shown, 0.22f, say);
	}
	else if (want[0] && strcmp(want, "ask"))
	{
		sel = cp_default();
		if (cp[sel].file[0] && cp_part[sel])
			snprintf(say, sizeof say, "%s cannot be used: card %s part %d this time", want, cp_base[sel], cp_part[sel]);
		else if (cp[sel].file[0])
			snprintf(say, sizeof say, "%s cannot be used: card %s this time", want, cp_base[sel]);
		else
			snprintf(say, sizeof say, "%s cannot be used: the XMB's card this time", want);
		cp_log(say);
		progress(g, "STARTING", g->shown, 0.22f, say);
		usleep(2500000);	/* long enough to read */
	}
	else
	{
		/* "Ask at start", or nothing saved yet (then the answer is kept: the sheet comes once) */
		int ask = !strcmp(want, "ask");

		if (!groups && !ask)
		{
			card2_ready(g);	/* 0.99 */
			return 0;	/* nothing saved and no 32 MB card: no question, as before */
		}
		if (groups)
			cp_scan(g, 1);	/* 0.97 test 8: the parts read only here, for the first choice (newest save) */
		sel = cp_find(want);
		if (sel < 0 || sel == cp_ask)
			sel = cp_default();
		sel = cp_sheet(g, sel);
		if (sel < 0)
			return -1;
		if (!ask)
			remember(g, cp_saved_as(sel));
	}
	ps2cap_card_set(cp[sel].file);
	/* 0.98 item 24: nothing is written to the card here any more: noted, and done by card_pick_commit after the Circle window */
	if (cp[sel].file[0] && cp[sel].ok)
		cardpend_set(&cp_pend, g->path, sel, want);
	card2_ready(g);	/* 0.99: slot 2, now that slot 1's card is known */
	return 0;
}

/* 0.97 test 4: the game page's card row. 1 = no 32 MB card here; -1 = back, nothing changed; -2 = not saved; 0 = saved */
int card_choose(const game_t *g)
{
	char key[200], want[80];
	int sel, r;

	cp_ask = -1;
	cp_scan(g, 0);	/* 0.97 test 8: no card read: the popup opens at once */
	if (cp_n <= 1)
		return 1;	/* no PS2 card on the hard disk */
	cp_ask = cp_n;
	key_of(g, key, sizeof key);
	remembered(g, key, want, sizeof want);
	sel = cp_find(want);
	if (sel < 0)
		sel = cp_default();
	sel = cp_sheet(g, sel);
	if (sel < 0)
	{
		cp_ask = -1;
		return -1;
	}
	r = gs_game_set(g, "card", cp_saved_as(sel)) ? -2 : 0;
	cp_ask = -1;
	return r;
}

/* 0.97 test 4: the card row's value, from the game's settings file only (no card is read) */
void card_row_text(const game_t *g, char *out, int n)
{
	char want[80], key[200], base[VMC_NAME_MAX + 8], nm[VMC_NAME_MAX + 8];
	int part;

	key_of(g, key, sizeof key);
	remembered(g, key, want, sizeof want);
	if (!want[0])
		snprintf(out, (size_t)n, "Asked at the first start");
	else if (!strcmp(want, "ask"))
		snprintf(out, (size_t)n, "Ask at start");
	else if (!strcmp(want, "-"))
		snprintf(out, (size_t)n, "The XMB's card");
	else
	{
		snprintf(nm, sizeof nm, "%s", want);
		if (strlen(nm) > 4 && !strcasecmp(nm + strlen(nm) - 4, ".VM2"))
			nm[strlen(nm) - 4] = 0;
		part = vmc_bank_part(nm, base, sizeof base);
		if (part > 0)
			snprintf(out, (size_t)n, "%s part %d", base, part);
		else
			snprintf(out, (size_t)n, "%s", nm);
	}
}

/* 0.99 (card2.h): the game page's slot 2 row. Every PS2 card on the hard disk (the list only: no card is read), then
 * "The XMB's card" (the default), then "No card". Grey: the card that is this game's slot 1 card as far as it is known
 * now (a saved file, or the XMB's slot 1 card when slot 1 is left to the XMB: chosen so, or nothing saved and no
 * four-part 32 MB card on the disk, when card_pick asks nothing), and a true 32 MB card where this game
 * cannot use one. What is not known here ("Ask at start") is caught at the start (card2_ready). */
static cardpop_row c2_rows[CP_MAX + 1];

int card2_choose(const game_t *g)
{
	char key[200], want[80], want1[80];
	const char *s1;
	int n, sel, top, i, bigno, groups;
	unsigned before = pad_buttons();

	cp_ask = -1;
	groups = cp_scan(g, 0);
	if (cp_n <= 1)
		return 1;	/* no PS2 card on the hard disk */
	n = cp_n + 1;	/* the cards, the XMB's card (row cp_n - 1), "No card" (row cp_n) */
	key_of(g, key, sizeof key);
	remembered(g, key, want1, sizeof want1);
	s1 = !strcmp(want1, "-") || (!want1[0] && !groups) ? cp_xmb1 : want1[0] && strcmp(want1, "ask") ? want1 : "";
	bigno = c2_big_no(g);
	if (!gs_game_get(g, CARD2_KEY, want, sizeof want))
		want[0] = 0;
	memset(c2_rows, 0, sizeof c2_rows);
	for (i = 0; i < cp_n - 1; i++)
	{
		cardpop_row *r = &c2_rows[i];
		const int why = card2_why(cp[i].file, 1, s1, cp_big[i] ? bigno : 0);

		if (cp_part[i])
			snprintf(r->name, sizeof r->name, "%.70s  " DOT "  part %d", cp_base[i], cp_part[i]);
		else
			snprintf(r->name, sizeof r->name, "%.95s", cp_base[i]);
		r->grey = why != C2_OK;
		snprintf(r->info, sizeof r->info, "%s", why == C2_SAME ? "slot 1's card" : why == C2_BIG ? card32_why(bigno)
			: cp_part[i] || cp_big[i] ? "32 MB card" : "8 MB card");
	}
	snprintf(c2_rows[cp_n - 1].name, sizeof c2_rows[cp_n - 1].name, "The XMB's card");
	snprintf(c2_rows[cp_n - 1].info, sizeof c2_rows[cp_n - 1].info, "%.95s", cp_xmb2[0] ? cp_xmb2 : "as set at the XMB");
	snprintf(c2_rows[cp_n].name, sizeof c2_rows[cp_n].name, "No card");
	snprintf(c2_rows[cp_n].info, sizeof c2_rows[cp_n].info, "slot 2 stays empty");
	sel = cp_n - 1;
	if (card2_mode(want) == C2_EMPTY)
		sel = cp_n;
	else if (card2_mode(want) == C2_FILE && (i = cp_find(want)) >= 0 && i < cp_n - 1)
		sel = i;
	top = cardpop_top(sel, 0, n);
	for (;;)
	{
		unsigned b = pad_buttons(), hit = b & ~before;

		before = b;
		sysUtilCheckCallback();
		frame++;
		if (gfx_dead)
			return -1;
		if (hit & PAD_UP)
			sel = sel ? sel - 1 : n - 1;
		if (hit & PAD_DOWN)
			sel = sel < n - 1 ? sel + 1 : 0;
		top = cardpop_top(sel, top, n);
		if (hit & (PAD_CIRCLE | PAD_TRIANGLE))
			return -1;
		if ((hit & PAD_CROSS) && !c2_rows[sel].grey)
			return gs_game_set(g, CARD2_KEY, sel == cp_n ? CARD2_NONE : sel == cp_n - 1 ? NULL : cp[sel].file) ? -2 : 0;
		ui_draw();
		cardpop_draw(c2_rows, n, sel, top, "Memory card for slot 2", g->shown,
			"X keeps this for the game  " DOT "  Circle: back");
		gfx_present();
	}
}

/* the slot 2 row's value, from the game's settings file only (no card is read); 1 = chosen (not the XMB's card) */
int card2_row_text(const game_t *g, char *out, int n)
{
	char want[80];

	if (!gs_game_get(g, CARD2_KEY, want, sizeof want))
		want[0] = 0;
	if (card2_mode(want) == C2_XMB)
		snprintf(out, (size_t)n, "The XMB's card");
	else if (card2_mode(want) == C2_EMPTY)
		snprintf(out, (size_t)n, "No card");
	else
		c2_name(want, out, n);
	return card2_mode(want) != C2_XMB;
}

/* 0.97 test 4: is there a 32 MB card on the hard disk. 0.97 test 8: any PS2 card (the card row applies) */
int card_have_32(void)
{
	int i;

	vmc_load_all();
	for (i = 0; i < n_cards; i++)
		if (!cards[i].ps1)
			return 1;
	return 0;
}
