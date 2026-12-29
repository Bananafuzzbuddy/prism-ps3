/* MEMORY CARD screen on the PS3 side (launcher/ui/mcard.h draw_mc, ported). Every virtual card
 * on the hard disk (/dev_hdd0/savedata/vmc: the PS2 .VM2 cards and the PS1 .VM1 cards), L1 / R1
 * to change card; each save floats and turns by its own icon (PS2: the 3D model from icon.sys,
 * PS1: the 16 x 16 animated picture). X: copy to another card of the same kind, or delete, each
 * after a question that starts on "No" (vmcw.c). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <strings.h>
#include "look.h"
#include "screens.h"
#include "vmc.h"
#include "gfx.h"
#include "ui.h"
#include "savefiles.h"	/* v0.67: saves to and from USB drives and card slots */
#include "netcnf.h"	/* 12-08: the PS2 network settings (the BWNETCNF save) */
#include "vmcbank.h"	/* 0.97 test: the 32 MB card */
#include "ps2cap.h"	/* 0.97 test: a card in the last start's slots is not deleted */
#include "ne_direct.h"
#include "check.h"
#include "card32.h"	/* the true 32 MB card (one file): where it may be made */
#include "ne_prism.h"	/* ne_prism_exact: is the netemu in flash THIS package's (card32.h) */

#define MC_COLS		4
#define MC_ROWS		2

enum { MM_BROWSE, MM_OPTIONS, MM_ASK, MM_FILES, MM_CARD, MM_NAME,	/* v0.79: the card menu, the name keyboard */
	MM_DELCARD,	/* 0.97 test: "Delete this card", two questions */
	MM_NET, MM_NETED, MM_NETIP };	/* 12-08: the network settings list, one setting, a number being typed */
static int mc_netrow;	/* 12-08: 1 = the Options sheet starts with "Network settings" (the save is BWNETCNF) */

static int mc_card, mc_sel, mc_top, mc_mode, mc_pick, mc_npick;
static int mc_targets[MC_CARDS], mc_ntarget;
static int dc_step, dc_yes;	/* 0.97 test: the delete-a-card questions (1, 2) and the answer showing (starts on No) */	/* the cards a save can be copied to */
/* the action asked: -1 delete; 0.. = copy to that card; v0.67: ACT_SEND - d = write it as a file to place d
 * (savefiles.h sf_dev[d]); ACT_BRING = bring file mc_fsel (sf_file[]) into this card */
#define ACT_SEND	(-100)
#define ACT_BRING	(-200)
#define IS_SEND(a)	((a) <= ACT_SEND && (a) > ACT_SEND - SF_DEVS)
static int mc_act;
static int mc_ndev;				/* the places a save can be sent to (0 on a PS1 card) */
static int mc_fsel, mc_ftop;			/* the save file chosen in the list (MM_FILES) */
static int mc_move;				/* v0.76: the answer to "Delete it from this card afterwards?" */
static int mc_ask2;				/* v0.76: that second question is up (after "Yes" to "Send this save?") */
#define MC_FROWS	7
#define MC_OROWS	8	/* 0.97 test 5 (Bananafuzzbuddy 12-18, test 3 step 5): the Options sheet shows 8 rows and scrolls */
static int mc_otop;				/* the first Options row shown */
/* 0.97 test 8 (Bananafuzzbuddy 12-18: the sheet was still too long with many cards): ONE "Copy to <card>" row and ONE
 * "Send to <place>" row; Left / Right changes the card or the place on that row */
static int mc_tsel, mc_dsel;
static char mc_tname[64];	/* the card last on the Copy row: offered first again while it is in the list */
enum { OR_NET, OR_COPY, OR_SEND, OR_DEL, OR_CANCEL };

static int opt_row(int k)
{
	if (mc_netrow && k-- == 0)
		return OR_NET;
	if (mc_ntarget && k-- == 0)
		return OR_COPY;
	if (mc_ndev && k-- == 0)
		return OR_SEND;
	return k == 0 ? OR_DEL : OR_CANCEL;
}
static char mc_note[120];
static unsigned mc_note_until;
/* v0.79: the card menu and the name keyboard (their code is above mc_draw) */
static int cm_pick, kb_x, kb_y, kb_low;
static char kb_name[VMC_NAME_MAX + 1];


static void mc_say(const char *s)
{
	snprintf(mc_note, sizeof mc_note, "%s", s);
	mc_note_until = frame + 60 * 7;
}

/* 0.97 test: every card is LISTED; only the one on screen (and a copy's target) is read whole (vmc_focus) */
static void mc_focus(void)
{
	if (n_cards && !cards[mc_card].loaded)
	{
		progress(NULL, "ONE MOMENT", "Reading the memory card", 0.5f, cards[mc_card].name);
		vmc_focus(mc_card, -1);
	}
}

static void mc_reload(int at)
{
	vmc_load_all();
	mc_card = at >= 0 && at < n_cards ? at : 0;
	mc_focus();
}

void mc_open(void)
{
	progress(NULL, "ONE MOMENT", "Reading the memory cards", 0.5f, "/dev_hdd0/savedata/vmc");
	mc_reload(mc_card);
	mc_sel = mc_top = 0;
	mc_mode = MM_BROWSE;
}

/* 0.97 test: a 32 MB card's four parts are one tab. tab_of: the tab's first card (a part 1, or the card itself) */
static int tab_of(int i)
{
	return i >= 0 && i < n_cards && cards[i].bank ? cards[i].head : i;
}

static int tab_step(int dir)
{
	int t = tab_of(mc_card), i = t;

	do
	{
		i = (i + dir + n_cards) % n_cards;
	} while (i != t && cards[i].bank > 1);	/* parts 2-4 belong to their part 1's tab */
	return i;
}

/* 0.97 test 2 (Bananafuzzbuddy 12-17: "every L1/R1 card switch shows the full reading screen and feels janky"):
 *  - a card switched to that is not in memory is read the frame after its tab shows, with a small "Reading
 *    this card" where its saves go, not the full screen;
 *  - with the pad still for MC_AHEAD frames, the tabs either side (and a 32 MB card's other parts) are read
 *    ahead, one a frame, so L1 / R1 / L2 / R2 find them in memory;
 *  - cards read stay read, up to VMC_KEEP (vmc.c).
 * Only while the memory card screen is the one drawn (mc_draws moved since the last step). */
#define MC_AHEAD	20
static unsigned mc_draws, mc_step_seen, mc_pressed_at;
static int mc_wait_shown;	/* the small "Reading this card" has been on the screen */
static int tab_cards(int out[VMC_BANKS]);

void mc_step(void)
{
	int c[4], i, n = 0;

	if (mc_draws == mc_step_seen)
		return;
	mc_step_seen = mc_draws;
	if (!n_cards || mc_mode != MM_BROWSE || mc_card >= n_cards)
		return;
	if (!cards[mc_card].loaded)
	{
		if (mc_wait_shown)
		{
			vmc_focus(mc_card, -1);
			mc_wait_shown = 0;
		}
		return;
	}
	if (frame - mc_pressed_at < MC_AHEAD)
		return;
	c[n++] = tab_step(1);
	c[n++] = tab_step(-1);
	if (cards[mc_card].bank)
	{
		int at[VMC_BANKS], b = cards[mc_card].bank - 1;

		if (tab_cards(at) == VMC_BANKS)
		{
			c[n++] = at[(b + 1) % VMC_BANKS];
			c[n++] = at[(b + VMC_BANKS - 1) % VMC_BANKS];
		}
	}
	for (i = 0; i < n; i++)
		if (c[i] != mc_card && vmc_prefetch(c[i], mc_card))
			return;	/* one a frame */
}

unsigned mc_nav_sig(void)	/* v0.72: screens.h */
{
	return (unsigned)(mc_card * 4096 + mc_sel * 64 + mc_mode * 16 + mc_pick) + (unsigned)mc_fsel * 65536u + (unsigned)mc_ask2 * 8u
		+ (unsigned)(kb_x * 7 + kb_y * 131 + cm_pick * 1031 + kb_low * 3) + (unsigned)(mc_tsel * 257 + mc_dsel * 8191)	/* 0.97 test 8 */ + (unsigned)strlen(kb_name) * 4099u;	/* v0.79 */
}

/* ---- icons ---- */

static float mc_tx[MC_VERTS], mc_ty[MC_VERTS], mc_tz[MC_VERTS];
static u8 mc_tl[MC_VERTS];
static unsigned short mc_ord[MC_VERTS / 3];
static float mc_key[MC_VERTS / 3];

/* launcher/ui/mcard.h icon_draw: turned about its upright axis, tipped 12 degrees toward the
 * viewer, lit from the viewer's side, sorted far to near (no depth buffer) */
static void icon_draw(const save_t *ic, float px, float py, float size, float turn, int al)
{
	const float st = 0.2079f, ct = 0.9781f;
	float s = fsin(turn), c = fcos(turn), k = ic->k * size * 0.5f, zmax = 1.0f, dim = 1.0f;
	int i, n = ic->nv / 3, gap;

	/* v0.72 (Bananafuzzbuddy, 11-25: the turning icons "clip" and "I can see the other side of the object"). Two causes,
	 * both ours, both since the RSX turns every icon live (v0.67):
	 *  - an icon that is not the chosen one was drawn 9/10 solid (alpha 0x74) to set it back a little. Each
	 *    TRIANGLE was 9/10 solid, so the far side showed through the near side. Up to v0.66 those icons were
	 *    stills, drawn solid once and then faded as one picture. Now: solid, and darker by the same amount.
	 *  - far-to-near sorting by a triangle's middle goes wrong where triangles cross or are long. The RSX has
	 *    a depth buffer; the icon now uses it (ui_depth), so the nearer surface wins at every pixel. */
	if (GFX_GPU && al < 0x80)
	{
		dim = (float)al / 128.0f;
		al = 0x80;
	}

	for (i = 0; i < ic->nv; i++)
	{
		const short *v = ic->v + i * 8;
		float x = v[0] - ic->cx, y = v[1] - ic->cy, z = v[2] - ic->cz;
		float rx = x * c + z * s, rz = z * c - x * s;
		float nx = v[3] * c + v[5] * s, nz = v[5] * c - v[3] * s, ny = (float)v[4];
		float l;

		mc_tx[i] = px + rx * k;
		mc_ty[i] = py + (y * ct + rz * st) * k;
		mc_tz[i] = rz * ct - y * st;
		if (mc_tz[i] > zmax)
			zmax = mc_tz[i];
		if (-mc_tz[i] > zmax)
			zmax = -mc_tz[i];
		l = 0.74f - (nz * ct - ny * st) * (0.30f / 4096.0f) - (ny * ct + nz * st) * (0.14f / 4096.0f) - nx * (0.08f / 4096.0f);
		if (l < 0.50f)
			l = 0.50f;
		if (l > 1.0f)
			l = 1.0f;
		mc_tl[i] = (u8)(l * dim * 128.0f);
	}
	for (i = 0; i < n; i++)
	{
		mc_ord[i] = (unsigned short)i;
		mc_key[i] = mc_tz[3 * i] + mc_tz[3 * i + 1] + mc_tz[3 * i + 2];
	}
	for (gap = n / 2; gap > 0; gap = gap == 2 ? 1 : gap * 5 / 11)
	{
		for (i = gap; i < n; i++)
		{
			unsigned short t = mc_ord[i];
			float kt = mc_key[t];
			int j = i;

			for (; j >= gap && mc_key[mc_ord[j - gap]] < kt; j -= gap)
				mc_ord[j] = mc_ord[j - gap];
			mc_ord[j] = t;
		}
	}
	ui_depth(1);
	for (i = 0; i < n; i++)
	{
		int a = 3 * mc_ord[i], b = a + 1, d = a + 2;
		const short *va = ic->v + a * 8, *vb = ic->v + b * 8, *vd = ic->v + d * 8;
		float xy[6] = { mc_tx[a], mc_ty[a], mc_tx[b], mc_ty[b], mc_tx[d], mc_ty[d] };
		float uv[6] = { (float)va[6], (float)va[7], (float)vb[6], (float)vb[7], (float)vd[6], (float)vd[7] };
		col_t cc[3] = { RGBA(mc_tl[a], mc_tl[a], mc_tl[a], al), RGBA(mc_tl[b], mc_tl[b], mc_tl[b], al), RGBA(mc_tl[d], mc_tl[d], mc_tl[d], al) };
		/* larger mc_tz = farther (the sort above draws the largest first): 0.05 .. 0.95 of the depth range */
		float dp[3] = { 0.5f + 0.45f * mc_tz[a] / zmax, 0.5f + 0.45f * mc_tz[b] / zmax, 0.5f + 0.45f * mc_tz[d] / zmax };

		tri_tex_z(&ic->tex, xy, dp, uv, cc);
	}
	ui_depth(0);
}

/* v0.27: the saves that are not chosen show a still of their icon, drawn once (by icon_draw, onto a
 * key-coloured spare canvas) and copied each frame; only the chosen one is a live, turning model.
 * v0.7-v0.26 drew every visible icon as a turning model each frame: ~357 triangles each, ~2,500 a
 * frame, and the screen ran at 8 fps on the console (105 ms a frame, owner: "laggy", 2026-11-23;
 * PC profile: ctri 54%, the per-triangle and per-row setup of tiny triangles). */
#define STILL_KEY	0x00FF00FFu
#define STILL_SIZE	80.0f
static u32 *still_canvas;

static void make_still(save_t *e, float turn)
{
	u32 *keep = fb;
	int cx, cy, r = (int)(STILL_SIZE * 1.7f), x0, y0, x1, y1, x, y, minx = CW, miny = CH, maxx = -1, maxy = -1;

	if (!still_canvas)
	{
		still_canvas = (u32 *)malloc(CW * CH * 4);
		if (!still_canvas)
			return;
		for (x = 0; x < CW * CH; x++)
			still_canvas[x] = STILL_KEY;
	}
	canvas_point(320.0f, 224.0f, &cx, &cy);
	fb = still_canvas;
	icon_draw(e, 320.0f, 224.0f, STILL_SIZE, turn, 0x80);
	fb = keep;
	x0 = cx - r < 0 ? 0 : cx - r;
	y0 = cy - r < 0 ? 0 : cy - r;
	x1 = cx + r > CW ? CW : cx + r;
	y1 = cy + r > CH ? CH : cy + r;
	for (y = y0; y < y1; y++)
		for (x = x0; x < x1; x++)
			if (still_canvas[y * CW + x] != STILL_KEY)
			{
				if (x < minx) minx = x;
				if (x > maxx) maxx = x;
				if (y < miny) miny = y;
				if (y > maxy) maxy = y;
			}
	if (maxx >= minx && maxy >= miny)
	{
		int w = maxx - minx + 1, h = maxy - miny + 1;

		e->still = (u32 *)malloc((size_t)w * h * 4);
		if (e->still)
		{
			for (y = 0; y < h; y++)
				memcpy(e->still + y * w, still_canvas + (miny + y) * CW + minx, (size_t)w * 4);
			e->sw = (short)w;
			e->sh = (short)h;
			e->sox = (short)(minx - cx);
			e->soy = (short)(miny - cy);
		}
	}
	for (y = y0; y < y1; y++)
		for (x = x0; x < x1; x++)
			still_canvas[y * CW + x] = STILL_KEY;
}

/* a PS1 save's picture: its 16 x 16 frames in turn, a little pixelated on purpose */
static void ps1_icon_draw(const save_t *s, float cx, float cy, float size, int al)
{
	int f = s->frames > 1 ? (int)((frame / 16) % (unsigned)s->frames) : 0;
	float h = size * 0.62f;

	sprite_tex(&s->tex, cx - h / 2, cy - h / 2, 0.0f, (float)(16 * f), cx + h / 2, cy + h / 2, 16.0f, (float)(16 * f + 16), RGBA(0x80, 0x80, 0x80, al));
}

/* 0.97 test 5: the first Options row to show so the chosen one is in view */
static int opt_top(int pick, int top, int n)
{
	if (n <= MC_OROWS)
		return 0;
	if (pick < top)
		top = pick;
	if (pick >= top + MC_OROWS)
		top = pick - MC_OROWS + 1;
	if (top > n - MC_OROWS)
		top = n - MC_OROWS;
	return top < 0 ? 0 : top;
}

/* ---- drawing ---- */

static void sheet(float x0, float y0, float x1, float y1)
{
	rect(LX0, 0.0f, LX1, 448.0f, RGBA(0x02, 0x04, 0x0C, 0x58));
	rect(x0, y0, x1, y1, RGBA(0x0D, 0x14, 0x33, 0x80));
	frame_rect(x0, y0, x1, y1, 1.0f, LINE);
	spectrum_bar(x0, x1, y0, 2.0f, 6, 0x80);
}

#define SHEET_TEXT_W	272	/* 0.97 test 2: inside the chosen row's frame (176 .. 464) */

static void sheet_item(int y, int chosen, const char *s)
{
	if (chosen)
	{
		rect(176.0f, (float)y - 5.0f, 464.0f, (float)y + 23.0f, RGBA(0x7F, 0xE3, 0xFF, 0x1C));
		frame_rect(176.0f, (float)y - 5.0f, 464.0f, (float)y + 23.0f, 1.0f, GLOW);
	}
	if (text_w(F_BODY, s, 0) <= SHEET_TEXT_W)
		text_centre(F_BODY, 320, y, 0, chosen ? INK : DIM, s);
	else if (chosen)
		marquee(F_BODY, 320 - SHEET_TEXT_W / 2, y, SHEET_TEXT_W, 0, INK, s, marquee_t(1, (unsigned)y, frame));	/* 0.97 test 2 */
	else
	{
		char t[200];

		fit(t, sizeof t, F_BODY, s, SHEET_TEXT_W);
		text_centre(F_BODY, 320, y, 0, DIM, t);
	}
}

#define TAB_W	170	/* 0.97 test 2: the chosen tab at its widest; a longer name scrolls in it */

static void tabs(void)
{
	int i, x = LEFT, first = tab_of(mc_card), back = 0, cur = tab_of(mc_card);

	/* 0.97 test: up to three tabs before the chosen one (as before, now counted in tabs: every card is listed) */
	for (i = first - 1; i >= 0 && back < 3; i--)
		if (cards[i].bank <= 1)
		{
			first = i;
			back++;
		}
	for (i = first; i < n_cards && x < RIGHT - 40; i++)
	{
		char t[sizeof cards[0].name + 16], b[sizeof cards[0].name];	/* 0.97 test 2: the whole name */
		int w;

		if (cards[i].bank > 1)
			continue;
		if (cards[i].bank == 1)
		{
			vmc_bank_part(cards[i].name, b, sizeof b);
			snprintf(t, sizeof t, "%s 32MB", b);
		}
		else
			snprintf(t, sizeof t, "%s%s", cards[i].ps1 ? "PS1 " : "", cards[i].name);
		if (i == cur)
		{
			/* 0.97 test 2 (Bananafuzzbuddy 12-17): the chosen card's whole name, scrolling when it is long */
			w = text_w(F_SMALL, t, 1);
			if (w > TAB_W)
				w = TAB_W;
			marquee(F_SMALL, x, 74, w, 1, INK, t, marquee_t(0, (unsigned)i, frame));
		}
		else
		{
			if (strlen(t) > 18)
				strcpy(t + 15, "...");
			w = text_w(F_SMALL, t, 1);
			text_ex(F_SMALL, x, 74, 1.0f, 1, FAINT, t);
		}
		if (i == cur)
			spectrum_bar((float)x, (float)(x + w), 92.0f, 2.0f, 3, 0x80);
		x += w + 22;
	}
	if (n_cards && cards[mc_card].bank)
	{
		char ln[120];

		snprintf(ln, sizeof ln, "32 MB CARD  " DOT "  PART %d OF 4  " DOT "  L2 / R2: OTHER PART  " DOT "  A GAME SEES ONE PART", cards[mc_card].bank);
		text(F_SMALL, LEFT, 100, GLOW, ln);
	}
	else if (n_cards && cards[mc_card].loaded && cards[mc_card].big)
	{
		/* the true 32 MB card (vmc.h): one file, one card. Said here because the XMB does not list it */
		const int st = card32_state(chk.nonbc, chk.hen, chk.ne, ne_prism_exact());

		if (cards[mc_card].busy)
			text(F_SMALL, LEFT, 100, AMBER, "32 MB CARD  " DOT "  MARKED AS NOT FINISHED: COPY ITS SAVES TO ANOTHER CARD");
		else if (st != CARD32_OK)
			text(F_SMALL, LEFT, 100, AMBER, st == CARD32_OLD_NETEMU ? "32 MB CARD  " DOT "  UPDATE PS2 NETEMU IN SETTINGS BEFORE A GAME CAN USE IT"
				: st == CARD32_NO_NETEMU ? "32 MB CARD  " DOT "  INSTALL PS2 NETEMU IN SETTINGS BEFORE A GAME CAN USE IT"
				: st == CARD32_UNSURE ? "32 MB CARD  " DOT "  INSTALL THE PRISM .PKG AGAIN BEFORE A GAME CAN USE IT"
				: "32 MB CARD  " DOT "  GAMES HERE CANNOT USE IT  " DOT "  ITS SAVES CAN BE COPIED OFF");
		else
			text(F_SMALL, LEFT, 100, GLOW, "32 MB CARD  " DOT "  CHOOSE IT ON A PS2 GAME'S PAGE: MEMORY CARD");
	}
}

/* ---- v0.79: new cards and card names (Bananafuzzbuddy, 11-25: "allow the creation of new cards, and the renaming of
 * cards"). START opens a short menu; a name is typed on a small keyboard. vmcnew.c holds the name rules and
 * makes the files: a new PS2 card is byte for byte the PS3's own empty card (host/vmcnew_test.sh). ---- */
enum { CM_NEW2, CM_NEW1, CM_RENAME, CM_CANCEL, CM_NET, KB_NETNAME,	/* 12-08: CM_NET, and the keyboard naming a network setting */
	CM_NEW32, CM_DELETE,	/* 0.97 test: a 32 MB card (vmcbank.h); delete a card */
	CM_NEW32ONE };		/* the true 32 MB card: ONE file (vmc.h, card32.h) */
static int cm_opt[10], cm_n;
static int cm_two;	/* the menu offers both sizes: "New PS2 card" then reads "New PS2 card (8 MB)" */
static int net_save(const card_t *c);
static void net_open(int si);
static void net_named(void);
static int kb_for;
static char kb_err[140];
#define KB_COLS	10
#define KB_ROWS	4
static const char kb_keys[KB_ROWS][KB_COLS + 1] = { "ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ0123", "456789 -_\x01" };	/* \x01: capitals / small letters */
#define PRISM_PS1_CARD	"PRISM_PS1_1"	/* launch.c PS1CARD_NAME: PS1 games started from Prism get this card BY NAME */

/* 0.97 test: a 32 MB card's name leaves room for " (k of 4)" */
static int kb_max(void)
{
	return kb_for == CM_NEW32 || (kb_for == CM_RENAME && n_cards && cards[mc_card].bank) ? VMC_BANK_BASE_MAX : VMC_NAME_MAX;
}

static char kb_char(int x, int y)
{
	char c = kb_keys[y][x];

	return kb_low && c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
}

static void cm_open(void)
{
	cm_n = 0;
	cm_opt[cm_n++] = CM_NEW2;
	/* Bananafuzzbuddy 12-24: "creating a memory card in prism lets you choose between 8mb and 32mb". Offered on every console
	 * whose PS2 games run through netemu; where the patch is missing or older, choosing it says what to do first */
	cm_two = card32_state(chk.nonbc, chk.hen, chk.ne, ne_prism_exact()) != CARD32_NO_BUILD && card32_state(chk.nonbc, chk.hen, chk.ne, ne_prism_exact()) != CARD32_NO_MODEL;
	if (cm_two)
		cm_opt[cm_n++] = CM_NEW32ONE;
#ifndef PRISM_NO_CARD32	/* 0.97 release: no 32 MB card (vmcbank.c) */
	cm_opt[cm_n++] = CM_NEW32;	/* 0.97 test */
#endif
	cm_opt[cm_n++] = CM_NEW1;
	if (n_cards)
		cm_opt[cm_n++] = CM_RENAME;
	if (n_cards)
		cm_opt[cm_n++] = CM_DELETE;	/* 0.97 test */
	if (n_cards && net_save(&cards[mc_card]) >= 0)
		cm_opt[cm_n++] = CM_NET;	/* 12-08 */
	cm_opt[cm_n++] = CM_CANCEL;
	cm_pick = cm_n - 1;	/* starts on "Cancel" */
	mc_mode = MM_CARD;
}

static void kb_open(int what)
{
	int i, k;

	kb_for = what;
	kb_x = kb_y = kb_low = 0;
	kb_err[0] = 0;
	if (what == CM_RENAME && cards[mc_card].bank)
		vmc_bank_part(cards[mc_card].name, kb_name, sizeof kb_name);	/* 0.97 test: a 32 MB card is renamed whole */
	else if (what == CM_RENAME)
		snprintf(kb_name, sizeof kb_name, "%s", cards[mc_card].name);
	else if (what == CM_NEW32)
		for (k = 1; k < 100; k++)
		{
			snprintf(kb_name, sizeof kb_name, "Prism 32MB Card %d", k);
			for (i = 0; i < n_cards; i++)
				if (!strncasecmp(cards[i].name, kb_name, strlen(kb_name)) && vmc_bank_part(cards[i].name, NULL, 0))
					break;
			if (i == n_cards)
				break;
		}
	else
		for (k = 1; k < 100; k++)
		{
			/* the first "Prism PS2 Card N" that no card has */
			snprintf(kb_name, sizeof kb_name, "Prism %s Card %d", what == CM_NEW1 ? "PS1" : what == CM_NEW32ONE ? "32MB" : "PS2", k);
			for (i = 0; i < n_cards; i++)
				if (!strcasecmp(cards[i].name, kb_name))
					break;
			if (i == n_cards)
				break;
		}
	mc_mode = MM_NAME;
}

/* 0.97 test: the file name of card i */
static const char *file_of(int i)
{
	const char *f = strrchr(cards[i].path, '/');

	return f ? f + 1 : cards[i].path;
}

/* the cards of mc_card's tab: its four parts in order, or the card itself; how many */
static int tab_cards(int out[VMC_BANKS])
{
	int i, n = 0;

	if (!cards[mc_card].bank)
	{
		out[0] = mc_card;
		return 1;
	}
	for (i = 0; i < n_cards; i++)
		if (cards[i].bank && cards[i].head == cards[mc_card].head)
			out[cards[i].bank - 1] = i, n++;
	return n;
}

/* 0.97 test: a 32 MB card renamed whole (its four files); a part that fails puts the ones done back */
static int rename_bank(char *why, int why_n)
{
	int at[VMC_BANKS], n = tab_cards(at), k, j;
	char pn[VMC_NAME_MAX + 16], nf[80], old[VMC_BANKS][80];

	if (n != VMC_BANKS || vmc_bank_base_ok(kb_name, why, why_n))
		return n != VMC_BANKS ? (snprintf(why, why_n, "the card's four parts are not all there"), -1) : -1;
	for (k = 0; k < VMC_BANKS; k++)
		snprintf(old[k], sizeof old[k], "%s", file_of(at[k]));
	for (k = 0; k < VMC_BANKS; k++)
	{
		vmc_bank_name(kb_name, k + 1, pn, sizeof pn);
		if (vmc_rename(VMC_DIR, old[k], pn, nf, sizeof nf, why, why_n))
		{
			char w2[80];

			for (j = 0; j < k; j++)
			{
				char back[VMC_NAME_MAX + 8];

				vmc_bank_name(kb_name, j + 1, pn, sizeof pn);
				snprintf(nf, sizeof nf, "%s.VM2", pn);
				snprintf(back, sizeof back, "%.*s", (int)strlen(old[j]) - 4, old[j]);
				vmc_rename(VMC_DIR, nf, back, pn, sizeof pn, w2, sizeof w2);
			}
			return -2;
		}
	}
	return 0;
}

/* 0.97 test (Bananafuzzbuddy 12-17): "Delete this card", after two questions. The file is MOVED to vmc_bak_dir (vmcnew.c
 * vmc_delete_card), never erased. Refused: Prism's PS1 card (PS1 games started from Prism use it by name), and a
 * card the console's PS2 settings name in a slot (the last XMB start): every Prism PS2 start would be refused. */
static int card_in_slot(int i, int *slot)
{
	char a[0x81], b[0x81];
	int pass;

	for (pass = 0; pass < 2; pass++)
	{
		if ((pass ? ne_direct_slots(a, b) : ps2cap_xmb_slots(a, b)) != 0)
			continue;
		if (a[0] && !strcasecmp(a, file_of(i)))
			return *slot = 1, 1;
		if (b[0] && !strcasecmp(b, file_of(i)))
			return *slot = 2, 1;
	}
	return 0;
}

static void delete_card(void)
{
	int at[VMC_BANKS], n = tab_cards(at), k, slot = 0, done = 0;
	char why[120], kept[300], ln[260], name[VMC_NAME_MAX + 8];

	if (cards[mc_card].bank)
		vmc_bank_part(cards[mc_card].name, name, sizeof name);
	else
		snprintf(name, sizeof name, "%s", cards[mc_card].name);
	if (!cards[mc_card].bank && !strcasecmp(cards[mc_card].name, PRISM_PS1_CARD))
	{
		mc_say("PS1 games started from Prism save to this card by this name: it is not deleted.");
		return;
	}
	for (k = 0; k < n; k++)
		if (card_in_slot(at[k], &slot))
		{
			snprintf(ln, sizeof ln, "Not deleted: %s is in memory card slot %d of the console's PS2 settings. Give that slot another card at the XMB first.",
				cards[at[k]].name, slot);
			mc_say(ln);
			return;
		}
	progress(NULL, "ONE MOMENT", "Deleting the memory card", 0.5f, name);
	for (k = 0; k < n; k++)
	{
		if (vmc_delete_card(VMC_DIR, file_of(at[k]), vmc_bak_dir, kept, sizeof kept, why, sizeof why))
			break;
		done++;
	}
	if (done == n)
		snprintf(ln, sizeof ln, "Deleted %s. A copy is kept in %s.", name, vmc_bak_dir);
	else if (!done)
		snprintf(ln, sizeof ln, "Not deleted: %s.", why);
	else
		snprintf(ln, sizeof ln, "Only %d of the 4 parts were deleted (%s). The others are still there.", done, why);
	mc_reload(mc_card < n_cards - n ? mc_card : 0);
	mc_card = tab_of(mc_card);
	mc_sel = mc_top = 0;
	mc_say(ln);
}

/* START on the keyboard: make the card, or rename it. A refusal stays on the keyboard and says why. */
static void kb_commit(void)
{
	char why[120], ln[200], nf[80];
	size_t l = strlen(kb_name);
	int r, i;
	const int was32 = n_cards && vmc_listed32(mc_card);	/* the card on screen, before any rename */

	while (l && kb_name[l - 1] == ' ')
		kb_name[--l] = 0;
	if (kb_for == KB_NETNAME)
	{
		net_named();	/* 12-08: only the setting in memory changes; "Write to the card" writes */
		return;
	}
	if (kb_for == CM_RENAME && cards[mc_card].bank)
	{
		r = rename_bank(why, sizeof why);	/* 0.97 test */
		nf[0] = 0;
	}
	else if (kb_for == CM_RENAME)
	{
		const char *file = strrchr(cards[mc_card].path, '/');

		file = file ? file + 1 : cards[mc_card].path;
		r = vmc_rename(VMC_DIR, file, kb_name, nf, sizeof nf, why, sizeof why);
	}
	else if (kb_for == CM_NEW32)
	{
		progress(NULL, "ONE MOMENT", "Making the 32 MB card (four parts of 8 MB)", 0.5f, kb_name);
		r = vmc_new_bank(VMC_DIR, kb_name, ui_now_s, why, sizeof why);
	}
	else if (kb_for == CM_NEW32ONE)
	{
		progress(NULL, "ONE MOMENT", "Making the 32 MB memory card", 0.5f, kb_name);
		r = vmc_new32(VMC_DIR, kb_name, ui_now_s, why, sizeof why);
	}
	else
	{
		progress(NULL, "ONE MOMENT", "Making the new memory card", 0.5f, kb_name);
		r = vmc_new(VMC_DIR, kb_name, kb_for == CM_NEW1, ui_now_s, why, sizeof why);
	}
	if (r)
	{
		snprintf(kb_err, sizeof kb_err, "Not done: %s.", why);
		return;
	}
	/* 12-12: the XMB lists cards from its database; vmcreg adds this one when the XMB is next in front (vmcxmb.c).
	 * A rename leaves the old name's entry (removing it is not worked out yet). */
	/* A true 32 MB card is NOT put on the XMB's list (new or renamed): the XMB's own card code cannot read above
	 * 8 MB, so its copy and delete must not get at such a card. vmcreg refuses a file of that size as well. */
	if (kb_for == CM_NEW32ONE || (kb_for == CM_RENAME && nf[0] && was32))
		;
	else if (kb_for == CM_RENAME && nf[0])
		vmc_xmb_note(nf);
	else if (kb_for == CM_RENAME || kb_for == CM_NEW32)
	{
		char f[80], pn[VMC_NAME_MAX + 16];
		int k;

		for (k = 1; k <= VMC_BANKS; k++)
		{
			vmc_bank_name(kb_name, k, pn, sizeof pn);
			snprintf(f, sizeof f, "%s.VM2", pn);
			vmc_xmb_note(f);
		}
	}
	else
	{
		char f[80];

		snprintf(f, sizeof f, "%s%s", kb_name, kb_for == CM_NEW1 ? ".VM1" : ".VM2");
		vmc_xmb_note(f);
	}
	vmc_load_all();	/* the cards again, in their order */
	for (i = 0; i < n_cards; i++)
		if (!strcmp(cards[i].name, kb_name) || (cards[i].bank == 1 && !strncmp(cards[i].name, kb_name, strlen(kb_name))
			&& strlen(cards[i].name) == strlen(kb_name) + VMC_BANK_SUFFIX_LEN))
			mc_card = i;
	mc_open();
	if (kb_for == CM_NEW32ONE)
		snprintf(ln, sizeof ln, "Made the 32 MB card %s. Give it to a PS2 game on the game's page: Card, slot 1.", kb_name);
	else if (kb_for == CM_NEW32)
		snprintf(ln, sizeof ln, "Made the 32 MB card %s: four empty parts of 8 MB. At a PS2 start Prism asks which part the game sees.", kb_name);
	else if (kb_for == CM_RENAME)
		snprintf(ln, sizeof ln, "Renamed to %s. A card in an XMB slot needs its slot given again.", kb_name);
	else
		snprintf(ln, sizeof ln, "Made the %s card %s. It is empty and ready.", kb_for == CM_NEW1 ? "PS1" : "PS2", kb_name);
	mc_say(ln);
}

static void card_sheets(void)
{
	char ln[160], t[160];
	int k, r, c;

	if (mc_mode == MM_CARD)
	{
		static const char *const words[] = { "New PS2 card", "New PS1 card", "Rename this card", "Cancel", "Network settings", "",
			"New 32 MB PS2 card", "Delete this card",	/* 0.97 test: these two */
			"New PS2 card (32 MB)" };
		/* six rows end just above the screen's foot line; a seventh (the 32 MB card, on a card with network
		 * settings) would run off the bottom, so a longer menu starts higher */
		int y0 = cm_n > 6 ? 150 - 36 * (cm_n - 6) : 150, h = 52 + 36 * cm_n;

		sheet(156.0f, (float)y0, 484.0f, (float)(y0 + h));
		text_centre(F_SMALL, 320, y0 + 14, 1, DIM, "MEMORY CARDS");
		for (k = 0; k < cm_n; k++)
			sheet_item(y0 + 48 + 36 * k, cm_pick == k, cm_two && cm_opt[k] == CM_NEW2 ? "New PS2 card (8 MB)" : words[cm_opt[k]]);
	}
	else if (mc_mode == MM_DELCARD)
	{
		/* 0.97 test: two questions, each starting on "No" */
		char nm[VMC_NAME_MAX + 8];

		if (cards[mc_card].bank)
			vmc_bank_part(cards[mc_card].name, nm, sizeof nm);
		else
			snprintf(nm, sizeof nm, "%s", cards[mc_card].name);
		sheet(130.0f, 138.0f, 510.0f, 304.0f);
		text_centre(F_BOLD, 320, 154, 0, INK, dc_step == 1 ? "Delete this memory card?" : "Really delete it, with every save on it?");
		snprintf(t, sizeof t, "%s%s", nm, cards[mc_card].bank ? " (32 MB: all four parts)" : "");
		fit(ln, sizeof ln, F_BODY, t, 350);
		text_centre(F_BODY, 320, 188, 0, DIM, ln);
		snprintf(t, sizeof t, "%d save%s on %s. The file goes to %s.", cards[mc_card].n, cards[mc_card].n == 1 ? "" : "s",
			cards[mc_card].bank ? "this part" : "it", vmc_bak_dir);
		fit(ln, sizeof ln, F_SMALL, t, 360);
		text_centre(F_SMALL, 320, 216, 0, AMBER, ln);
		for (c = 0; c < 2; c++)
		{
			float bx = c ? 330.0f : 200.0f;

			if (dc_yes == c)
			{
				rect(bx, 250.0f, bx + 110.0f, 280.0f, RGBA(0x7F, 0xE3, 0xFF, 0x1C));
				frame_rect(bx, 250.0f, bx + 110.0f, 280.0f, 1.0f, GLOW);
			}
			text_centre(F_BODY, (int)bx + 55, 256, 0, dc_yes == c ? INK : DIM, c ? "Yes" : "No");
		}
	}
	else if (mc_mode == MM_NAME)
	{
		sheet(110.0f, 92.0f, 530.0f, 396.0f);
		text_centre(F_BOLD, 320, 106, 0, INK, kb_for == KB_NETNAME ? "The setting's label" : kb_for == CM_RENAME ? "Rename the card"
			: kb_for == CM_NEW1 ? "New PS1 card: its name" : kb_for == CM_NEW32 || kb_for == CM_NEW32ONE ? "New 32 MB PS2 card: its name" : "New PS2 card: its name");
		rect(150.0f, 138.0f, 490.0f, 168.0f, RGBA(0x02, 0x04, 0x0C, 0x60));
		frame_rect(150.0f, 138.0f, 490.0f, 168.0f, 1.0f, LINE);
		text(F_BODY, 162, 144, INK, kb_name);
		if ((frame / 30) & 1)
			text(F_BODY, 162 + text_w(F_BODY, kb_name, 0), 144, GLOW, "_");
		snprintf(ln, sizeof ln, "%d OF %d", (int)strlen(kb_name), kb_max());
		text_centre(F_SMALL, 320, 176, 1, FAINT, ln);
		for (r = 0; r < KB_ROWS; r++)
			for (c = 0; c < KB_COLS; c++)
			{
				float cx = 140.0f + c * 40.0f, cy = 200.0f + r * 32.0f;
				char key[6] = { kb_char(c, r), 0, 0, 0, 0, 0 };
				int on = c == kb_x && r == kb_y;

				if (key[0] == 1)
					strcpy(key, kb_low ? "ABC" : "abc");
				else if (key[0] == ' ')
					strcpy(key, "SPC");
				if (on)
				{
					rect(cx - 18.0f, cy - 4.0f, cx + 18.0f, cy + 22.0f, RGBA(0x7F, 0xE3, 0xFF, 0x1C));
					frame_rect(cx - 18.0f, cy - 4.0f, cx + 18.0f, cy + 22.0f, 1.0f, GLOW);
				}
				text_centre(key[1] ? F_SMALL : F_BODY, (int)cx, (int)cy + (key[1] ? 3 : 0), 0, on ? INK : DIM, key);
			}
		text_centre(F_SMALL, 320, 334, 0, DIM, "X types  " DOT "  Square deletes  " DOT "  Triangle: capitals or small");
		text_centre(F_SMALL, 320, 352, 0, DIM, "START: done  " DOT "  Circle: back, nothing changes");
		if (kb_err[0])
			fit(t, sizeof t, F_SMALL, kb_err, 400);
		else if (kb_for == KB_NETNAME)
			fit(t, sizeof t, F_SMALL, "For you: games show the setting as Combination1, 2, ...", 400);
		else if (kb_for == CM_RENAME)
			fit(t, sizeof t, F_SMALL, "Its saves stay as they are. A card in an XMB slot needs its slot given again.", 400);
		else if (kb_for == CM_NEW32ONE)
			fit(t, sizeof t, F_SMALL, "An empty 32 MB card, for games started in Prism.", 400);
		else
			fit(t, sizeof t, F_SMALL, "An empty, formatted card, as the XMB makes them.", 400);
		text_centre(F_SMALL, 320, 372, 0, kb_err[0] ? AMBER : FAINT, t);
	}
}

/* ---- 12-08: the PS2 network settings (Bananafuzzbuddy: "Add a network configuration option for our memory card section in
 * Prism so I can just edit it there"). The BWNETCNF save that a game's or the Start-Up Disc's network setup made;
 * its files are read whole (vmcw.c vmc_ps2_files), changed in memory here (netcnf.c), and written back in one change
 * only on "Write to the card" (vmc_ps2_rewrite: the card is kept first, as for every change). host/netcnf_test.sh,
 * host/netcnf_card_test.sh. ---- */
#define NT_ROWS	8
enum { NR_NAME, NR_ADDR, NR_IP, NR_MASK, NR_GW, NR_DNS, NR_DNS2, NR_TOP, NR_DEL, NR_DONE };
static nc_cfg nt;
static vmc_file nt_f[NC_FILES];
static int nt_nf, nt_dirty, nt_sel, nt_top, nt_ed, nt_row, nt_leave;
static int nt_vis[NC_COMBOS], nt_nvis;		/* the settings shown (not deleted) */
static int nt_rows[10], nt_nrows;		/* the editor's rows for the setting's kind */
static char nt_err[160];
static char nt_dg[12], *nt_dst;			/* the number being typed: 12 digits; where it goes */
static int nt_cur, nt_back;			/* its digit; nt_back: the mode it came from */
static const char *nt_what;
static const struct { const char *name, *ip; } nt_dns[] = {
	{ "SaveMGO", "107.161.80.126" },		/* MGO2 (and its other games), lr/netemu/BENCH.md */
	{ "NetworkMemories", "193.70.35.100" },	/* Call of Duty 3 and the others it hosts */
	{ "PSRewired", "67.222.156.250" },	/* 0.97 test 9: SOCOM I/II/3/CA (dnspre.c's table, SPEC_dns_preset_row.md) */
	{ "PS2Online", "45.7.228.197" },	/* 0.97 test 9: general */
	{ "From the router", "" },
};
#define NT_NDNS	(int)(sizeof nt_dns / sizeof nt_dns[0])

static int net_save(const card_t *c)
{
	int i;

	if (!c || !c->ok || c->ps1)
		return -1;
	for (i = 0; i < c->n; i++)
		if (!strcmp(c->saves[i].dir, NC_FOLDER))
			return i;
	return -1;
}

static void net_list(void)
{
	int i;

	nt_nvis = 0;
	if (nt.top >= 0 && !nt.c[nt.top].deleted)
		nt_vis[nt_nvis++] = nt.top;	/* 12-08: the one made first, shown first */
	else
		nt.top = -1;
	for (i = 0; i < nt.n; i++)
		if (!nt.c[i].deleted && i != nt.top)
			nt_vis[nt_nvis++] = i;
}

static void net_rows(void)
{
	const nc_combo *c = &nt.c[nt_ed];

	nt_nrows = 0;
	nt_rows[nt_nrows++] = NR_NAME;
	nt_rows[nt_nrows++] = NR_ADDR;
	if (!c->dhcp)
	{
		nt_rows[nt_nrows++] = NR_IP;
		nt_rows[nt_nrows++] = NR_MASK;
		nt_rows[nt_nrows++] = NR_GW;
	}
	nt_rows[nt_nrows++] = NR_DNS;
	nt_rows[nt_nrows++] = NR_DNS2;
	net_list();
	if (nt_nvis > 1 && nt_vis[0] != nt_ed)
		nt_rows[nt_nrows++] = NR_TOP;	/* 12-08 */
	nt_rows[nt_nrows++] = NR_DEL;
	nt_rows[nt_nrows++] = NR_DONE;
	if (nt_row >= nt_nrows)
		nt_row = nt_nrows - 1;
}

static void net_free(void)
{
	vmc_files_free(nt_f, nt_nf);
	nt_nf = 0;
}

static void net_open(int si)
{
	nc_file in[NC_FILES];
	char why[160], ln[200];
	int i;

	net_free();
	progress(NULL, "ONE MOMENT", "Reading the network settings", 0.5f, cards[mc_card].name);
	nt_nf = vmc_ps2_files(&cards[mc_card], si, nt_f, NC_FILES, why, sizeof why);
	if (nt_nf < 0)
	{
		nt_nf = 0;
		snprintf(ln, sizeof ln, "Network settings not read: %s.", why);
		mc_say(ln);
		return;
	}
	for (i = 0; i < nt_nf; i++)
	{
		snprintf(in[i].name, sizeof in[i].name, "%s", nt_f[i].name);
		in[i].data = nt_f[i].data;
		in[i].len = nt_f[i].len;
	}
	if (nc_parse(in, nt_nf, &nt, why, sizeof why))
	{
		net_free();
		snprintf(ln, sizeof ln, "Network settings not read: %s.", why);
		mc_say(ln);
		return;
	}
	net_list();
	nt_dirty = nt_sel = nt_top = nt_leave = 0;
	nt_err[0] = 0;
	if (nc_fix_names(&nt))
	{
		/* 12-08: a setting games cannot load ("CoD": Sony's library finds a setting by its Combination number) */
		nt_dirty = 1;
		snprintf(nt_err, sizeof nt_err, "Renamed so games can use it. Choose Write to the card to keep that.");
	}
	mc_mode = MM_NET;
}

static int net_dns_kind(const nc_combo *c)	/* its preset, or NT_NDNS = another server */
{
	int k;

	for (k = 0; k < NT_NDNS; k++)
		if (!strcmp(c->dns1, nt_dns[k].ip) && (k == NT_NDNS - 1 || !c->dns2[0]))
			return k;
	return NT_NDNS;
}

static void net_summary(const nc_combo *c, char *out, int n)
{
	int k = net_dns_kind(c);
	char a[40];

	if (c->dhcp)
		snprintf(a, sizeof a, "Automatic");
	else
		snprintf(a, sizeof a, "%s", c->addr);
	if (k < NT_NDNS - 1)
		snprintf(out, (size_t)n, "%s  " DOT "  DNS %s", a, nt_dns[k].name);
	else if (k == NT_NDNS - 1)
		snprintf(out, (size_t)n, "%s  " DOT "  DNS from the router", a);
	else
		snprintf(out, (size_t)n, "%s  " DOT "  DNS %s", a, c->dns1);
}

/* the number entry: "a.b.c.d" as 12 digits */
static void net_ip_open(char *dst, const char *what)
{
	unsigned o[4] = { 0, 0, 0, 0 };
	int i;

	if (nc_ip_ok(dst))
		sscanf(dst, "%u.%u.%u.%u", &o[0], &o[1], &o[2], &o[3]);
	for (i = 0; i < 4; i++)
	{
		nt_dg[3 * i] = (char)('0' + o[i] / 100);
		nt_dg[3 * i + 1] = (char)('0' + o[i] / 10 % 10);
		nt_dg[3 * i + 2] = (char)('0' + o[i] % 10);
	}
	nt_dst = dst;
	nt_what = what;
	nt_cur = 0;
	nt_back = mc_mode;
	nt_err[0] = 0;
	mc_mode = MM_NETIP;
}

static void net_ip_done(void)
{
	int i, o[4];

	for (i = 0; i < 4; i++)
	{
		o[i] = (nt_dg[3 * i] - '0') * 100 + (nt_dg[3 * i + 1] - '0') * 10 + (nt_dg[3 * i + 2] - '0');
		if (o[i] > 255)
		{
			snprintf(nt_err, sizeof nt_err, "Each of the four numbers is 255 at most.");
			return;
		}
	}
	snprintf(nt_dst, NC_IP, "%d.%d.%d.%d", o[0], o[1], o[2], o[3]);
	nt_dirty = 1;
	nt_err[0] = 0;
	mc_mode = nt_back;
}

static void net_named(void)
{
	snprintf(nt.c[nt_ed].label, NC_NAME, "%s", kb_name);	/* the label; the Combination<N> key is never typed */
	nt_dirty = 1;
	mc_mode = MM_NETED;
}

static void net_edit(int i)
{
	nt_ed = i;
	nt_row = 0;
	nt_err[0] = 0;
	net_rows();
	mc_mode = MM_NETED;
}

static void net_add(void)
{
	int from = nt_sel < nt_nvis ? nt_vis[nt_sel] : nt_vis[0], k;

	k = nc_add_copy(&nt, from, "");
	if (k < 0)
	{
		snprintf(nt_err, sizeof nt_err, "A memory card holds %d network settings at most.", NC_MC_MAX);
		return;
	}
	snprintf(nt.c[k].label, NC_NAME, "Setting %s", nt.c[k].name + 11);	/* "Setting 3" for Combination3, as Sony's */
	nt_dirty = 1;
	net_list();
	nt_sel = nt_nvis - 1;
	net_edit(k);
}

/* "Write to the card": the folder's files after the changes, in one change; the cards are read again */
static void net_write(void)
{
	nc_file in[NC_FILES], out[NC_FILES];
	vmc_file wf[NC_FILES];
	uint8_t *owned[NC_FILES];
	char why[160], ln[200], name[40];
	u8 st[8];
	int i, nout, nown, si = net_save(&cards[mc_card]), r, at = mc_card;

	if (si < 0)
	{
		snprintf(nt_err, sizeof nt_err, "The network settings save is no longer on this card.");
		return;
	}
	for (i = 0; i < nt_nf; i++)
	{
		snprintf(in[i].name, sizeof in[i].name, "%s", nt_f[i].name);
		in[i].data = nt_f[i].data;
		in[i].len = nt_f[i].len;
	}
	if (nc_build(in, nt_nf, &nt, out, &nout, owned, &nown, why, sizeof why))
	{
		snprintf(nt_err, sizeof nt_err, "Not written: %s.", why);
		return;
	}
	if (!nown)
	{
		net_free();
		mc_mode = MM_BROWSE;
		mc_say("Nothing changed: the card was not written.");
		return;
	}
	for (i = 0; i < nout; i++)
	{
		snprintf(wf[i].name, sizeof wf[i].name, "%s", out[i].name);
		wf[i].data = out[i].data;
		wf[i].len = out[i].len;
	}
	snprintf(name, sizeof name, "%s", cards[mc_card].name);
	progress(NULL, "ONE MOMENT", "Writing the network settings", 0.5f, name);
	vmc_stamp(ui_now_s, st);
	r = vmc_ps2_rewrite(&cards[mc_card], si, wf, nout, st, why, sizeof why);
	for (i = 0; i < nown; i++)
		free(owned[i]);
	if (r)
	{
		/* the card file is untouched; what Prism holds of it is read again (the changes here stay for another try) */
		mc_reload(at);	/* 0.97 test */
		snprintf(nt_err, sizeof nt_err, "Not written: %s.", why);
		return;
	}
	net_free();
	mc_reload(at);	/* 0.97 test */
	si = net_save(&cards[mc_card]);
	mc_sel = si >= 0 ? si : 0;
	mc_top = mc_sel / MC_COLS > MC_ROWS - 1 ? mc_sel / MC_COLS - MC_ROWS + 1 : 0;
	mc_mode = MM_BROWSE;
	snprintf(ln, sizeof ln, "Network settings written to %s. The card as it was is kept in the backups.", name);
	mc_say(ln);
}

static void net_row(int y, int chosen, const char *label, const char *value, col_t vc)
{
	if (chosen)
	{
		rect(112.0f, (float)y - 5.0f, 528.0f, (float)y + 21.0f, RGBA(0x7F, 0xE3, 0xFF, 0x1C));
		frame_rect(112.0f, (float)y - 5.0f, 528.0f, (float)y + 21.0f, 1.0f, GLOW);
	}
	text(F_SMALL, 124, y + 2, chosen ? INK : DIM, label);
	if (value)
		text(F_SMALL, 516 - text_w(F_SMALL, value, 0), y + 2, chosen ? vc : DIM, value);
}

static void net_sheets(void)
{
	char ln[160], t[160];
	int k;

	if (mc_mode == MM_NET)
	{
		int nrow = nt_nvis + 3;

		sheet(96.0f, 84.0f, 544.0f, 412.0f);
		text_centre(F_BOLD, 320, 98, 0, INK, "Network settings");
		snprintf(ln, sizeof ln, "On the card %s%s", cards[mc_card].name, nt_dirty ? "  " DOT "  NOT WRITTEN YET" : "");
		fit(t, sizeof t, F_SMALL, ln, 420);
		text_centre(F_SMALL, 320, 124, 0, nt_dirty ? AMBER : DIM, t);
		for (k = 0; k < NT_ROWS && nt_top + k < nrow; k++)
		{
			int i = nt_top + k, y = 150 + 28 * k;

			if (i < nt_nvis)
			{
				const nc_combo *c = &nt.c[nt_vis[i]];

				net_summary(c, ln, sizeof ln);
				fit(t, sizeof t, F_SMALL, ln, 290);
				fit(ln, sizeof ln, F_SMALL, c->name, 110);
				net_row(y, nt_sel == i, ln, t, DIM);
			}
			else
				net_row(y, nt_sel == i, i == nt_nvis ? "Add a setting (a copy of the chosen one)" : i == nt_nvis + 1 ? "Write to the card" : "Close", NULL, INK);
		}
		if (nt_err[0])
		{
			fit(t, sizeof t, F_SMALL, nt_err, 420);
			text_centre(F_SMALL, 320, 380, 0, AMBER, t);
		}
		else
			text_centre(F_SMALL, 320, 380, 0, FAINT, "X: change  " DOT "  Circle: close  " DOT "  Games show these names");
	}
	else if (mc_mode == MM_NETED || (mc_mode == MM_NETIP && nt_back == MM_NETED))
	{
		const nc_combo *c = &nt.c[nt_ed];
		int dk = net_dns_kind(c);

		sheet(96.0f, 84.0f, 544.0f, 412.0f);
		fit(t, sizeof t, F_BOLD, c->name, 420);	/* what games show: Combination<N> */
		text_centre(F_BOLD, 320, 98, 0, INK, t);
		for (k = 0; k < nt_nrows; k++)
		{
			int y = (nt_nrows > 9 ? 128 + 25 * k : 132 + 28 * k), on = nt_row == k && mc_mode == MM_NETED;

			switch (nt_rows[k])
			{
			case NR_NAME:
				fit(t, sizeof t, F_SMALL, c->label[0] ? c->label : "none", 240);
				net_row(y, on, "Label", t, INK);
				break;
			case NR_ADDR:
				net_row(y, on, "Address", c->dhcp ? "Automatic (from the router)" : "Fixed", INK);
				break;
			case NR_IP:
				net_row(y, on, "IP address", c->addr[0] ? c->addr : "not set", c->addr[0] ? INK : AMBER);
				break;
			case NR_MASK:
				net_row(y, on, "Netmask", c->mask[0] ? c->mask : "not set", c->mask[0] ? INK : AMBER);
				break;
			case NR_GW:
				net_row(y, on, "Router", c->gw[0] ? c->gw : "none", INK);
				break;
			case NR_DNS:
				if (dk < NT_NDNS - 1)
					snprintf(ln, sizeof ln, "< %s  %s >", nt_dns[dk].name, nt_dns[dk].ip);
				else if (dk == NT_NDNS - 1)
					snprintf(ln, sizeof ln, "< From the router >");
				else
					snprintf(ln, sizeof ln, "< %s >", c->dns1);
				net_row(y, on, "DNS", ln, GLOW);
				break;
			case NR_DNS2:
				net_row(y, on, "DNS 2", c->dns2[0] ? c->dns2 : "none", INK);
				break;
			case NR_TOP:
				net_row(y, on, "Make it the first setting", NULL, INK);
				break;
			case NR_DEL:
				net_row(y, on, "Delete this setting", NULL, INK);
				break;
			default:
				net_row(y, on, "Done", NULL, INK);
				break;
			}
		}
		if (nt_err[0])
			fit(t, sizeof t, F_SMALL, nt_err, 420);
		else if (nt_rows[nt_row] == NR_TOP)
			fit(t, sizeof t, F_SMALL, "Games list the settings in this order", 420);
		else if (nt_rows[nt_row] == NR_DNS)
			fit(t, sizeof t, F_SMALL, "Left / right: the next server  " DOT "  X: type one in", 420);
		else
			fit(t, sizeof t, F_SMALL, "X: change  " DOT "  Circle: back to the list", 420);
		text_centre(F_SMALL, 320, 384, 0, nt_err[0] ? AMBER : FAINT, t);
	}
	if (mc_mode == MM_NETIP)
	{
		float x0 = 220.0f;

		sheet(170.0f, 170.0f, 470.0f, 330.0f);
		text_centre(F_BOLD, 320, 184, 0, INK, nt_what);
		for (k = 0; k < 12; k++)
		{
			float cx = x0 + k * 16.0f + (k / 3) * 8.0f;
			char d[2] = { nt_dg[k], 0 };

			if (k == nt_cur)
			{
				rect(cx - 7.0f, 220.0f, cx + 9.0f, 246.0f, RGBA(0x7F, 0xE3, 0xFF, 0x1C));
				frame_rect(cx - 7.0f, 220.0f, cx + 9.0f, 246.0f, 1.0f, GLOW);
			}
			text_centre(F_BODY, (int)cx + 1, 224, 0, k == nt_cur ? INK : DIM, d);
			if (k % 3 == 2 && k < 11)
				text_centre(F_BODY, (int)(cx + 13.0f), 224, 0, DIM, ".");
		}
		text_centre(F_SMALL, 320, 262, 0, FAINT, "Up / down: the digit  " DOT "  Left / right: move");
		text_centre(F_SMALL, 320, 280, 0, FAINT, "X: done  " DOT "  Circle: back, nothing changes");
		if (nt_err[0])
		{
			fit(t, sizeof t, F_SMALL, nt_err, 280);
			text_centre(F_SMALL, 320, 302, 0, AMBER, t);
		}
	}
}

/* the pad on the three network sheets; always 0 (the screen stays) */
static int net_pad(unsigned pressed)
{
	if (mc_mode == MM_NETIP)
	{
		char *d = &nt_dg[nt_cur];

		if (pressed & PAD_UP)
			*d = *d == '9' ? '0' : (char)(*d + 1);
		if (pressed & PAD_DOWN)
			*d = *d == '0' ? '9' : (char)(*d - 1);
		if (pressed & PAD_LEFT)
			nt_cur = nt_cur ? nt_cur - 1 : 11;
		if (pressed & PAD_RIGHT)
			nt_cur = nt_cur < 11 ? nt_cur + 1 : 0;
		if (pressed & (PAD_CIRCLE | PAD_TRIANGLE))
		{
			nt_err[0] = 0;
			mc_mode = nt_back;
		}
		else if (pressed & (PAD_CROSS | PAD_START))
			net_ip_done();
		return 0;
	}
	if (mc_mode == MM_NETED)
	{
		nc_combo *c = &nt.c[nt_ed];
		int r = nt_rows[nt_row];

		if (pressed & PAD_UP)
			nt_row = nt_row ? nt_row - 1 : nt_nrows - 1;
		if (pressed & PAD_DOWN)
			nt_row = nt_row < nt_nrows - 1 ? nt_row + 1 : 0;
		if (pressed & (PAD_UP | PAD_DOWN))
			nt_err[0] = 0;
		if (r == NR_DNS && (pressed & (PAD_LEFT | PAD_RIGHT)))
		{
			int k = net_dns_kind(c);

			k = (pressed & PAD_RIGHT) ? (k >= NT_NDNS - 1 ? 0 : k + 1) : (k == 0 || k == NT_NDNS ? NT_NDNS - 1 : k - 1);
			snprintf(c->dns1, NC_IP, "%s", nt_dns[k].ip);
			c->dns2[0] = 0;
			nt_dirty = 1;
		}
		if (r == NR_ADDR && (pressed & (PAD_LEFT | PAD_RIGHT)))
			pressed |= PAD_CROSS;
		if (pressed & (PAD_CIRCLE | PAD_TRIANGLE))
		{
			net_list();
			mc_mode = MM_NET;
			nt_err[0] = 0;
		}
		else if (pressed & PAD_CROSS)
			switch (r)
			{
			case NR_NAME:
				kb_open(KB_NETNAME);	/* below: the label, not a card's name */
				snprintf(kb_name, sizeof kb_name, "%s", c->label);
				break;
			case NR_ADDR:
				c->dhcp ^= 1;
				nt_dirty = 1;
				if (!c->dhcp && !c->addr[0])
				{
					/* a fixed address starts from another fixed setting's network, if there is one */
					int i;

					for (i = 0; i < nt.n; i++)
						if (!nt.c[i].deleted && !nt.c[i].dhcp && nt.c[i].addr[0] && i != nt_ed)
						{
							snprintf(c->addr, NC_IP, "%s", nt.c[i].addr);
							snprintf(c->mask, NC_IP, "%s", nt.c[i].mask);
							snprintf(c->gw, NC_IP, "%s", nt.c[i].gw);
							break;
						}
					if (!c->mask[0])
						snprintf(c->mask, NC_IP, "255.255.255.0");
				}
				net_rows();
				break;
			case NR_IP:
				net_ip_open(c->addr, "IP address");
				break;
			case NR_MASK:
				net_ip_open(c->mask, "Netmask");
				break;
			case NR_GW:
				net_ip_open(c->gw, "Router");
				break;
			case NR_DNS:
				net_ip_open(c->dns1, "DNS server");
				break;
			case NR_DNS2:
				if (!c->dns1[0])
					snprintf(nt_err, sizeof nt_err, "Choose DNS first: a second server goes with a first.");
				else
					net_ip_open(c->dns2, "DNS 2");
				break;
			case NR_TOP:
				nt.top = nt_ed;
				nt_dirty = 1;
				net_list();
				nt_sel = 0;
				nt_top = 0;
				mc_mode = MM_NET;
				break;
			case NR_DEL:
			{
				int i, live = 0;

				for (i = 0; i < nt.n; i++)
					live += !nt.c[i].deleted;
				if (live <= 1)
				{
					snprintf(nt_err, sizeof nt_err, "Keep at least one setting.");
					break;
				}
				c->deleted = 1;
				nt_dirty = 1;
				net_list();
				if (nt_sel >= nt_nvis)
					nt_sel = nt_nvis - 1;
				mc_mode = MM_NET;
				break;
			}
			default:
				net_list();
				mc_mode = MM_NET;
				break;
			}
		if ((pressed & PAD_SQUARE) && r == NR_DNS2 && c->dns2[0])
		{
			c->dns2[0] = 0;		/* Square: no second server */
			nt_dirty = 1;
		}
		return 0;
	}
	/* MM_NET */
	{
		int nrow = nt_nvis + 3;

		if (pressed & PAD_UP)
			nt_sel = nt_sel ? nt_sel - 1 : nrow - 1;
		if (pressed & PAD_DOWN)
			nt_sel = nt_sel < nrow - 1 ? nt_sel + 1 : 0;
		if (nt_sel < nt_top)
			nt_top = nt_sel;
		if (nt_sel >= nt_top + NT_ROWS)
			nt_top = nt_sel - NT_ROWS + 1;
		if (pressed & (PAD_UP | PAD_DOWN))
		{
			nt_err[0] = 0;
			nt_leave = 0;
		}
		if (pressed & (PAD_CIRCLE | PAD_TRIANGLE))
		{
			if (nt_dirty && !nt_leave)
			{
				snprintf(nt_err, sizeof nt_err, "Not written yet. Circle again leaves the changes; or choose Write to the card.");
				nt_leave = 1;
			}
			else
			{
				net_free();
				mc_mode = MM_BROWSE;
				if (nt_dirty)
					mc_say("The network settings were not changed on the card.");
			}
		}
		else if (pressed & PAD_CROSS)
		{
			nt_leave = 0;
			if (nt_sel < nt_nvis)
				net_edit(nt_vis[nt_sel]);
			else if (nt_sel == nt_nvis)
				net_add();
			else if (nt_sel == nt_nvis + 1)
				net_write();
			else if (!nt_dirty)
			{
				net_free();
				mc_mode = MM_BROWSE;
			}
			else
			{
				nt_sel = nt_nvis + 2;
				snprintf(nt_err, sizeof nt_err, "Not written yet. Circle leaves the changes; or choose Write to the card.");
				nt_leave = 1;
			}
		}
	}
	return 0;
}

void mc_draw(void)
{
	char ln[120], t[90];
	card_t *cd;
	save_t *s;
	int r, c, x;

	if (mc_card >= n_cards)
		mc_card = 0;
	mc_draws++;	/* 0.97 test 2: mc_step reads ahead only while this screen is drawn */
	if (n_cards && !cards[mc_card].loaded && mc_mode == MM_BROWSE)
	{
		/* 0.97 test 2: the tab moves now; mc_step reads the card next frame */
		top_bar("MEMORY CARD");
		tabs();
		text_centre(F_BODY, 320, 200, 1, DIM, "Reading this card...");
		mc_wait_shown = 1;
		return;
	}
	if (n_cards && !cards[mc_card].loaded)
		vmc_focus(mc_card, -1);	/* 0.97 test: the card on screen is read whole */
	cd = n_cards ? &cards[mc_card] : NULL;
	s = cd && cd->n ? &cd->saves[mc_sel] : NULL;

	top_bar("MEMORY CARD");
	if (!cd)
	{
		text_centre(F_HEAD, 320, 176, 0, INK, "No memory cards");
		text_centre(F_BODY, 320, 222, 0, DIM, "The console has no virtual memory cards yet.");
		text_centre(F_BODY, 320, 248, 0, DIM, "START makes a new one.");	/* v0.79 */
		legend_line();
		c = legend_item(LEFT, -1, "START", "New card");
		legend_icon(c, 3, "Menu");
		card_sheets();
		return;
	}
	tabs();
	if (cd->ok)
	{
		if (cd->more)
			snprintf(ln, sizeof ln, "%d OF %d SAVES", cd->n, cd->n + cd->more);	/* never silently fewer; short: the title is beside it */
		else
			snprintf(ln, sizeof ln, "%d SAVE%s", cd->n, cd->n == 1 ? "" : "S");
		snprintf(t, sizeof t, "  " DOT "  %d KB FREE", cd->free_kb);
		top_right(ln, DIM, t, FAINT);
	}

	if (!cd->ok)
	{
		text_centre(F_HEAD, 320, 176, 0, INK, "Card not readable");
		text_centre(F_BODY, 320, 222, 0, DIM, "This card file is not a formatted memory card.");
	}
	else if (!s)
		text_centre(F_HEAD, 320, 190, 0, INK, "No saves on this card");
	else
	{
		for (r = 0; r < MC_ROWS; r++)
		{
			for (c = 0; c < MC_COLS; c++)
			{
				int i = (mc_top + r) * MC_COLS + c, chosen = i == mc_sel;
				float cx = 104.0f + c * 144.0f, cy = 150.0f + r * 104.0f;
				float bob = 5.0f * fsin(frame / 260.0f + i * 0.19f), size = chosen ? 112.0f : 80.0f;
				float turn = (chosen ? frame / 300.0f : frame / 900.0f) + i * 0.13f;
				save_t *e;

				if (i >= cd->n)
					continue;
				e = &cd->saves[i];
				if (chosen)
					quad(cx - 58.0f, cy + 46.0f, cx + 58.0f, cy + 46.0f, cx - 34.0f, cy + 54.0f, cx + 34.0f, cy + 54.0f,
						RGBA(0x7F, 0xE3, 0xFF, 0x30), RGBA(0x7F, 0xE3, 0xFF, 0x30), RGBA(0x7F, 0xE3, 0xFF, 0x00), RGBA(0x7F, 0xE3, 0xFF, 0x00));
				if (e->icon && cd->ps1)
					ps1_icon_draw(e, cx, cy + bob, size, chosen ? 0x80 : 0x74);
#ifdef MC_LIVE_ICONS	/* host/rsx_host.sh: the CPU drawing with live icons too, to compare like with like */
				else if (0)
#else
				else if (e->icon && !chosen && !GFX_GPU)
#endif
				{
					/* v0.67: only while the CPU draws; the RSX turns every icon live (the branch below) */
					/* v0.27: a still, drawn once at the angle the icon had at frame 0 */
					if (!e->still)
						make_still(e, i * 0.13f);
					if (e->still)
						blit_keyed(e->still, e->sw, e->sh, STILL_KEY, cx, cy + bob, e->sox, e->soy, 0x74);
					else
						icon_draw(e, cx, cy + bob, size, turn, 0x74);
				}
				else if (e->icon)
					icon_draw(e, cx, cy + bob, size, turn, chosen ? 0x80 : 0x74);
				else
				{
					float w = size * 0.30f * (0.35f + 0.65f * (fcos(turn * 3.0f) < 0.0f ? -fcos(turn * 3.0f) : fcos(turn * 3.0f)));

					frame_rect(cx - w, cy + bob - size * 0.30f, cx + w, cy + bob + size * 0.30f, 2.0f, chosen ? GLOW : FAINT);
				}
			}
		}
		fit(ln, sizeof ln, F_BOLD, s->title, RIGHT - LEFT);
		text_centre(F_BOLD, 320, 318, 0, INK, ln);
		if (cd->ps1)
			snprintf(ln, sizeof ln, "%s  " DOT "  %d BLOCK%s", s->dir, s->blocks, s->blocks == 1 ? "" : "S");
		else if (s->when[0])
			snprintf(ln, sizeof ln, "%s  " DOT "  %u KB  " DOT "  %s", s->dir, (s->bytes + 1023) / 1024, s->when);
		else
			snprintf(ln, sizeof ln, "%s  " DOT "  %u KB", s->dir, (s->bytes + 1023) / 1024);
		fit(t, sizeof t, F_SMALL, ln, RIGHT - LEFT);
		text_centre(F_SMALL, 320, 346, 1, DIM, t);
		snprintf(ln, sizeof ln, "%d OF %d", mc_sel + 1, cd->n);
		text_centre(F_SMALL, 320, 364, 1, FAINT, ln);
	}
	if (mc_note_until > frame)
		text_centre(F_SMALL, 320, 380, 0, AMBER, mc_note);

	legend_line();
	x = LEFT;
	if (s)
		x = legend_icon(x, 0, "Options");
	if (cd->ok && !cd->ps1)
		x = legend_icon(x, 1, "Bring in");	/* v0.67: a save file from a USB drive or a card */
	x = legend_item(x, -1, "L1 R1", "Card");
	x = legend_item(x, -1, "START", "Cards");	/* v0.79 */
	x = legend_item(x, -1, "SELECT", "Reread");
	legend_icon(x, 3, "Menu");

	if (mc_mode == MM_OPTIONS && s)
	{
		int k, rows = mc_npick < MC_OROWS ? mc_npick : MC_OROWS, more = mc_npick > MC_OROWS, cr = opt_row(mc_pick);
		int many = (cr == OR_COPY && mc_ntarget > 1) || (cr == OR_SEND && mc_ndev > 1);	/* 0.97 test 8: Left / Right */
		int y0 = 138, h = 52 + 36 * rows + (more ? 18 : 0) + 20;

		if (y0 + h > 436)
			y0 = 436 - h;	/* v0.67: more rows with the places to send to */
		sheet(156.0f, (float)y0, 484.0f, (float)(y0 + h));
		fit(ln, sizeof ln, F_SMALL, s->title, 300);
		text_centre(F_SMALL, 320, y0 + 14, 1, DIM, ln);
		if (more)
		{
			/* 0.97 test 5: arrows where rows are hidden, and where the chosen row is */
			float ax = 472.0f, ty = (float)y0 + 44.0f, by = (float)(y0 + 48 + 36 * rows) - 8.0f;

			if (mc_otop > 0)
				quad(ax, ty, ax, ty, ax - 6.0f, ty + 7.0f, ax + 6.0f, ty + 7.0f, GLOW, GLOW, GLOW, GLOW);
			if (mc_otop + rows < mc_npick)
				quad(ax - 6.0f, by, ax + 6.0f, by, ax, by + 7.0f, ax, by + 7.0f, GLOW, GLOW, GLOW, GLOW);
			snprintf(ln, sizeof ln, "%d OF %d", mc_pick + 1, mc_npick);
			text_centre(F_SMALL, 320, y0 + 48 + 36 * rows - 4, 1, FAINT, ln);
		}
		for (k = 0; k < rows; k++)
		{
			int i = mc_otop + k, r = opt_row(i), y = y0 + 48 + 36 * k;	/* 12-08: "Network settings" first on the BWNETCNF save */

			if (r == OR_NET)
				strcpy(ln, "Network settings");
			else if (r == OR_COPY)
				snprintf(ln, sizeof ln, "Copy to %s", cards[mc_targets[mc_tsel]].name);
			else if (r == OR_SEND)
				snprintf(ln, sizeof ln, "Send to %s", sf_dev[mc_dsel].name);
			else if (r == OR_DEL)
				strcpy(ln, "Delete");
			else
				strcpy(ln, "Cancel");
			sheet_item(y, mc_pick == i, ln);	/* 0.97 test 5: not cut first, so the chosen row's long name scrolls */
			if (mc_pick == i && many)
			{
				/* 0.97 test 8: the arrows either side of the row: Left / Right changes the card or the place */
				float my = (float)y + 9.0f;

				quad(170.0f, my, 170.0f, my, 164.0f + 12.0f, my - 6.0f, 164.0f + 12.0f, my + 6.0f, GLOW, GLOW, GLOW, GLOW);
				quad(470.0f, my, 470.0f, my, 464.0f, my - 6.0f, 464.0f, my + 6.0f, GLOW, GLOW, GLOW, GLOW);
			}
		}
		if (many)
			snprintf(ln, sizeof ln, "LEFT RIGHT  " DOT "  %s %d OF %d", cr == OR_COPY ? "CARD" : "PLACE",
				(cr == OR_COPY ? mc_tsel : mc_dsel) + 1, cr == OR_COPY ? mc_ntarget : mc_ndev);
		else
			ln[0] = 0;
		if (ln[0])
			text_centre(F_SMALL, 320, y0 + h - 22, 1, DIM, ln);
	}
	else if (mc_mode == MM_FILES)
	{
		/* v0.67: the save files found (savefiles.h), to bring one into this card */
		int k;

		sheet(96.0f, 92.0f, 544.0f, 372.0f);
		text_centre(F_BOLD, 320, 106, 0, INK, "Bring in a save");
		snprintf(ln, sizeof ln, "Into the card %s", cd->name);
		fit(t, sizeof t, F_SMALL, ln, 420);
		text_centre(F_SMALL, 320, 136, 0, DIM, t);
		for (k = 0; k < MC_FROWS && mc_ftop + k < n_sf_file; k++)
		{
			const sf_file_t *f = &sf_file[mc_ftop + k];
			int y = 166 + 26 * k, chosen = mc_ftop + k == mc_fsel;

			if (chosen)
			{
				rect(112.0f, (float)y - 4.0f, 528.0f, (float)y + 20.0f, RGBA(0x7F, 0xE3, 0xFF, 0x1C));
				frame_rect(112.0f, (float)y - 4.0f, 528.0f, (float)y + 20.0f, 1.0f, GLOW);
			}
			fit(t, sizeof t, F_SMALL, f->save, 250);
			text(F_SMALL, 122, y, chosen ? INK : DIM, t);
			snprintf(ln, sizeof ln, "%s  " DOT "  %u KB", f->dev, f->kb);
			text(F_SMALL, 518 - text_w(F_SMALL, ln, 0), y, chosen ? DIM : FAINT, ln);
		}
		snprintf(ln, sizeof ln, "%d OF %d", mc_fsel + 1, n_sf_file);
		text_centre(F_SMALL, 320, 350, 1, FAINT, ln);
	}
	else if (mc_mode == MM_ASK && (s || mc_act == ACT_BRING))
	{
		sheet(150.0f, 138.0f, 490.0f, 304.0f);
		if (mc_act == ACT_BRING)
		{
			/* v0.67 */
			const sf_file_t *f = &sf_file[mc_fsel];

			text_centre(F_BOLD, 320, 154, 0, INK, "Bring this save in?");
			fit(ln, sizeof ln, F_BODY, f->save, 310);
			text_centre(F_BODY, 320, 188, 0, DIM, ln);
			snprintf(ln, sizeof ln, "From %s, into %s.", f->dev, cd->name);
			fit(t, sizeof t, F_SMALL, ln, 320);
			text_centre(F_SMALL, 320, 216, 0, DIM, t);
		}
		else
		{
		text_centre(F_BOLD, 320, 154, 0, INK, mc_act >= 0 ? "Copy this save?" : mc_ask2 ? "Delete it from this card afterwards?"
			: IS_SEND(mc_act) ? "Send this save?" : "Delete this save?");
		fit(ln, sizeof ln, F_BODY, s->title, 310);
		text_centre(F_BODY, 320, 188, 0, DIM, ln);
		if (mc_ask2)
		{
			/* v0.76 (Bananafuzzbuddy, 11-25: "after the confirmation I want it to ask if i want to delete the original
			 * to which i can say yes or no") */
			snprintf(ln, sizeof ln, "The file on %s is read back first.", sf_dev[ACT_SEND - mc_act].name);
			text_centre(F_SMALL, 320, 226, 0, mc_pick ? AMBER : FAINT, mc_pick ? "Yes: the save is then deleted from this card for good." : "No: the save stays on the card too.");
		}
		else if (mc_act >= 0)
			snprintf(ln, sizeof ln, "It will be copied to %s.", cards[mc_act].name);
		else if (IS_SEND(mc_act))
		{
			/* v0.67: a second, smaller line says what happens to a file already there */
			snprintf(ln, sizeof ln, "To %s, in its folder " SF_DIR ".", sf_dev[ACT_SEND - mc_act].name);
			text_centre(F_SMALL, 320, 226, 0, sf_exists(ACT_SEND - mc_act, s->dir) ? AMBER : FAINT,
				sf_exists(ACT_SEND - mc_act, s->dir) ? "The file already there for this save is replaced." : "Next: whether it also leaves this card.");
		}
		else
			snprintf(ln, sizeof ln, "It will be gone from %s for good.", cd->name);
		fit(t, sizeof t, F_SMALL, ln, 320);
		text_centre(F_SMALL, 320, IS_SEND(mc_act) ? 208 : 216, 0, mc_act >= 0 || IS_SEND(mc_act) ? DIM : AMBER, t);
		}
		for (c = 0; c < 2; c++)
		{
			float bx = c ? 330.0f : 200.0f;

			if (mc_pick == c)
			{
				rect(bx, 250.0f, bx + 110.0f, 280.0f, RGBA(0x7F, 0xE3, 0xFF, 0x1C));
				frame_rect(bx, 250.0f, bx + 110.0f, 280.0f, 1.0f, GLOW);
			}
			text_centre(F_BODY, (int)bx + 55, 256, 0, mc_pick == c ? INK : DIM, c ? "Yes" : "No");
		}
	}
	card_sheets();	/* v0.79 */
	net_sheets();	/* 12-08 */
}

/* ---- pad ---- */

static void do_action(void)
{
	char why[160], ln[200], want[33];
	card_t *cd = &cards[mc_card];
	int r, keep = mc_sel;

	want[0] = 0;
	if (mc_act == ACT_BRING)
	{
		/* v0.67: a save file into this card (vmcw.c keeps the card as it was first, as for every change) */
		const sf_file_t *f = &sf_file[mc_fsel];

		progress(NULL, "ONE MOMENT", "Bringing the save in", 0.5f, f->dev);
		r = vmc_import_psu(f->path, cd, why, sizeof why);
		if (r == 0)
		{
			snprintf(ln, sizeof ln, "Brought in from %s.", f->dev);
			snprintf(want, sizeof want, "%s", f->save);
		}
		else
			snprintf(ln, sizeof ln, "Not brought in: %s.", why);
	}
	else if (IS_SEND(mc_act))
	{
		/* v0.67: the save as a file on a USB drive or a card; the card itself is not changed */
		char shown[80];
		int d = ACT_SEND - mc_act;

		progress(NULL, "ONE MOMENT", "Writing the save file", 0.5f, sf_dev[d].name);
		r = sf_export(cd, mc_sel, d, shown, sizeof shown, why, sizeof why);
		if (r == 0)
			snprintf(ln, sizeof ln, "Written to %s: %s", sf_dev[d].name, shown);
		else
			snprintf(ln, sizeof ln, "Not written: %s.", why);
		if (r != 0 || !mc_move)
		{
			mc_move = 0;
			mc_say(ln);
			return;		/* nothing on the cards changed: no need to read them again */
		}
		/* v0.75: the file is written and was read back (sf_export): the save may leave the card */
		mc_move = 0;
		progress(NULL, "ONE MOMENT", "Deleting the save from the card", 0.8f, cd->name);
		r = vmc_delete(cd, mc_sel, why, sizeof why);
		if (r == 0)
			snprintf(ln, sizeof ln, "Moved to %s: %s", sf_dev[d].name, shown);
		else
			snprintf(ln, sizeof ln, "Written to %s, but not deleted from the card: %s.", sf_dev[d].name, why);
		/* falls through to the reload below: the card changed */
	}
	else if (mc_act >= 0)
	{
		int to = mc_act;

		progress(NULL, "ONE MOMENT", "Copying the save", 0.5f, cards[to].name);
		vmc_focus(mc_card, to);	/* 0.97 test: the target is read whole only now */
		if (!cards[to].ok)
		{
			r = -1;
			snprintf(why, sizeof why, "%s is not a readable memory card", cards[to].name);
		}
		else
			r = vmc_copy(cd, mc_sel, &cards[to], why, sizeof why);
		if (r == 0)
			snprintf(ln, sizeof ln, "Copied to %s.", cards[to].name);
		else
			snprintf(ln, sizeof ln, "Not copied: %s.", why);
	}
	else
	{
		progress(NULL, "ONE MOMENT", "Deleting the save", 0.5f, cd->name);
		r = vmc_delete(cd, mc_sel, why, sizeof why);
		if (r == 0)
			strcpy(ln, "Deleted.");
		else
			snprintf(ln, sizeof ln, "Not deleted: %s.", why);
	}
	/* read every card again from the hard disk: the screen shows what is really there */
	{
		int at = mc_card;

		mc_reload(at);	/* 0.97 test: and read the one on screen */
		mc_sel = keep < cards[mc_card].n ? keep : (cards[mc_card].n ? cards[mc_card].n - 1 : 0);
		if (want[0])
		{
			/* v0.67: the save just brought in is the one chosen */
			int k;

			for (k = 0; k < cards[mc_card].n; k++)
				if (!strcmp(cards[mc_card].saves[k].dir, want))
					mc_sel = k;
		}
		mc_top = mc_sel / MC_COLS > MC_ROWS - 1 ? mc_sel / MC_COLS - MC_ROWS + 1 : 0;
	}
	mc_say(ln);
}

int mc_pad(unsigned pressed)
{
	card_t *cd = n_cards ? &cards[mc_card] : NULL;
	int n, i;

	if (pressed)
		mc_pressed_at = frame;	/* 0.97 test 2: nothing is read ahead while the pad is busy */
	/* 0.97 test 2: anything but a move or a way out on a card not read yet reads it first */
	if (cd && !cd->loaded && mc_mode == MM_BROWSE && (pressed & ~(unsigned)(PAD_L1 | PAD_R1 | PAD_L2 | PAD_R2 | PAD_CIRCLE | PAD_TRIANGLE | PAD_SELECT)))
	{
		vmc_focus(mc_card, -1);
		mc_wait_shown = 0;
	}
	n = cd ? cd->n : 0;

	if (mc_mode == MM_NET || mc_mode == MM_NETED || mc_mode == MM_NETIP)
		return net_pad(pressed);	/* 12-08 */
	if (mc_mode == MM_CARD)
	{
		/* v0.79 */
		if (pressed & PAD_UP)
			cm_pick = cm_pick ? cm_pick - 1 : cm_n - 1;
		if (pressed & PAD_DOWN)
			cm_pick = cm_pick < cm_n - 1 ? cm_pick + 1 : 0;
		if (pressed & (PAD_CIRCLE | PAD_TRIANGLE | PAD_START))
			mc_mode = MM_BROWSE;
		else if (pressed & PAD_CROSS)
		{
			int o = cm_opt[cm_pick];

			mc_mode = MM_BROWSE;
			if (o == CM_RENAME && cd && !strcasecmp(cd->name, PRISM_PS1_CARD))
				mc_say("PS1 games started from Prism save to this card by this name: it keeps the name.");
			else if ((o == CM_NEW2 || o == CM_NEW1 || o == CM_NEW32 || o == CM_NEW32ONE) && n_cards + (o == CM_NEW32 ? VMC_BANKS : 1) > MC_CARDS)
				mc_say("Prism lists 256 cards at most: there is no room for another.");	/* 0.97 test: was eight */
			else if (o == CM_NEW32ONE && card32_state(chk.nonbc, chk.hen, chk.ne, ne_prism_exact()) != CARD32_OK)
			{
				/* no card is made that no game here could use */
				mc_say(card32_state(chk.nonbc, chk.hen, chk.ne, ne_prism_exact()) == CARD32_OLD_NETEMU
					? "A 32 MB card needs the new PS2 netemu: Settings, PS2 netemu, Update."
					: card32_state(chk.nonbc, chk.hen, chk.ne, ne_prism_exact()) == CARD32_UNSURE
					? "Prism cannot tell which PS2 netemu is installed: install the Prism .pkg again."
					: "A 32 MB card needs Prism's PS2 netemu: Settings, PS2 netemu, Install.");
			}
			else if (o == CM_DELETE && cd)
			{
				mc_mode = MM_DELCARD;	/* 0.97 test */
				dc_step = 1;
				dc_yes = 0;
			}
			else if (o == CM_NET)
				net_open(net_save(cd));	/* 12-08 */
			else if (o != CM_CANCEL)
				kb_open(o);
		}
		return 0;
	}
	if (mc_mode == MM_DELCARD)
	{
		/* 0.97 test */
		if (pressed & (PAD_LEFT | PAD_RIGHT))
			dc_yes ^= 1;
		if (pressed & (PAD_CIRCLE | PAD_TRIANGLE))
			mc_mode = MM_BROWSE;
		else if (pressed & PAD_CROSS)
		{
			if (!dc_yes)
				mc_mode = MM_BROWSE;
			else if (dc_step == 1)
			{
				dc_step = 2;
				dc_yes = 0;	/* the second question starts on "No" too */
			}
			else
			{
				mc_mode = MM_BROWSE;
				delete_card();
			}
		}
		return 0;
	}
	if (mc_mode == MM_NAME)
	{
		size_t l = strlen(kb_name);

		if (pressed & PAD_LEFT)
			kb_x = kb_x ? kb_x - 1 : KB_COLS - 1;
		if (pressed & PAD_RIGHT)
			kb_x = kb_x < KB_COLS - 1 ? kb_x + 1 : 0;
		if (pressed & PAD_UP)
			kb_y = kb_y ? kb_y - 1 : KB_ROWS - 1;
		if (pressed & PAD_DOWN)
			kb_y = kb_y < KB_ROWS - 1 ? kb_y + 1 : 0;
		if (pressed & PAD_TRIANGLE)
			kb_low ^= 1;
		if ((pressed & PAD_SQUARE) && l)
		{
			kb_name[--l] = 0;
			kb_err[0] = 0;
		}
		if (pressed & PAD_CROSS)
		{
			char ch = kb_char(kb_x, kb_y);

			kb_err[0] = 0;
			if (ch == 1)
				kb_low ^= 1;
			else if ((int)l >= kb_max())
				snprintf(kb_err, sizeof kb_err, "A card's name has %d characters at most here.", kb_max());
			else if (!(ch == ' ' && l == 0))
			{
				kb_name[l] = ch;
				kb_name[l + 1] = 0;
			}
		}
		if (pressed & PAD_CIRCLE)
			mc_mode = kb_for == KB_NETNAME ? MM_NETED : MM_BROWSE;	/* 12-08: back to the setting */
		else if (pressed & PAD_START)
			kb_commit();
		return 0;
	}
	if (mc_mode == MM_OPTIONS)
	{
		if (pressed & PAD_UP)
			mc_pick = mc_pick ? mc_pick - 1 : mc_npick - 1;
		if (pressed & PAD_DOWN)
			mc_pick = mc_pick < mc_npick - 1 ? mc_pick + 1 : 0;
		mc_otop = opt_top(mc_pick, mc_otop, mc_npick);	/* 0.97 test 5 */
		if (pressed & (PAD_LEFT | PAD_RIGHT))
		{
			/* 0.97 test 8: the card (or place) on the one Copy (Send) row */
			int d = (pressed & PAD_LEFT) ? -1 : 1, r = opt_row(mc_pick);

			if (r == OR_COPY)
			{
				mc_tsel = (mc_tsel + d + mc_ntarget) % mc_ntarget;
				snprintf(mc_tname, sizeof mc_tname, "%s", cards[mc_targets[mc_tsel]].name);
			}
			else if (r == OR_SEND)
				mc_dsel = (mc_dsel + d + mc_ndev) % mc_ndev;
		}
		if (pressed & (PAD_CIRCLE | PAD_TRIANGLE))
			mc_mode = MM_BROWSE;
		else if (pressed & PAD_CROSS)
		{
			int r = opt_row(mc_pick);	/* 0.97 test 8 */

			if (r == OR_NET)
			{
				mc_mode = MM_BROWSE;
				net_open(mc_sel);
				return 0;
			}
			if (r == OR_COPY)
				mc_act = mc_targets[mc_tsel];
			else if (r == OR_SEND)
				mc_act = ACT_SEND - mc_dsel;
			else if (r == OR_DEL)
				mc_act = -1;
			else
			{
				mc_mode = MM_BROWSE;
				return 0;
			}
			mc_mode = MM_ASK;
			mc_pick = 0;		/* the question starts on "No" */
			mc_move = mc_ask2 = 0;	/* v0.76 */
		}
		return 0;
	}
	if (mc_mode == MM_ASK)
	{
		if (pressed & (PAD_LEFT | PAD_RIGHT))
			mc_pick ^= 1;
		if (pressed & (PAD_CIRCLE | PAD_TRIANGLE))
		{
			mc_mode = MM_BROWSE;	/* at either question: nothing is sent */
			mc_move = mc_ask2 = 0;
		}
		else if (pressed & PAD_CROSS)
		{
			if (mc_ask2)
			{
				/* v0.76: the second answer; either way the save is sent now */
				mc_move = mc_pick;
				mc_ask2 = 0;
				mc_mode = MM_BROWSE;
				if (n)
					do_action();
			}
			else if (mc_pick == 1 && n && IS_SEND(mc_act))
			{
				mc_ask2 = 1;		/* v0.76: "Yes, send it": now, should it leave the card? */
				mc_pick = 0;		/* starts on "No" */
			}
			else
			{
				mc_mode = MM_BROWSE;
				if (mc_pick == 1 && (n || mc_act == ACT_BRING))
					do_action();
			}
		}
		return 0;
	}
	if (mc_mode == MM_FILES)
	{
		/* v0.67 */
		if ((pressed & PAD_UP) && mc_fsel > 0)
			mc_fsel--;
		if ((pressed & PAD_DOWN) && mc_fsel < n_sf_file - 1)
			mc_fsel++;
		if (mc_fsel < mc_ftop)
			mc_ftop = mc_fsel;
		if (mc_fsel >= mc_ftop + MC_FROWS)
			mc_ftop = mc_fsel - MC_FROWS + 1;
		if (pressed & (PAD_CIRCLE | PAD_TRIANGLE | PAD_SQUARE))
			mc_mode = MM_BROWSE;
		else if ((pressed & PAD_CROSS) && n_sf_file)
		{
			mc_act = ACT_BRING;
			mc_mode = MM_ASK;
			mc_pick = 0;		/* the question starts on "No" */
			mc_move = mc_ask2 = 0;	/* v0.76 */
		}
		return 0;
	}
	if (pressed & (PAD_CIRCLE | PAD_TRIANGLE))
		return 1;
	if (pressed & PAD_START)
	{
		cm_open();	/* v0.79: also with no card at all */
		return 0;
	}
	if (!cd)
		return 0;
	if (pressed & (PAD_L1 | PAD_R1))
	{
		mc_card = tab_step((pressed & PAD_R1) ? 1 : -1);	/* 0.97 test: a 32 MB card is one tab */
		mc_sel = mc_top = 0;
		mc_wait_shown = 0;	/* 0.97 test 2: read by mc_step, after its tab shows */
		return 0;
	}
	if ((pressed & (PAD_L2 | PAD_R2)) && cd->bank)
	{
		int at[VMC_BANKS];

		if (tab_cards(at) == VMC_BANKS)
		{
			mc_card = at[((cd->bank - 1) + ((pressed & PAD_R2) ? 1 : VMC_BANKS - 1)) % VMC_BANKS];	/* 0.97 test: the other parts */
			mc_sel = mc_top = 0;
			mc_wait_shown = 0;	/* 0.97 test 2 */
		}
		return 0;
	}
	if (pressed & PAD_SELECT)
	{
		mc_open();
		return 0;
	}
	if (pressed & PAD_SQUARE)
	{
		/* v0.67: bring a save file in. Only PS2 saves travel as .psu files */
		if (!cd->ok || cd->ps1)
			mc_say("Save files (.psu) hold PS2 saves: choose a PS2 card with L1 or R1 first.");
		else
		{
			progress(NULL, "ONE MOMENT", "Looking for save files", 0.5f, "The folder " SF_DIR " on USB drives and cards");
			sf_scan_devs();
			sf_scan_files();
			if (!n_sf_file)
				mc_say("No save files found. They go in a folder " SF_DIR " on a USB drive or a card, as .psu files.");
			else
			{
				mc_fsel = mc_ftop = 0;
				mc_mode = MM_FILES;
			}
		}
		return 0;
	}
	if (!n)
		return 0;
	if ((pressed & PAD_LEFT) && mc_sel > 0)
		mc_sel--;
	if ((pressed & PAD_RIGHT) && mc_sel < n - 1)
		mc_sel++;
	if ((pressed & PAD_UP) && mc_sel >= MC_COLS)
		mc_sel -= MC_COLS;
	if ((pressed & PAD_DOWN) && mc_sel + MC_COLS < n)
		mc_sel += MC_COLS;
	else if ((pressed & PAD_DOWN) && mc_sel / MC_COLS < (n - 1) / MC_COLS)
		mc_sel = n - 1;
	if (mc_sel / MC_COLS < mc_top)
		mc_top = mc_sel / MC_COLS;
	if (mc_sel / MC_COLS >= mc_top + MC_ROWS)
		mc_top = mc_sel / MC_COLS - MC_ROWS + 1;
	if (pressed & PAD_CROSS)
	{
		mc_ntarget = 0;
		for (i = 0; i < n_cards; i++)
			if (i != mc_card && (cards[i].loaded ? cards[i].ok : 1) && cards[i].ps1 == cd->ps1)	/* 0.97 test: read at the copy */
				mc_targets[mc_ntarget++] = i;
		/* v0.67: the places it can be sent to as a file (PS2 saves only) */
		mc_ndev = 0;
		if (!cd->ps1)
		{
			sf_scan_devs();
			mc_ndev = n_sf_dev;
		}
		mc_netrow = !cd->ps1 && !strcmp(cd->saves[mc_sel].dir, NC_FOLDER);	/* 12-08 */
		mc_npick = mc_netrow + (mc_ntarget > 0) + (mc_ndev > 0) + 2;	/* 0.97 test 8: one Copy row, one Send row */
		mc_tsel = 0;
		for (i = 0; i < mc_ntarget; i++)
			if (!strcmp(cards[mc_targets[i]].name, mc_tname))
				mc_tsel = i;	/* the card chosen last time, while it is still offered */
		if (mc_dsel >= mc_ndev)
			mc_dsel = 0;
		mc_mode = MM_OPTIONS;
		mc_pick = mc_npick - 1;	/* starts on "Cancel" */
		mc_otop = opt_top(mc_pick, 0, mc_npick);	/* 0.97 test 5: Cancel in view */
	}
	return 0;
}
