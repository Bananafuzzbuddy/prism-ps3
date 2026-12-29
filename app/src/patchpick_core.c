/* See patchpick_core.h. */
#ifdef PRISM_PATCH_APPLY
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "patchpick_core.h"
#include "cht_apply.h"
#include "cht_build.h"
#include "cht_launch.h"
#include "gamesetio.h"
#include "pnach.h"

static char buf_a[PP_SRC_MAX], buf_b[PP_SRC_MAX];	/* two files at a time, for one press */

int pp_read(const char *path, char *buf, int cap)
{
	FILE *f = fopen(path, "rb");
	int n;

	if (!f)
		return -1;
	n = (int)fread(buf, 1, (size_t)cap, f);
	if (n == cap || ferror(f))
		n = -2;
	fclose(f);
	return n;
}

static int there(const char *path)
{
	FILE *f = fopen(path, "rb");

	if (f)
		fclose(f);
	return f != NULL;
}

/* ---- which files ---- */
typedef struct { pp_scan_t *s; const char *dir; int src, pnach, cht, reads; char base[256]; } walk_t;

static int bare_crc(const char *name)
{
	return strspn(name, "0123456789abcdefABCDEF") == 8 && name[8] == '.';
}

static int same_file(const char *a, const char *b)
{
	int n = pp_read(a, buf_a, sizeof buf_a), m = pp_read(b, buf_b, sizeof buf_b);

	return n >= 0 && n == m && !memcmp(buf_a, buf_b, (size_t)n);
}

static void each(void *ctx, const char *name, unsigned long long size)
{
	walk_t *w = (walk_t *)ctx;
	pp_scan_t *s = w->s;
	const char *ext = strrchr(name, '.');
	pp_offer o;
	int i, n, pnach;

	if (!ext || ext == name || name[0] == '.' || size >= PP_SRC_MAX)
		return;
	pnach = !strcasecmp(ext, ".pnach");
	if (pnach ? !w->pnach : strcasecmp(ext, ".cht") || !w->cht)
		return;
	memset(&o, 0, sizeof o);
	n = snprintf(o.path, sizeof o.path, "%s/%s", w->dir, name);
	if (n >= (int)sizeof o.path || strlen(name) >= sizeof o.name)
		return;
	strcpy(o.name, name);
	o.src = w->src;
	o.pnach = pnach;
	if (pnach)
	{
		if (!s->has_crc)
		{
			s->need_crc += cht_name_serial(name, s->serial) || bare_crc(name);
			return;
		}
		if (!pn_file_matches(name, s->serial, s->crc))
		{
			s->other += cht_name_serial(name, s->serial);
			return;
		}
	}
	else if (!cht_name_serial(name, s->serial)
		 && !(w->base[0] && (int)strlen(w->base) == (int)(ext - name) && !strncasecmp(name, w->base, (size_t)(ext - name))))
	{
		if (w->reads >= PP_READS)
		{
			s->more = 1;
			return;
		}
		w->reads++;
		n = pp_read(o.path, buf_a, sizeof buf_a);
		if (n < 0 || !cht_is_for(name, buf_a, n, s->serial))
			return;
	}
	/* its name on the console: the ending in small letters, and a .cht always says whose it is */
	n = snprintf(o.stored, sizeof o.stored, "%s%s%.*s%s", pnach || cht_name_serial(name, s->serial) ? "" : s->serial,
		     pnach || cht_name_serial(name, s->serial) ? "" : " ", (int)(ext - name), name, pnach ? ".pnach" : ".cht");
	if (n >= (int)sizeof o.stored)
		return;
	if (w->src == PP_DOWN)
	{
		char p[480];

		snprintf(p, sizeof p, CB_USR "/%s/%s", pnach ? "my_patches" : "cheats", o.stored);	/* the player's own of that name is the one offered */
		if (there(p))
			return;
	}
	for (i = 0; i < s->n; i++)
		if (!strcmp(s->o[i].stored, o.stored) && same_file(s->o[i].path, o.path))
			return;
	if (s->n == PP_OFFERS)
	{
		s->more = 1;
		return;
	}
	s->o[s->n++] = o;
}

int pp_scan(const pp_ops *ops, pp_scan_t *s)
{
	static walk_t w;
	char dir[256];
	const char *sl;
	int i;

	s->n = s->need_crc = s->other = s->more = 0;
	memset(&w, 0, sizeof w);
	w.s = s;
	w.dir = dir;
	w.pnach = w.cht = 1;
	sl = s->game_path ? strrchr(s->game_path, '/') : NULL;
	if (sl && sl - s->game_path < (int)sizeof dir && strlen(sl + 1) < sizeof w.base)
	{
		char *e;

		snprintf(dir, sizeof dir, "%.*s", (int)(sl - s->game_path), s->game_path);
		strcpy(w.base, sl + 1);
		e = strrchr(w.base, '.');
		if (e)
			*e = 0;
		w.src = PP_ISO;
		ops->list(dir, each, &w);
		w.base[0] = 0;
	}
	w.src = PP_STICK;
	for (i = 0; i < 16; i++)
	{
		w.cht = i & 1;
		w.pnach = !w.cht;
		snprintf(dir, sizeof dir, "%s%d/%s", s->usb, i / 2, w.cht ? "PRISM_CHEATS" : "PRISM_PATCHES");
		ops->list(dir, each, &w);
	}
	for (i = 0; i < 4; i++)
	{
		w.src = i < 2 ? PP_CONSOLE : PP_DOWN;
		w.cht = i & 1;
		w.pnach = !w.cht;
		snprintf(dir, sizeof dir, CB_USR "/%s", i == 0 ? "my_patches" : i == 1 ? "cheats" : i == 2 ? "patches" : PP_GOT_CHEATS);
		ops->list(dir, each, &w);
	}
	return s->n;
}

/* ---- the picks ---- */
int pp_make(const pp_offer *o, cht_u32 crc, const cht_file *f, const unsigned char *elf, int elf_len, const char *src, int src_len,
	    const char *serial, char *out, int size, int *why)
{
	static cht_file c;
	static char body[CA_BODY];
	char wait[256], *w = wait;
	const cht_file *pf = &c;
	int i, k, r, skipped, any = 0;

	*why = CA_OK;
	c = *f;
	for (i = 0; i < c.n; i++)
	{
		if (c.it[i].why[CA_ENGINE])
			c.it[i].on = 0;
		any |= c.it[i].on && !c.it[i].master;
	}
	if (!any)
		return 0;
	k = snprintf(out, (size_t)size, "%s\n", o->stored);
	if (o->pnach)
	{
		r = elf ? cht_emit_wait(&pf, 1, elf, elf_len, serial, wait, sizeof wait) : 0;
		if (r <= 0 || !(w = strchr(wait, '\n')))
			return *why = CA_NOWAIT, -1;
		k += snprintf(out + k, k < size ? (size_t)(size - k) : 0, "@crc %08X\n%s", crc, w + 1);
	}
	r = k < size ? cht_picks_write(&c, out + k, size - k) : -1;
	if (r <= 0)
		return *why = CA_TOOBIG, -1;
	k += r;
	return cht_apply_build(o->stored, out, k, src, src_len, serial, body, sizeof body, &skipped, why) > 0 ? k : -1;
}

int pp_copy(const pp_ops *ops, const pp_offer *o, const char *src, int src_len, int replace)
{
	const cl_ops cl = { ops->unlink, ops->rename, NULL };
	const char *dir = o->pnach ? CB_USR "/my_patches" : CB_USR "/cheats";
	char to[480], in[488];
	int n;

	if (o->src == PP_DOWN)
		return 0;		/* a start reads it where it is */
	snprintf(to, sizeof to, "%s/%s", dir, o->stored);
	snprintf(in, sizeof in, "%s.in", to);
	n = pp_read(to, buf_b, sizeof buf_b);
	if (n >= 0 && n == src_len && !memcmp(buf_b, src, (size_t)n))
		return 0;
	if (n != -1 && !replace)
		return 1;
	if (ops->mkdir(dir))
		return -1;
	if (cht_launch_place(&cl, in, src, src_len, NULL) != 1)	/* whole and read back before the old one goes */
		return -2;
	if (n != -1)
	{
		/* the old one is moved aside, so it can come back */
		char old[488];

		snprintf(old, sizeof old, "%s.old", to);
		if (ops->unlink(old) || ops->rename(to, old))
		{
			ops->unlink(in);
			return -3;
		}
		if (ops->rename(in, to))
		{
			ops->rename(old, to);
			ops->unlink(in);
			return -4;
		}
		ops->unlink(old);
		return 0;
	}
	if (ops->rename(in, to))
	{
		ops->unlink(in);
		return -4;
	}
	return 0;
}

int pp_commit(const pp_ops *ops, const game_t *g, const char *stored, const char *text, int len)
{
	const cl_ops cl = { ops->unlink, ops->rename, NULL };
	char p[400];

	cht_picks_path(g, p, sizeof p);
	if (!text || len <= 0)
	{
		int r = gs_game_set(g, "cheat", NULL);

		return ops->unlink(p) || r ? -1 : 0;	/* either one gone is enough for a start to apply nothing */
	}
	if (ops->mkdir(CB_PICKS))
		return -2;
	if (cht_launch_place(&cl, p, text, len, NULL) != 1)
		return -3;
	if (gs_game_set(g, "cheat", stored))
	{
		ops->unlink(p);
		return -4;
	}
	return 0;
}

int pp_status(const game_t *g, char *name)
{
	static char t[48 * 1024];
	static const char *const dirs[4] = { "my_patches", "patches", "cheats", PP_GOT_CHEATS };
	char v[GS_VMAX], p[480], *l, *e;
	int i, n, on = 0;

	if (name)
		name[0] = 0;
	if (!gs_game_get(g, "cheat", v, sizeof v))
		return 0;
	cht_picks_path(g, p, sizeof p);
	n = pp_read(p, t, sizeof t);
	if (n <= 0)
		return 0;
	t[n] = 0;
	e = strchr(t, '\n');
	if (!e || (size_t)(e - t) != strlen(v) || memcmp(t, v, strlen(v)))
		return 0;
	for (l = e + 1; *l; l = e + 1)
	{
		e = strchr(l, '\n');
		if (*l >= '0' && *l <= '9')
			on++;
		if (!e)
			break;
	}
	if (!on)
		return 0;
	if (name)
		snprintf(name, PP_NAME, "%s", v);
	e = strrchr(v, '.');
	for (i = e && !strcmp(e, ".cht") ? 2 : 0; i < 4; i++)
	{
		snprintf(p, sizeof p, CB_USR "/%s/%s", dirs[i], v);
		if (there(p))
			return on;
	}
	return -1;
}

/* ---- is a file's name one that picks are on for? ---- */
typedef struct { const char *file; int hit; } used_t;

static void used_each(void *ctx, const char *name, unsigned long long size)
{
	used_t *u = (used_t *)ctx;
	char p[480], *e, *l;
	size_t k = strlen(u->file);
	int n;

	if (u->hit || size >= sizeof buf_a || snprintf(p, sizeof p, CB_PICKS "/%s", name) >= (int)sizeof p)
		return;
	n = pp_read(p, buf_a, sizeof buf_a - 1);
	if (n <= 0)
		return;
	buf_a[n] = 0;
	e = strchr(buf_a, '\n');
	if (!e || (size_t)(e - buf_a) != k || memcmp(buf_a, u->file, k))
		return;
	for (l = e + 1; *l && !u->hit; l = e + 1)	/* pp_status's rule: a pick is a line that starts with its number */
	{
		e = strchr(l, '\n');
		u->hit = *l >= '0' && *l <= '9';
		if (!e)
			break;
	}
}

int pp_in_use(const pp_ops *ops, const char *file)
{
	used_t u = { file, 0 };

	ops->list(CB_PICKS, used_each, &u);
	return u.hit;
}

void pp_status_text(int st, char *out, int n)
{
	if (st > 0)
		snprintf(out, (size_t)n, "%d on", st);
	else
		snprintf(out, (size_t)n, "%s", st ? "File is gone" : "Off");
}
#endif
