/* SPDX-License-Identifier: GPL-3.0-or-later */
/* PCSX2 patch files for Prism: see pnach.h. */
#include <stdio.h>
#include <string.h>
#include "pnach.h"

#define RAM_END 0x2000000u
#define FILL_MAX 0x4000u		/* ne_cheat.h NE_CHEAT_FILL: words one fill may write; a copy: 4 bytes for each */

enum { T_BYTE, T_SHORT, T_WORD, T_DOUBLE, T_EXT, T_BESHORT, T_BEWORD, T_BEDOUBLE, T_BYTES };

typedef struct { int place, type, line; cht_u32 a, b, hi; const char *hex; int nhex; } pline;
typedef struct { cht_u32 a, b; } pair;

static pline L[PN_LINES];	/* one group's lines */
static pair O[CHT_PAIRS];	/* its codes */
static int nl, no, nonce;	/* nonce: how many of the codes, from the front, run once */

static int sp(int c)
{
	return c == ' ' || c == '\t' || c == '\r' || c == '\v' || c == '\f';
}

static int hexd(int c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* a whole field of hex digits, at most 16 / max */
static int num(const char *s, const char *e, int max, cht_u32 *lo, cht_u32 *hi)
{
	*lo = *hi = 0;
	while (e - s > 1 && *s == '0')
		s++;
	if (s == e || e - s > max)
		return 0;
	for (; s < e; s++)
	{
		if (hexd((unsigned char)*s) < 0)
			return 0;
		*hi = *hi << 4 | *lo >> 28;
		*lo = *lo << 4 | (cht_u32)hexd((unsigned char)*s);
	}
	return 1;
}

static int is(const char *s, const char *e, const char *w)
{
	return (int)(e - s) == (int)strlen(w) && !memcmp(s, w, (size_t)(e - s));
}

static void fault(pn_group *g, int why, int line)
{
	g->why |= why;
	if (!g->line)
		g->line = line;
}

/* ------------------------------------------------------------------ one patch= line */

static int read_patch(pline *p, const char *s, const char *e)
{
	static const char *const types[] = { "byte", "short", "word", "double", "extended", "beshort", "beword", "bedouble", "bytes" };
	const char *f[5], *fe[5], *q;
	cht_u32 x;
	int n, i;

	for (n = 0;; s = q + 1)
	{
		for (q = s; q < e && *q != ','; q++)
			;
		if (n == 5)
			return -1;
		for (f[n] = s; f[n] < q && sp((unsigned char)*f[n]); f[n]++)
			;
		for (fe[n] = q; fe[n] > f[n] && sp((unsigned char)fe[n][-1]); fe[n]--)
			;
		n++;
		if (q == e)
			break;
	}
	if (n != 5 || fe[0] - f[0] != 1 || *f[0] < '0' || *f[0] > '3' || !num(f[2], fe[2], 8, &p->a, &x))
		return -1;
	p->place = *f[0] - '0';
	for (i = 0; i < 9 && !is(f[3], fe[3], types[i]); i++)
		;
	p->type = i;
	p->hex = f[4];
	p->nhex = (int)(fe[4] - f[4]);
	if (i == T_BYTES)
	{
		for (i = 0; i < p->nhex && hexd((unsigned char)f[4][i]) >= 0; i++)
			;
		if (!i || i != p->nhex || i & 1)
			return -1;
	}
	else if (i == 9 || !num(f[4], fe[4], 16, &p->b, &p->hi))
		return -1;
	return is(f[1], fe[1], "EE") ? 1 : is(f[1], fe[1], "IOP") ? 0 : -1;
}

/* ------------------------------------------------------------------ one group -> codes */

/* a block is what must stay together: a test and the lines it covers, a two-line code. base: where the outermost open one starts in
 * O[]. Plain writes always happen in PCSX2 and are not counted by a test, so one that falls inside a block goes in front of it. */
typedef struct { pn_group *g; int base, open, line; } work;

static int insert(work *w, int at, cht_u32 a, cht_u32 b)
{
	int i;

	if (no == CHT_PAIRS)
	{
		fault(w->g, PN_R_FULL, w->line);
		return 0;
	}
	for (i = no++; i > at; i--)
		O[i] = O[i - 1];
	O[at].a = a;
	O[at].b = b;
	return 1;
}

static int near4(cht_u32 a, cht_u32 b)
{
	return (a & ~3u) == (b & ~3u);
}

/* may a write of the word holding `at` move in front of O[base..]? */
static int may_move(int base, cht_u32 at)
{
	int i;

	for (i = base; i < no; i++)
	{
		const cht_u32 t = O[i].a >> 28;

		if (!O[i].a)
			continue;
		if ((t > 2 && t != 0xD) || near4(O[i].a & (RAM_END - 1), at))
			return 0;
	}
	return 1;
}

/* a write that always happens: 1, 2 or 4 bytes at any address */
static void write_at(work *w, cht_u32 at, cht_u32 v, int width)
{
	int i, pos = w->open ? w->base : no;

	if (at >= RAM_END || at + (cht_u32)width > RAM_END || (!at && width == 1))
	{
		fault(w->g, PN_R_ADDR, w->line);
		return;
	}
	if (at & (cht_u32)(width - 1))
	{
		for (i = 0; i < width; i++)
			write_at(w, at + (cht_u32)i, v >> 8 * i & 0xFF, 1);
		return;
	}
	if (w->open && !may_move(w->base, at))
	{
		fault(w->g, PN_R_ORDER, w->line);
		return;
	}
	if (insert(w, pos, (width == 1 ? 0 : width == 2 ? 0x10000000u : 0x20000000u) | at, width == 4 ? v : v & (width == 2 ? 0xFFFF : 0xFF)))
		w->base += pos < no - 1 || w->open;
}

static cht_u32 swap4(cht_u32 v)
{
	return v << 24 | (v & 0xFF00) << 8 | (v >> 8 & 0xFF00) | v >> 24;
}

static void plain(work *w, const pline *p)
{
	cht_u32 at = p->a, r = at >> 29;
	int i;

	/* the other views of the same RAM: 2xxxxxxx and 3xxxxxxx uncached, 8xxxxxxx and Axxxxxxx the kernel's */
	if (r == 1)
		at &= 0x0FFFFFFF;
	else if (r == 4 || r == 5)
		at &= 0x1FFFFFFF;
	switch (p->type)
	{
	case T_BYTE:
		write_at(w, at, p->b, 1);
		break;
	case T_SHORT:
		write_at(w, at, p->b, 2);
		break;
	case T_BESHORT:
		write_at(w, at, swap4(p->b) >> 16, 2);
		break;
	case T_WORD:
		write_at(w, at, p->b, 4);
		break;
	case T_BEWORD:
		write_at(w, at, swap4(p->b), 4);
		break;
	case T_DOUBLE:
		write_at(w, at, p->b, 4);
		write_at(w, at + 4, p->hi, 4);
		break;
	case T_BEDOUBLE:
		write_at(w, at, swap4(p->hi), 4);
		write_at(w, at + 4, swap4(p->b), 4);
		break;
	default:				/* bytes: whole words where they are aligned */
		for (i = 0; i < p->nhex / 2 && !w->g->why;)
		{
			cht_u32 v = 0;
			int k, n = !((at + (cht_u32)i) & 3) && p->nhex / 2 - i >= 4 ? 4 : 1;

			for (k = n - 1; k >= 0; k--)
				v = v << 8 | (cht_u32)(hexd((unsigned char)p->hex[2 * (i + k)]) << 4 | hexd((unsigned char)p->hex[2 * (i + k) + 1]));
			write_at(w, at + (cht_u32)i, v, n);
			i += n;
		}
		break;
	}
}

/* PCSX2 runs the lines of places 0 and 3 once when the game starts (pass 0), those of 1 at every vsync (pass 1), 2 in both */
static int in_pass(int place, int pass)
{
	return pass ? place == 1 || place == 2 : place != 1;
}

/* extended lines after i that the same pass runs */
static int ext_left(int i, int pass)
{
	int n = 0;

	for (i++; i < nl; i++)
		n += L[i].type == T_EXT && in_pass(L[i].place, pass);
	return n;
}

static void group(pn_group *g, int pass)
{
	work w = { g, 0, 0, 0 };
	int i, second = 0, cover = 0, inner[PN_LINES > 256 ? 256 : PN_LINES], ninner = 0, k;
	cht_u32 first = 0;

	/* inner[]: where each open test ends, counted in extended lines still to come */
	for (i = 0; i < nl && !g->why; i++)
	{
		const pline *p = &L[i];
		cht_u32 a = p->a, b = p->b, t = a >> 28, at, n;
		int ends = 0;

		if (!in_pass(p->place, pass))
			continue;
		w.line = p->line;
		if (!pass)
			g->warn |= PN_W_ONCE;
		if (p->type != T_EXT)
		{
			plain(&w, p);
			continue;
		}
		for (k = 0; k < ninner;)
			if (!--inner[k])
			{
				ends = 1;
				inner[k] = inner[--ninner];
			}
			else
				k++;
		if (cover)
			cover--;
		if (second)			/* the second line of a two-line code, checked against its first */
		{
			second = 0;
			if (first >> 28 == 5 && (a >= RAM_END || O[no - 1].b > RAM_END - a))
				fault(g, PN_R_ADDR, p->line);
			if (first >> 28 == 6 && (a & 0xFFFF) > 1)
				fault(g, PN_R_CHAIN, p->line);
			if (first >> 28 == 6 && a >> 16 > 2)
				fault(g, PN_R_TYPE, p->line);
			insert(&w, no, a, b);
			w.open = cover > 0;
			continue;
		}
		at = t == 3 ? b : t == 0xE ? b & 0x0FFFFFFF : a & 0x0FFFFFFF;
		if (t < 3 && !w.open)
		{
			write_at(&w, at, b, 1 << t);
			continue;
		}
		if (t == 9)			/* a cheat device's master code: PCSX2 passes over it, but a test counts it */
		{
			if (w.open)
				insert(&w, no, 0, 0);
			w.open = cover > 0;
			continue;
		}
		if (t == 8 || (t > 9 && t < 0xD) || t == 0xF)
		{
			fault(g, PN_R_TYPE, p->line);
			break;
		}
		if (at >= RAM_END || !a)
		{
			fault(g, PN_R_ADDR, p->line);
			break;
		}
		if (!w.open)
			w.base = no;
		switch (t)
		{
		case 0:
			break;
		case 1:
		case 2:
			if (at & (t == 1 ? 1u : 3u))
				fault(g, PN_R_ORDER, p->line);	/* as bytes it would be more lines than the test covers */
			break;
		case 3:
			if (a & 0x0F0F0000 || (a >> 20 & 0xF) > 5)
				fault(g, PN_R_TYPE, p->line);
			if (at & (0x3310u >> 4 * (3 - (a >> 21 & 3)) & 3))
				fault(g, PN_R_ADDR, p->line);
			second = (a >> 20 & 0xF) > 3;
			break;
		case 4:
			n = b >> 16;
			if (!n || at & 3 || (b & 0xFFFF && n - 1 > (RAM_END - 4 - at) / ((b & 0xFFFF) * 4)))
				fault(g, n ? PN_R_ADDR : PN_R_TYPE, p->line);
			if (n > FILL_MAX)
				fault(g, PN_R_FULL, p->line);
			second = 1;
			break;
		case 5:
			if (!b || b > RAM_END - at)
				fault(g, b ? PN_R_ADDR : PN_R_TYPE, p->line);
			if (b > FILL_MAX * 4)
				fault(g, PN_R_FULL, p->line);
			second = 1;
			break;
		case 6:
			if (at & 3)
				fault(g, PN_R_ADDR, p->line);
			second = 1;
			break;
		case 7:
			b &= 0x00FFFFFF;
			if (b >> 20 > 5)
				fault(g, PN_R_TYPE, p->line);
			if (b >> 20 & 1 && at & 1)
				fault(g, PN_R_ADDR, p->line);
			break;
		default:			/* D, and E made a D; the count must not reach into the next patch */
			if (t == 0xE)
				b = (a >> 16 & 0xFF) << 24 | (b >> 28) << 20 | (a >> 24 & 0xF) << 16 | (a & 0xFFFF);
			if ((b >> 20 & 0xF) > 7 || (b >> 16 & 0xF) > 1)
				fault(g, PN_R_TYPE, p->line);
			if (!(b >> 16 & 1) && at & 1)
				fault(g, PN_R_ADDR, p->line);
			n = b >> 24 ? b >> 24 : 1;
			k = ext_left(i, pass);
			if ((int)n > k)
				n = (cht_u32)k;
			if (!n)
			{
				if (w.open)
					insert(&w, no, 0, 0);
				w.open = cover > 0;
				continue;
			}
			a = 0xD0000000u | at;
			b = n << 24 | (b & 0x00FFFFFF);
			if (ninner < 256)
				inner[ninner++] = (int)n;
			else
				fault(g, PN_R_FULL, p->line);
			if ((int)n > cover)
				cover = (int)n;
			break;
		}
		if (second && ends)		/* a test that ends between the two lines: PCSX2 then runs the second one by itself */
			fault(g, PN_R_ORDER, p->line);
		if (second && !ext_left(i, pass))
			fault(g, PN_R_SYNTAX, p->line);
		first = p->a;
		insert(&w, no, a, b);
		w.open = second || cover > 0;
	}
}

/* ------------------------------------------------------------------ the file */

static int has(const char *s, const char *w)		/* w in lower case */
{
	int i;

	for (; *s; s++)
	{
		for (i = 0; w[i] && (s[i] >= 'A' && s[i] <= 'Z' ? s[i] + 32 : s[i]) == w[i]; i++)
			;
		if (!w[i])
			return 1;
	}
	return 0;
}

static int kind(const char *s)
{
	if (has(s, "widescreen") || has(s, "16:9") || has(s, "16:10") || has(s, "21:9"))
		return PN_WIDE;
	if (has(s, "480p") || has(s, "progressive"))
		return PN_PROGRESSIVE;
	if (has(s, "interlac"))
		return PN_NOINTERLACE;
	if (has(s, "fps"))
		return PN_FPS;
	return PN_OTHER;
}

/* a name cht_parse will give back as it is, and that never counts as a master code */
static void set_name(pn_group *g, const char *s, const char *e)
{
	char t[CHT_NAME + 1];
	int n = 0, code, i;

	while (s < e && sp((unsigned char)*s))
		s++;
	while (e > s && sp((unsigned char)e[-1]))
		e--;
	for (; s < e && n < CHT_NAME - 8; s++)
	{
		if (*s == '/' && n && t[n - 1] == '/')
			continue;
		t[n++] = (unsigned char)*s < 32 ? ' ' : *s;
	}
	while (n && t[n - 1] == ' ')
		n--;
	t[n] = 0;
	for (i = 0; i < n && (hexd((unsigned char)t[i]) >= 0 || t[i] == ' '); i++)
		;
	code = i == n || t[0] == '#' || t[0] == '@' || t[0] == '"' || has(t, "mastercode") || has(t, "master code") || has(t, "must be on");
	strcpy(g->name, !n ? "Unnamed patches" : code ? "Patch: " : "");
	strcat(g->name, t);
	g->kind = kind(g->name);
}

typedef struct { char *out; int size, k; pn_info *f; pn_group *g; int seen; } dest;

/* the group just read is complete */
static int finish(dest *d)
{
	pn_group *g = d->g;
	int i, r;

	if (!g || (!nl && !g->why))
		return 1;
	for (i = 0; i < d->f->n; i++)
		if (!strcmp(d->f->g[i].name, g->name))
			return 1;			/* PCSX2 keeps the first of a name */
	no = 0;
	if (!g->why)
		group(g, 0);
	nonce = no;
	if (!g->why)
		group(g, 1);
	d->f->n++;
	if (g->kind == PN_WIDE)
		g->warn |= PN_W_STRETCH;
	if (g->why || !no)
		return 1;
	r = snprintf(d->out + d->k, (size_t)(d->size - d->k), "%s\n", g->name);
	if (r < 0 || r >= d->size - d->k)
		return 0;
	d->k += r;
	for (i = 0; i < no; i++)
	{
		r = snprintf(d->out + d->k, (size_t)(d->size - d->k), "%s%08X %08X\n", !i && nonce ? "@once\n" : i && i == nonce ? "@hold\n" : "", O[i].a, O[i].b);
		if (r < 0 || r >= d->size - d->k)
			return 0;
		d->k += r;
	}
	g->codes = no;
	d->f->converted++;
	return 1;
}

static int start(dest *d, const char *s, const char *e)
{
	nl = 0;
	d->g = 0;
	if (d->f->n == PN_GROUPS)
	{
		d->f->full = 1;
		return 0;
	}
	d->g = &d->f->g[d->f->n];
	memset(d->g, 0, sizeof *d->g);
	set_name(d->g, s, e);
	return 1;
}

int pn_convert(const char *text, int len, char *out, int size, pn_info *f)
{
	const char *p = text, *end = text + len, *e, *s, *q, *v;
	dest d = { out, size, 0, f, 0, 0 };
	int line = 0, r;

	memset(f, 0, sizeof *f);
	if (size > 0)
		out[0] = 0;
	if (len >= 3 && !memcmp(p, "\xEF\xBB\xBF", 3))
		p += 3;
	start(&d, p, p);
	for (; p < end && *p; p = e < end ? e + 1 : e)
	{
		for (e = p; e < end && *e && *e != '\n'; e++)
			;
		line++;
		for (q = p; q < e && !(q + 1 < e && q[0] == '/' && q[1] == '/'); q++)
			;
		for (s = p; s < q && sp((unsigned char)*s); s++)
			;
		while (q > s && sp((unsigned char)q[-1]))
			q--;
		if (s == q)
			continue;
		if (*s == '[')
		{
			if (q[-1] != ']' || q - s < 2)
				continue;
			if (!finish(&d))
				return -1;
			if (!start(&d, s + 1, q - 1))
				break;
			continue;
		}
		for (v = s; v < q && *v != '='; v++)
			;
		if (v == q)
			continue;
		for (r = (int)(v - s); r && sp((unsigned char)s[r - 1]); r--)
			;
		if (is(s, s + r, "dpatch"))
			fault(d.g, PN_R_SEARCH, line);
		if (!is(s, s + r, "patch"))
			continue;
		if (nl == PN_LINES)
		{
			fault(d.g, PN_R_FULL, line);
			continue;
		}
		r = read_patch(&L[nl], v + 1, q);
		if (r < 1)
			fault(d.g, r ? PN_R_SYNTAX : PN_R_IOP, line);
		else
			L[nl++].line = line;
	}
	if (!finish(&d))
		return -1;
	return d.k;
}

/* ------------------------------------------------------------------ which file */

static int hex8(const char *s, cht_u32 *v)
{
	int i;

	for (*v = 0, i = 0; i < 8; i++)
	{
		if (hexd((unsigned char)s[i]) < 0)
			return 0;
		*v = *v << 4 | (cht_u32)hexd((unsigned char)s[i]);
	}
	return 1;
}

/* letters and digits only, so SLUS-20946, SLUS_209.46 and slus20946 are one; returns where s stopped */
static const char *same_serial(const char *s, const char *serial)
{
	for (;;)
	{
		while (*serial && strchr("-_.", *serial))
			serial++;
		if (!*serial)
			return s;
		while (*s && strchr("-_.", *s))
			s++;
		if (!*s || (*s | 32) != (*serial | 32))
			return 0;
		s++, serial++;
	}
}

int pn_file_matches(const char *file, const char *serial, cht_u32 crc)
{
	const char *e = strrchr(file, '.'), *s;
	cht_u32 v;

	if (!e || strlen(e) != 6 || !has(e, ".pnach"))
		return 0;
	if (hex8(file, &v) && v == crc)
		return 1;
	s = *serial ? same_serial(file, serial) : 0;
	return s && *s == '_' && hex8(s + 1, &v) && v == crc;
}

cht_u32 pn_crc(cht_u32 crc, const unsigned char *p, int len)
{
	int i;

	for (i = 0; i + 4 <= len; i += 4)
		crc ^= p[i] | (cht_u32)p[i + 1] << 8 | (cht_u32)p[i + 2] << 16 | (cht_u32)p[i + 3] << 24;
	return crc;
}
