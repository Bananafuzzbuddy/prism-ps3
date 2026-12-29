/* See patchpick.h. The rules are patchpick_core.c's; this file draws and asks. */
#ifdef PRISM_PATCH_APPLY
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "patchpick.h"
#include "patchpick_core.h"
#include "patchimg.h"
#include "patchui.h"
#include "filesrc.h"
#include "cht_apply.h"
#include "pnach.h"
#include "pn_fetch_core.h"
#include "gamesetio.h"
#include "cht_build.h"
#include "dirlist.h"
#include "check.h"
#include "ne_gate.h"
#include "ne_prism.h"
#include "gfx.h"
#include "pad.h"
#include "screens.h"

#ifndef PICK_USB
#define PICK_USB	"/dev_usb00"
#endif
#define TITLE	"Patches and cheats"

static pp_scan_t sc;
static cht_file cf;
static pn_info pi;
static char src[PP_SRC_MAX], conv[256 * 1024], ptxt[48 * 1024];
static cardpop_row rows[CHT_ITEMS + PN_GROUPS + 1];

static void c_list(const char *dir, void (*each)(void *, const char *, unsigned long long), void *ctx)
{
	dl_ent *e = NULL;
	int i, n = dir_list(dir, &e);

	for (i = 0; i < n; i++)
		if (!e[i].dir && e[i].name[0] != '.')
			each(ctx, e[i].name, e[i].size);
	free(e);
}

static int c_mkdir(const char *p) { return gs_console.mkdir(p); }
static int c_unlink(const char *p) { return gs_console.unlink(p); }
static int c_rename(const char *a, const char *b) { return gs_console.rename(a, b); }
static const pp_ops ops = { c_list, c_mkdir, c_unlink, c_rename };

int patches_can(const game_t *g)
{
	return ne_route(model_family(chk.model), 1, g->kind, g->where, NULL) == NE_ROUTE_NE;
}

int patches_pick_text(const game_t *g, char *out, int n)
{
	int st = pp_status(g, NULL);

	pp_status_text(st, out, n);
	return st > 0;
}

static void released(void)
{
	int w;

	for (w = 0; pad_buttons() && w < 120 && !gfx_dead; w++)
		gfx_present();
}

/* ---- the game's program: its checksum, and with elf its bytes (malloc). 0 = read ---- */
typedef struct { img_t m; unsigned long long last; } pos_t;

static int rd_pos(void *ctx, unsigned long long off, unsigned char *b, unsigned len)
{
	pos_t *p = (pos_t *)ctx;

	p->last = off;
	return img_rd(&p->m, off, b, len);
}

static int program(const game_t *g, cht_u32 *crc, unsigned char **elf, int *len)
{
	static const int sec[3] = { 2048, 2352, 2352 }, dat[3] = { 0, 24, 16 };
	static pos_t p;
	uint32_t c = 0, size = 0, k;
	int lay, r = -1;

	if (g->where == WHERE_NET || img_open(&p.m, g))
		return -10;
	for (lay = 0; lay < 3 && r == -1; lay++)
		r = pn_elf_crc(&p, rd_pos, sec[lay], dat[lay], g->id, &c, &size);
	if (!r && elf)
	{
		/* pn_elf_crc read the file front to back, a sector at a time: its last read tells where it starts */
		unsigned long long at = p.last - (unsigned long long)((size + 2047) / 2048 - 1) * (unsigned)sec[lay - 1];

		*elf = (unsigned char *)malloc((size_t)size + 2048);
		if (!*elf)
			r = -11;
		for (k = 0; !r && k < size; k += 2048)
		{

			if (img_rd(&p.m, at + (unsigned long long)(k / 2048) * (unsigned)sec[lay - 1], *elf + k, 2048))
				r = -12;

		}
		if (!r && pn_crc(0, *elf, (int)size) != c)
			r = -13;
		if (r)
		{
			free(*elf);
			*elf = NULL;
		}
		*len = (int)size;
	}
	img_close(&p.m);
	*crc = c;
	return r;
}

int patches_game_crc(const game_t *g, unsigned *crc)
{
	cht_u32 c = 0;
	int r = program(g, &c, NULL, NULL);

	*crc = (unsigned)c;
	return r;
}

int patches_file_in_use(const char *file)
{
	return pp_in_use(&ops, file);
}

/* ---- one file's entries. 1 = saved ---- */
static const char *kind(int i)
{
	int k;

	for (k = 0; k < pi.n; k++)
		if (!pi.g[k].why && !strcmp(pi.g[k].name, cf.it[i].name))
			return pi.g[k].kind == PN_WIDE ? "Widescreen" : pi.g[k].kind == PN_PROGRESSIVE ? "480p" : pi.g[k].kind == PN_FPS ? "60 FPS" : "";
	return "";
}

static int fill(void)
{
	int i, k = 0;

	memset(rows, 0, sizeof rows);
	for (i = 0; i < cf.n; i++, k++)
	{
		const cht_item *c = &cf.it[i];

		snprintf(rows[k].name, sizeof rows[k].name, "%s", c->name);
		rows[k].grey = !c->master && c->why[CA_ENGINE];
		rows[k].glow = c->on || c->master;
		if (c->master)
			snprintf(rows[k].info, sizeof rows[k].info, "Always on");
		else if (c->why[CA_ENGINE])
			snprintf(rows[k].info, sizeof rows[k].info, "Cannot run here");
		else
			snprintf(rows[k].info, sizeof rows[k].info, "%s%s%s", kind(i), kind(i)[0] ? ": " : "", c->on ? "On" : "Off");
	}
	for (i = 0; i < pi.n; i++)
		if (pi.g[i].why)
		{
			snprintf(rows[k].name, sizeof rows[k].name, "%s", pi.g[i].name);
			snprintf(rows[k].info, sizeof rows[k].info, "Cannot run here");
			rows[k++].grey = 1;
		}
	return k;
}

static const char *why_words(int why)
{
	return why == CA_TOOBIG ? "Too many code lines are on for one start. Turn some off."
		: why == CA_NOWAIT ? "Prism could not find a safe moment in this game's program to apply this file."
		: "This file cannot be used for this game.";
}

static int save(const game_t *g, const pp_offer *o, cht_u32 crc, const unsigned char *elf, int elf_len, int src_len)
{
	cardpop_row q;
	int why, len, r, i, sel = 0, stretch = 0;
	char m[200];

	len = pp_make(o, crc, &cf, elf, elf_len, src, src_len, g->id, ptxt, sizeof ptxt, &why);
	if (len < 0)
	{
		pu_message(g, TITLE, why_words(why));
		return 0;
	}
	if (len > 0)
	{
		r = pp_copy(&ops, o, src, src_len, 0);
		if (r == 1)
		{
			memset(&q, 0, sizeof q);
			snprintf(q.name, sizeof q.name, "%s", o->stored);
			if (!pu_list(&q, 1, &sel, "Replace the file on the console?", "The console has a different file with this name", "X: replace  " DOT "  Circle: back"))
				return 0;
			r = pp_copy(&ops, o, src, src_len, 1);
		}
		if (r)
		{
			pu_message(g, TITLE, "The file could not be copied to the console. Nothing was changed.");
			return 0;
		}
	}
	r = pp_commit(&ops, g, o->stored, len ? ptxt : NULL, len);
	if (r)
	{
		pu_message(g, TITLE, "Could not save. Nothing is on for this game now.");
		return 1;
	}
	if (!len)
	{
		pu_message(g, TITLE, "Everything is off for this game.");
		return 1;
	}
	for (i = 0; i < pi.n; i++)
		for (r = 0; r < cf.n; r++)
			if (cf.it[r].on && (pi.g[i].warn & PN_W_STRETCH) && !strcmp(pi.g[i].name, cf.it[r].name))
				stretch = 1;
	snprintf(m, sizeof m, "%d on. %s%s", pp_status(g, NULL), ne_prism_exact() ? "Used from the game's next start."
		 : "They need this Prism's PS2 netemu: Settings, PS2 netemu.", stretch ? " The picture must fill a 16:9 screen." : "");
	pu_message(g, TITLE, m);
	return 1;
}

static int entries(const game_t *g, const pp_offer *o)
{
	static unsigned char was[CHT_ITEMS];
	unsigned char *elf = NULL;
	char now[PP_NAME];
	cht_u32 crc = sc.crc;
	int n = pp_read(o->path, src, sizeof src), elf_len = 0, i, k, sel = 0, done = 0, changed;

	memset(&pi, 0, sizeof pi);
	if (n < 0)
	{
		pu_message(g, TITLE, "The file could not be read.");
		return 0;
	}
	if (o->pnach)
	{
		pu_wait(g, TITLE, "Reading the game...");
		if (program(g, &crc, &elf, &elf_len))
		{
			pu_message(g, TITLE, "Could not read this game's program from its image.");
			return 0;
		}
		k = pn_convert(src, n, conv, sizeof conv, &pi);
		cht_parse(&cf, conv, k > 0 ? k : 0);
	}
	else
		cht_parse(&cf, src, n);
	pp_status(g, now);
	if (!strcmp(now, o->stored))
	{
		char p[400];

		cht_picks_path(g, p, sizeof p);
		k = pp_read(p, ptxt, sizeof ptxt);
		if (k > 0)
			cht_picks_read(&cf, ptxt, k);
	}
	for (i = 0; i < cf.n; i++)
	{
		if (cf.it[i].why[CA_ENGINE])
			cf.it[i].on = 0;
		was[i] = (unsigned char)cf.it[i].on;
	}
	while (!done)
	{
		k = fill();
		if (!k)
		{
			pu_message(g, TITLE, "There is nothing in this file that Prism can read.");
			break;
		}
		if (pu_list(rows, k, &sel, o->stored, g->shown, "X: on / off  " DOT "  Circle: save and go back"))
		{
			if (sel < cf.n && !cf.it[sel].master && !cf.it[sel].why[CA_ENGINE])
				cf.it[sel].on = !cf.it[sel].on;
			continue;
		}
		if (gfx_dead)
			break;
		for (i = changed = 0; i < cf.n; i++)
			changed |= was[i] != cf.it[i].on;
		if (!changed)
			break;
		done = save(g, o, crc, elf, elf_len, n);
		if (!done)		/* why was said; Circle again leaves as it was */
			for (i = 0; i < cf.n; i++)
				cf.it[i].on = was[i];
	}
	free(elf);
	return done;
}

/* ---- the files for one game ---- */
void patches_pick(const game_t *g)
{
	static const char *const where[] = { "Beside the game", "USB drive", "On the console", "Downloaded" };
	char now[PP_NAME], m[260];
	int i, n, sel = 0, st, off, r, noread;
#ifdef PRISM_FILE_FETCH
	int ask_p, ask_c;
#endif

	if (!g->id[0])
	{
		pu_message(g, TITLE, "This game's serial is not known, so no file can be matched to it.");
		released();
		return;
	}
	for (;;)
	{
		pu_wait(g, TITLE, "Looking for files...");
		sc.serial = g->id;
		sc.game_path = g->where == 2 || (g->where >= 3 && g->where <= 10 && !g->exfat) ? g->path : NULL;
		sc.usb = PICK_USB;
		sc.has_crc = 0;
		pp_scan(&ops, &sc);
		noread = 0;
		if (sc.need_crc)
		{
			cht_u32 crc;

			pu_wait(g, TITLE, "Reading the game...");
			noread = program(g, &crc, NULL, NULL);
			if (!noread)
			{
				sc.has_crc = 1;
				sc.crc = crc;
				pp_scan(&ops, &sc);
			}
		}
		st = pp_status(g, now);
		memset(rows, 0, sizeof rows);
		n = 0;
		off = st ? n++ : -1;
		if (st)
		{
			snprintf(rows[0].name, sizeof rows[0].name, "Turn everything off");
			pp_status_text(st, rows[0].info, sizeof rows[0].info);
		}
		for (i = 0; i < sc.n; i++, n++)
		{
			int k, cur = st > 0 && !strcmp(sc.o[i].stored, now);

			for (k = i + 1; k < sc.n; k++)		/* a drive's file whose name the console has with other content: that one is on */
				cur = cur && strcmp(sc.o[k].stored, now);
			snprintf(rows[n].name, sizeof rows[n].name, "%s", sc.o[i].name);
			if (cur)
				snprintf(rows[n].info, sizeof rows[n].info, "%s: %d on", where[sc.o[i].src], st);
			else
				snprintf(rows[n].info, sizeof rows[n].info, "%s", where[sc.o[i].src]);
			rows[n].glow = cur;
		}
#ifdef PRISM_FILE_FETCH
		/* 0.99 test 9: the player's own addresses (filesrc.h). A row only when its address is set; a patch file only for a game whose
		 * program can be read. The fetch switches nothing on: the file then stands in this list */
		ask_p = g->where != WHERE_NET && files_can_search(FS_PATCH) ? n : -1;
		if (ask_p >= 0)
		{
			snprintf(rows[n].name, sizeof rows[n].name, files_has(g, FS_PATCH) ? "Fetch the patch file again" : "Search for a patch file");
			snprintf(rows[n++].info, sizeof rows[0].info, "Your address");
		}
		ask_c = files_can_search(FS_CHEAT) ? n : -1;
		if (ask_c >= 0)
		{
			snprintf(rows[n].name, sizeof rows[n].name, files_has(g, FS_CHEAT) ? "Fetch the cheat file again" : "Search for a cheat file");
			snprintf(rows[n++].info, sizeof rows[0].info, "Your address");
		}
#endif
		if (!n)
		{
			if (g->where == WHERE_NET && sc.need_crc)
				snprintf(m, sizeof m, "A .pnach file cannot be checked against a game on a server. A .cht file can be used.");
			else if (noread)
				snprintf(m, sizeof m, "Could not read this game's program, so its .pnach files cannot be checked.");
			else if (sc.other)
				snprintf(m, sizeof m, "The patch file%s here %s for another version of this game. This one is %08X.", sc.other == 1 ? "" : "s", sc.other == 1 ? "is" : "are", sc.crc);
			else
				snprintf(m, sizeof m, "No file for %s. On a USB drive: .pnach files in the folder PRISM_PATCHES, .cht files in PRISM_CHEATS.", g->id);
			pu_message(g, TITLE, m);
			break;
		}
		if (sel >= n)
			sel = n - 1;
		if (!pu_list(rows, n, &sel, TITLE, g->shown, "X: choose  " DOT "  Circle: back"))
			break;
		if (sel == off)
		{
			r = pp_commit(&ops, g, NULL, NULL, 0);
			pu_message(g, TITLE, r ? "Could not remove the setting." : "Everything is off for this game.");
			continue;
		}
		if (sel - (off >= 0) < sc.n)
			entries(g, &sc.o[sel - (off >= 0)]);
#ifdef PRISM_FILE_FETCH
		else if (sel == ask_p || sel == ask_c)
			files_search(g, sel == ask_p ? FS_PATCH : FS_CHEAT);
#endif
		if (gfx_dead)
			break;
	}
	released();
}

/* ---- the games ---- */
void patches_browse(void)
{
	static cardpop_row lst[MAX_GAMES];
	static short at[MAX_GAMES];
	const game_t *g;
	int i, n = 0, sel = 0;

	memset(lst, 0, sizeof lst);
	for (i = 0; i < n_games[P_PS2] && i < MAX_GAMES; i++)
	{
		g = &games[P_PS2][i];
		if (!patches_can(g))
			continue;
		snprintf(lst[n].name, sizeof lst[n].name, "%s", g->shown);
		lst[n].glow = patches_pick_text(g, lst[n].info, sizeof lst[n].info);
		at[n++] = (short)i;
	}
	if (!n)
		ui_say("No PS2 games on the hard disk, a USB drive or a server.");
	while (n && !gfx_dead && pu_list(lst, n, &sel, TITLE, "Choose a game", "X: choose  " DOT "  Circle: back"))
	{
		g = &games[P_PS2][at[sel]];
		patches_pick(g);
		lst[sel].glow = patches_pick_text(g, lst[sel].info, sizeof lst[sel].info);
	}
	released();
}
#endif
