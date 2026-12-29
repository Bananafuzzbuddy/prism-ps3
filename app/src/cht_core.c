/* PS2 cheat files for Prism: see cht_core.h. */
#include <stdio.h>
#include <string.h>
#include "cht_core.h"

#define RAM_END		0x2000000u
#define ADDR(w)		((w) & 0x1FFFFFFu)
#define NE1_FILL_MAX	4096u		/* ne_cht.c SER_MAX */
#define NE2_FILL_MAX	0x4000u		/* ne_cheat.c NE_CHEAT_FILL, words; a copy: 4 bytes for each */

static int sp(int c)
{
	return c == ' ' || (c >= 9 && c <= 13);
}

static int hex(int c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

static int low(int c)
{
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

/* 16 hex digits, white space anywhere, nothing else (OPL is_cheat_code + make_code) */
static int code_line(const char *s, const char *e, cht_u32 w[2])
{
	int k = 0, h;

	w[0] = w[1] = 0;
	for (; s < e; s++)
	{
		if (sp((unsigned char)*s))
			continue;
		if ((h = hex((unsigned char)*s)) < 0 || k == 16)
			return 0;
		w[k >> 3] = (w[k >> 3] << 4) | (cht_u32)h;
		k++;
	}
	return k == 16;
}

/* OPL's name compare: case and runs of white space do not count */
static int same_name(const char *a, const char *b)
{
	for (;;)
	{
		int sa = 0, sb = 0;

		while (sp((unsigned char)*a))
			a++, sa = 1;
		while (sp((unsigned char)*b))
			b++, sb = 1;
		if (!*a || !*b)
			return !*a && !*b;
		if (sa != sb || low((unsigned char)*a) != low((unsigned char)*b))
			return 0;
		a++, b++;
	}
}

/* lines a code takes: 2 for types 4 5 6 and the 32-bit forms of 3 */
static int code_len(cht_u32 a)
{
	cht_u32 t = a >> 28;

	if (t == 3)
		return ((a >> 20) & 6) >= 4 ? 2 : 1;
	return t >= 4 && t <= 6 ? 2 : 1;
}

static void fault(cht_item *it, int e, int why, int line)
{
	it->why[e] |= why;
	if (!it->line)
		it->line = line;
}

static void fault_all(cht_item *it, int why, int line)
{
	int e;

	for (e = 0; e < CHT_ENGINES; e++)
		fault(it, e, why, line);
}

/* what each engine makes of one cheat; returns how many of its codes are no raw code at all */
static int judge(cht_file *f, cht_item *it)
{
	int i, k, len, odd = 0;

	for (i = 0; i < it->n; i += len)
	{
		const cht_u32 a = f->pr[it->first + i][0], b = f->pr[it->first + i][1];
		const int line = f->prline[it->first + i], two = code_len(a) == 2, once = f->once[it->first + i];
		cht_u32 c = 0, at = ADDR(a), end, cnt, test = b;

		len = code_len(a);
		if (two && i + 1 >= it->n)
		{
			fault_all(it, CHT_R_CUT, line);
			break;
		}
		if (two)
		{
			if (f->once[it->first + i + 1] != once)
				fault_all(it, CHT_R_CUT, line);
			c = f->pr[it->first + i + 1][0];
			if (!c)			/* OPL set_cheats_list ends a cheat at a pair whose first word is 0 */
				fault(it, CHT_E_OPL, CHT_R_ZERO, line);
		}
		else if (!a)
			fault(it, CHT_E_OPL, CHT_R_ZERO, line);
		if (a & 0x0E000000u && (a >> 28) != 3 && (a >> 28) != 0xE)
			odd++;			/* address bits no PS2 address has */
		switch (a >> 28)
		{
		case 0:
			break;
		case 1:
			if (a & 1)
				fault_all(it, CHT_R_ALIGN, line);
			break;
		case 2:
		case 0xC:
			if (a & 3)
				fault_all(it, CHT_R_ALIGN, line);
			break;
		case 3:
			fault(it, CHT_E_NE1, CHT_R_TYPE, line);
			if (((a >> 20) & 0xF) > 5)
				fault_all(it, CHT_R_TYPE, line), odd++;
			else if (ADDR(b) & (two ? 3u : (a >> 20) & 2 ? 1u : 0u))
				fault_all(it, CHT_R_ALIGN, line);
			break;
		case 4:
			cnt = b >> 16;
			if (a & 3)
				fault_all(it, CHT_R_ALIGN, line);
			if (cnt > NE1_FILL_MAX)
				fault(it, CHT_E_NE1, CHT_R_COUNT, line);
			if (cnt > NE2_FILL_MAX)
				fault(it, CHT_E_NE2, CHT_R_COUNT, line);
			end = cnt ? at + (cnt - 1) * ((b & 0xFFFF) * 4) : at;
			if ((cnt && (b & 0xFFFF) && (cnt - 1) > (RAM_END - 4 - at) / ((b & 0xFFFF) * 4)) || end >= RAM_END)
				fault_all(it, CHT_R_COUNT, line);
			break;
		case 5:
			fault(it, CHT_E_NE1, CHT_R_TYPE, line);
			if (b > NE2_FILL_MAX * 4)
				fault(it, CHT_E_NE2, CHT_R_COUNT, line);
			if (b > RAM_END - at || ADDR(c) != c || b > RAM_END - ADDR(c))
				fault_all(it, CHT_R_COUNT, line);
			break;
		case 6:
			fault(it, CHT_E_NE1, CHT_R_TYPE, line);
			if (a & 3)
				fault_all(it, CHT_R_ALIGN, line);
			if (c >> 16 > 2)		/* 0 1 2 = 8 16 32 bits (the engine reads the high half only) */
				fault_all(it, CHT_R_TYPE, line);
			break;
		case 7:
			fault(it, CHT_E_NE1, CHT_R_TYPE, line);
			if (((b >> 20) & 0xFFF) > 5)
				fault_all(it, CHT_R_TYPE, line);
			else if (((b >> 20) & 1) && (a & 1))
				fault_all(it, CHT_R_ALIGN, line);
			break;
		case 9:
			break;
		case 0xE:
			at = ADDR(b);
			test = (((a >> 16) & 0xFF) << 24) | ((b >> 28) << 20) | (((a >> 24) & 0xF) << 16) | (a & 0xFFFF);
			/* fall through */
		case 0xD:
			if (((test >> 20) & 0xF) > 7 || ((test >> 16) & 0xF) > 1)
				fault_all(it, CHT_R_TYPE, line), odd++;
			else if (((test >> 20) & 0xF) > 3)
				fault(it, CHT_E_NE1, CHT_R_TYPE, line);
			if (!((test >> 16) & 1) && (at & 1))
				fault_all(it, CHT_R_ALIGN, line);
			k = i + 1 + (int)(test >> 24 ? test >> 24 : 1);
			if (k > it->n)
			{
				it->spill = 1;
				if (once)		/* it would cover lines of the next cheat, which run every time */
					fault(it, CHT_E_NE2, CHT_R_CUT, line);
			}
			for (k = k > it->n ? it->n : k; once && --k > i;)
				if (!f->once[it->first + k])
				{
					fault(it, CHT_E_NE2, CHT_R_CUT, line);
					break;
				}
			break;
		default:
			fault_all(it, CHT_R_TYPE, line), odd++;
			break;
		}
	}
	return odd;
}

static int only_hooks(const cht_file *f, const cht_item *it)
{
	int i;

	for (i = 0; i < it->n; i++)
		if (f->pr[it->first + i][0] >> 28 != 9)
			return 0;
	return it->n > 0;
}

int cht_parse(cht_file *f, const char *text, int len)
{
	const char *p = text, *end = text + len, *e, *s, *q;
	char name[CHT_NAME + 1] = "";
	int line = 0, i, k, bad = 0, once = 0;

	memset(f, 0, sizeof *f);
	if (len >= 3 && !memcmp(p, "\xEF\xBB\xBF", 3))
		p += 3;
	for (; p < end && *p; p = e < end ? e + 1 : e)
	{
		cht_u32 w[2];
		const char *cut;

		for (e = p; e < end && *e && *e != '\n'; e++)
			;
		line++;
		for (s = p; s < e && sp((unsigned char)*s); s++)
			;
		for (q = s; q < e && !(q + 1 < e && q[0] == '/' && q[1] == '/'); q++)
			;
		for (cut = s; cut < q && *cut != '#'; cut++)	/* OPL ends a line at '#' too */
			;
		while (cut > s && sp((unsigned char)cut[-1]))
			cut--;
		while (q > s && sp((unsigned char)q[-1]))
			q--;
		if (cut == s)
			continue;
		if (cut - s == 5 && (!memcmp(s, "@once", 5) || !memcmp(s, "@hold", 5)))
		{
			once = s[1] == 'o';
			continue;
		}
		if (!code_line(s, cut, w))
		{
			once = 0;
			k = (int)(q - s) > CHT_NAME ? CHT_NAME : (int)(q - s);	/* "Weapon #2" keeps its number here */
			for (i = 0; i < k; i++)
				name[i] = (unsigned char)s[i] < 32 ? ' ' : s[i];
			name[k] = 0;
			continue;
		}
		if (name[0])
		{
			if (f->n == CHT_ITEMS)
			{
				f->full = 1;
				break;
			}
			strcpy(f->it[f->n].name, name);
			f->it[f->n++].first = f->npr;
			name[0] = 0;
		}
		if (!f->n)
		{
			f->orphans++;
			continue;
		}
		if (f->npr == CHT_PAIRS)
		{
			f->full = 1;
			f->npr = f->it[--f->n].first;	/* a cheat cut short must not run */
			break;
		}
		f->pr[f->npr][0] = w[0];
		f->pr[f->npr][1] = w[1];
		f->once[f->npr] = (unsigned char)once;
		f->prline[f->npr++] = line;
		f->it[f->n - 1].n++;
	}
	for (i = 0; i < f->n; i++)
	{
		cht_item *it = &f->it[i];

		for (k = 0; k < i; k++)
			it->nth += same_name(f->it[k].name, it->name);
		it->master = same_name(it->name, "mastercode") || same_name(it->name, "master code") ||
			same_name(it->name, "enable code (must be on)") || only_hooks(f, it);
		bad += judge(f, it) > 0;
		for (k = 0; it->master && k < it->n; k += code_len(f->pr[it->first + k][0]))
			f->hooks += f->pr[it->first + k][0] >> 28 == 9;
	}
	f->encrypted = bad * 2 > f->n;
	return f->n;
}

int cht_picks_write(const cht_file *f, char *out, int size)
{
	int i, k = 0, r;

	if (size > 0)
		out[0] = 0;
	for (i = 0; i < f->n; i++)
	{
		if (f->it[i].master || !f->it[i].on)
			continue;
		r = snprintf(out + k, (size_t)(size - k), "%d\t%s\n", f->it[i].nth, f->it[i].name);
		if (r < 0 || r >= size - k)
			return -1;
		k += r;
	}
	return k;
}

int cht_picks_read(cht_file *f, const char *text, int len)
{
	const char *p = text, *end = text + len, *e;
	int i, lost = 0;

	for (i = 0; i < f->n; i++)
		f->it[i].on = 0;
	for (; p < end && *p; p = e < end ? e + 1 : e)
	{
		char name[CHT_NAME + 1];
		int nth = 0, k = 0;
		const char *s;

		for (e = p; e < end && *e && *e != '\n'; e++)
			;
		for (s = p; s < e && *s >= '0' && *s <= '9' && nth < CHT_ITEMS; s++)
			nth = nth * 10 + *s - '0';
		if (s == p || s == e || *s != '\t')
			continue;
		for (s++; s < e && *s != '\r' && k < CHT_NAME; s++)
			name[k++] = *s;
		name[k] = 0;
		for (i = 0; i < f->n; i++)
			if (!f->it[i].master && f->it[i].nth == nth && same_name(f->it[i].name, name))
				break;
		if (i < f->n)
			f->it[i].on = 1;
		else
			lost++;
	}
	return lost;
}

static int good_serial(const char *serial)
{
	const char *s;

	for (s = serial; s && *s; s++)
		if (hex((unsigned char)*s) < 0 && !(low((unsigned char)*s) >= 'a' && low((unsigned char)*s) <= 'z') && !strchr("_.-", *s))
			return 0;
	return s && s != serial && s - serial <= 15;
}

int cht_emit_ne(const cht_file *f, int engine, const char *serial, char *out, int size, int max_pairs, int *pairs, int *skipped)
{
	int pass, i, j, k, r, len, hook = 0, want = 0, once = 0;

	*pairs = *skipped = 0;
	if (size > 0)
		out[0] = 0;
	if (!good_serial(serial))
		return -2;
	for (i = 0; i < f->n; i++)
		if (!f->it[i].master && f->it[i].on)
		{
			if (f->it[i].why[engine])
				++*skipped;
			else
				want++;
		}
	if (!want)
		return 0;
	k = snprintf(out, (size_t)size, "\"Prism /ID %s\"\n", serial);
	if (k < 0 || k >= size)
		return -1;
	for (pass = 0; pass < 2; pass++)
		for (i = 0; i < f->n; i++)
		{
			const cht_item *it = &f->it[i];

			if (it->master ? pass : !pass || !it->on || it->why[engine])
				continue;
			for (j = len = 0; j < it->n; j++, len--)
			{
				const cht_u32 *w = f->pr[it->first + j];

				if (!len)		/* w starts a code; else it is the second line of one */
					len = code_len(w[0]), hook = w[0] >> 28 == 9;
				if (it->why[engine] && !hook)
					continue;	/* of a master code this engine cannot run whole, only the hook is needed */
				if (++*pairs > max_pairs)
					return -3;
				r = snprintf(out + k, (size_t)(size - k), "%s%08X %08X\n", f->once[it->first + j] == once ? "" : once ? "@hold\n" : "@once\n", w[0], w[1]);
				once = f->once[it->first + j];
				if (r < 0 || r >= size - k)
					return -1;
				k += r;
			}
		}
	return k;
}

/* ------------------------------------------------------------------ the program's words to wait for */

static cht_u32 le32(const unsigned char *p)
{
	return p[0] | (cht_u32)p[1] << 8 | (cht_u32)p[2] << 16 | (cht_u32)p[3] << 24;
}

/* may a picked code change the word at `at`? A pointer write (6) can go anywhere: not seen here */
static int touched(const cht_file *const *f, int nf, cht_u32 at)
{
	int i, j, k;

	for (i = 0; i < nf; i++)
		for (j = 0; j < f[i]->n; j++)
		{
			const cht_item *it = &f[i]->it[j];

			if (it->master || !it->on)
				continue;
			for (k = 0; k < it->n; k += code_len(f[i]->pr[it->first + k][0]))
			{
				const cht_u32 *w = f[i]->pr[it->first + k], t = w[0] >> 28;
				cht_u32 a = ADDR(w[0]), n;

				if (t == 3)
					a = ADDR(w[1]);
				if ((t < 4 || t == 7) && (a & ~3u) == at)
					return 1;
				if (t == 4 && at >= a)
				{
					n = (w[1] & 0xFFFF) * 4;
					if (at == a || (n && (at - a) % n == 0 && (at - a) / n < w[1] >> 16))
						return 1;
				}
				if (t == 5 && k + 1 < it->n && at + 4 > ADDR(w[2]) && at < ADDR(w[2]) + w[1])
					return 1;
			}
		}
	return 0;
}

int cht_emit_wait(const cht_file *const *f, int nf, const unsigned char *elf, int len, const char *serial, char *out, int size)
{
	cht_u32 at[4], v[4], base = 0, fsz = 0, off = 0, ph, entry, o, a;
	int i, n = 0, k, np, r;

	if (size > 0)
		out[0] = 0;
	if (!good_serial(serial))
		return -2;
	if (len < 52 || memcmp(elf, "\177ELF\1\1", 6))
		return 0;
	entry = le32(elf + 24);
	ph = le32(elf + 28);
	np = elf[44] | elf[45] << 8;
	for (i = 0; i < np; i++)			/* the part that holds the entry point: the program's code */
	{
		const unsigned char *p = elf + ph + 32u * (cht_u32)i;

		if (ph > (cht_u32)len || 32u * (cht_u32)(i + 1) > (cht_u32)len - ph)
			return 0;
		off = le32(p + 4), base = le32(p + 8), fsz = le32(p + 16);
		if (le32(p) == 1 && entry >= base && entry - base < fsz)
			break;
	}
	if (i == np || off > (cht_u32)len || fsz > (cht_u32)len - off || (off | base) & 3 || base >= RAM_END || fsz > RAM_END - base)
		return 0;
	/* 1: the last function's end. Code is not changed by the game, and the disc is read front to back, so when it is there nearly all
	 * of the program is. It is the first word: the module goes by it alone after a second. "jr ra" itself is the same everywhere, so
	 * the instruction before it is taken too, and only where a function's first instruction (addiu sp,sp,-n) is close by. */
	for (o = fsz & ~3u; o >= 264 && n < 2; o -= 4)
	{
		if (le32(elf + off + o - 4) != 0x03E00008)
			continue;
		for (i = 2; i <= 64 && le32(elf + off + o - 4 * (cht_u32)i) >> 15 != 0x27BD8000u >> 15; i++)
			;
		if (i > 64)
			continue;
		for (i = 2, n = 0; i <= 8; i++)
		{
			a = base + o - 4 * (cht_u32)i;
			if (le32(elf + off + o - 4 * (cht_u32)i) && le32(elf + off + o - 4 * (cht_u32)i) != 0x03E00008 && !touched(f, nf, a))
			{
				at[n] = a, v[n++] = le32(elf + off + o - 4 * (cht_u32)i);
				break;
			}
		}
		if (n && !touched(f, nf, base + o - 4))
			at[n] = base + o - 4, v[n++] = 0x03E00008;
		if (n)
			break;
	}
	if (!n)
		return 0;
	a = entry & ~3u;				/* 2: where it starts */
	if (a >= base && a - base + 4 <= fsz && le32(elf + off + (a - base)) && !touched(f, nf, a))
		at[n] = a, v[n++] = le32(elf + off + (a - base));
	for (o = fsz & ~3u; o >= 4 && !le32(elf + off + o - 4); o -= 4)	/* 3: its very last word, often data */
		;
	if (o >= 4 && !touched(f, nf, base + o - 4))
		at[n] = base + o - 4, v[n++] = le32(elf + off + o - 4);
	k = snprintf(out, (size_t)size, "\"Prism /ID %s\"\n", serial);
	for (i = 0; i < n; i++)
	{
		if (k < 0 || k >= size)
			return -1;
		r = snprintf(out + k, (size_t)(size - k), "@wait %08X %08X\n", at[i], v[i]);
		k = r < 0 ? -1 : k + r;
	}
	return k < 0 || k >= size ? -1 : k;
}
