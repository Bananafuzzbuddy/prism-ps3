/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
/* The user's cheats (ne65cht). cfg cheats=1 turns them on; without it nothing here runs but one test of a flag.
 *
 * Why not in ne_cht.c: that list (the online patches) runs when netemu translates new PS2 code, which a settled game
 * hardly does, so a value the game keeps changing is not held. This list runs from SYS's main loop instead: ne_tick
 * sits on `bl 0x170da0` at 0x11ded8 (tools/ne_patch.py MOD_CALLS), which every pass makes, and at most one pass in 1/60 s does any work.
 * The two hooks run on different hardware threads (the translator is also entered from the PS2 program's own thread), so the
 * lists share no state. Stores go through the same window as ne_cht.c's. A store into code that was translated already is
 * found by 0x170da0 itself, which hashes the translated lines in turn (lr/cheats/NETEMU_TICK.md).
 *
 * The file is written by Prism (lr/cheats/src/cht_core.c): one "/ID SERIAL" header, then "XXXXXXXX YYYYYYYY" lines, master codes
 * first. All PS2RD code types: 0 1 2 3 4 5 6 7 C D E, and 9 (the game ELF the codes are for, as in ne_cht.c).
 * Three more lines, for PCSX2 patches (lr/cheats/src/pnach.c):
 *   @wait AAAAAAAA VVVVVVVV  (at most 4) nothing is written until the game's program is in memory: every such word holds, or the first
 *                            one has held for a second (the others may be data the game has changed by then)
 *   @once                    the lines after it run once each time the program appears, in the first run
 *   @hold                    back to every run (the default, and after each header)
 * Once started the list stays on, as in PCSX2. If the first @wait word goes and comes back, the @once lines run again.
 *
 * Every address is checked against the PS2's 32 MB, at load or (6, whose address is in the game's memory) at run time.
 * 3 and 7 read, change and write; the game runs meanwhile, so a step can be lost. 3 steps once per run: 60 a second.
 *
 * No room is left in .bss, so the state sits in the spare tail of the patch table's window, and the table is built IN
 * PLACE over the file's text: a line is at least 17 characters, an entry 12 bytes, and a line is read whole before
 * its entry is written, so the table never catches up with the text. */
#include "ne.h"
#include "ne_libc.h"
#include "ne_api.h"
#include "ne_cht.h"
#include "ne_cheat.h"
#include "ne_entry.h"
#include "ne_dev9.h"
#include "lr.h"

#define EE_WIN		0x200000000ULL
#define EE_SIZE		0x2000000u
#define EE_ADDR(w)	((w) & 0x1FFFFFFu)
#define PERIOD		(LR_TB_PER_MS * 1000 / 60)
#define REPORT_MS	5000
#define REPORTS		12

enum { K_NONE, K_W8, K_W16, K_W32, K_ADD, K_FILL, K_COPY, K_PTR, K_BIT, K_STOP, K_TEST };

typedef struct
{
	u32 a, b;
	u8 kind, x, n, once;	/* x: the width (1 2 4) | K_ADD 0x10 = subtract | K_BIT, K_TEST the operation << 4 */
} code;

typedef struct
{
	volatile u32 ready;
	u32 codes, sections, matched, hooks;
	u32 hook_a[NE_CHEAT_HOOKS], hook_v[NE_CHEAT_HOOKS];
	u32 waits, wait_a[NE_CHEAT_WAITS], wait_v[NE_CHEAT_WAITS];
	u32 started, gone, held, starts, waiting;	/* held: runs in a row the first @wait word has been there */
	u32 upto;			/* @once lines in front of this index are done */
	u64 last;			/* timebase of the last run */
	u32 passes, runs, idle, writes, wild;	/* wild: pointer writes left out (no pointer yet, or it leads out of RAM) */
	u64 rep_tb;
	u32 rep_passes, rep_runs, reports;
} state;
typedef char state_fits[(sizeof(state) <= NE_CHEAT_END - NE_CHEAT_BASE) ? 1 : -1];
#define C	((state *)NE_CHEAT_BASE)

static u32 rd8(u32 a)
{
	return *(volatile u8 *)(EE_WIN + a);
}

static u32 rd16(u32 a)
{
	u32 v;

	__asm__ volatile("lhbrx %0,0,%1" : "=r"(v) : "r"(EE_WIN + a));
	return v;
}

static u32 rd32(u32 a)
{
	u32 v;

	__asm__ volatile("lwbrx %0,0,%1" : "=r"(v) : "r"(EE_WIN + a));
	return v;
}

static u32 get(u32 a, u32 width)
{
	return width == 1 ? rd8(a) : width == 2 ? rd16(a) : rd32(a);
}

static void put(u32 a, u32 v, u32 width)
{
	v = width == 1 ? v & 0xFF : width == 2 ? v & 0xFFFF : v;
	if (get(a, width) == v)
		return;
	if (width == 1)
		*(volatile u8 *)(EE_WIN + a) = (u8)v;
	else if (width == 2)
		__asm__ volatile("sthbrx %0,0,%1" :: "r"(v), "r"(EE_WIN + a) : "memory");
	else
		__asm__ volatile("stwbrx %0,0,%1" :: "r"(v), "r"(EE_WIN + a) : "memory");
	C->writes++;
}

/* ------------------------------------------------------------------ loading (thread context) */

/* the first line of a code -> its entry. Returns 0 = not a code this engine runs */
static int first(code *c, u32 a, u32 b, int *two)
{
	u32 t = a >> 28, op, at = EE_ADDR(a);

	*two = t == 4 || t == 5 || t == 6;
	if (!a)				/* OPL's engine passes over it */
		return 1;
	c->a = at;
	c->b = b;
	switch (t)
	{
	case 0:
		c->x = 1;
		c->kind = K_W8;
		return 1;
	case 1:
		c->x = 2;
		if (at & 1)
			return 0;
		c->kind = K_W16;
		return 1;
	case 2:
		c->x = 4;
		if (at & 3)
			return 0;
		c->kind = K_W32;
		return 1;
	case 3:				/* 3-0svvvv aaaaaaaa; s 0/1 8-bit +/-, 2/3 16-bit, 4/5 32-bit with v on the second line */
		op = (a >> 20) & 0xF;
		*two = (op & 6) >= 4;
		c->x = (u8)((op & 6) >= 4 ? 4 : op & 2 ? 2 : 1);
		c->a = EE_ADDR(b);
		c->b = a & 0xFFFF;
		if (op > 5 || (c->a & (c->x - 1u)))
			return 0;
		c->x |= (op & 1) << 4;
		c->kind = K_ADD;
		return 1;
	case 4:				/* b = nnnnssss; n 0 writes once, as in OPL's engine */
		if (!(b >> 16))
			c->b = b |= 0x10000;
		if ((at & 3) || (b >> 16) > NE_CHEAT_FILL || (u64)at + (u64)((b >> 16) - 1) * ((b & 0xFFFF) * 4) >= EE_SIZE)
			return 0;
		c->kind = K_FILL;
		return 1;
	case 5:				/* b bytes; 0 copies one, as in OPL's engine */
		if (!b)
			c->b = b = 1;
		if (b > NE_CHEAT_FILL * 4 || (u64)at + b > EE_SIZE)
			return 0;
		c->kind = K_COPY;
		return 1;
	case 6:
		if (at & 3)
			return 0;
		c->kind = K_PTR;
		return 1;
	case 7:
		op = b >> 20;
		c->x = op & 1 ? 2 : 1;
		if (op > 5 || (at & (c->x - 1u)))
			return 0;
		c->x |= (op >> 1) << 4;
		c->kind = K_BIT;
		return 1;
	case 9:
		if (C->hooks < NE_CHEAT_HOOKS)
		{
			C->hook_a[C->hooks] = at & ~3u;
			C->hook_v[C->hooks] = b;
		}
		C->hooks++;
		return 1;
	case 0xC:
		if (at & 3)
			return 0;
		c->kind = K_STOP;
		return 1;
	case 0xE:			/* Ewnnvvvv taaaaaaa = Daaaaaaa nntwvvvv */
		c->a = at = EE_ADDR(b);
		b = ((a >> 16) & 0xFF) << 24 | (b >> 28) << 20 | ((a >> 24) & 0xF) << 16 | (a & 0xFFFF);
		/* fall through */
	case 0xD:
		op = (b >> 20) & 0xF;
		c->x = (b >> 16) & 1 ? 1 : 2;
		c->b = b & (c->x == 1 ? 0xFF : 0xFFFF);
		c->n = (u8)(b >> 24 ? b >> 24 : 1);
		if (op > 7 || ((b >> 16) & 0xF) > 1 || (at & (c->x - 1u)))
			return 0;
		c->x |= op << 4;
		c->kind = K_TEST;
		return 1;
	default:
		return 0;
	}
}

/* the second line of a two-line code, kept as its own entry (a D test counts lines) */
static int second(code *c, code *d, u32 a, u32 b)
{
	d->a = a;
	d->b = b;
	if (c->kind == K_ADD)
		c->b = a;
	else if (c->kind == K_COPY)
		return a < EE_SIZE && (u64)a + c->b <= EE_SIZE;
	else if (c->kind == K_PTR)
	{
		if (a >> 16 > 2)
			return 0;
		c->x = (u8)(1u << (a >> 16));
	}
	return 1;
}

/* "@once" / "@hold" / "@wait A V". -> 0 = a wait this engine cannot keep; any other line is a name and means nothing */
static int directive(const char *s, u32 *once)
{
	u32 a, v;

	if (!strncmp(s, "@once", 5))
		*once = 1;
	else if (!strncmp(s, "@hold", 5))
		*once = 0;
	else if (!strncmp(s, "@wait", 5))
	{
		if (!ne_cht_pair(s + 5, &a, &v) || C->waits == NE_CHEAT_WAITS || a >= EE_SIZE || (a & 3))
			return 0;
		C->wait_a[C->waits] = a;
		C->wait_v[C->waits++] = v;
	}
	return 1;
}

int ne_cheat_load(const char *serial)
{
	int fd = ne_ufs_open(NE_CHEAT_FILE), n, two = 0, active = 0;
	char *p, *e, *s, *text = ne_cht_text(), want[16], id[16];
	code *tab = (code *)text, *c = 0;
	u32 line = 0, bad = 0, once = 0, cover = 0, w[2] = { 0, 0 };	/* cover: the index after the last line an @once test covers */

	memset(C, 0, sizeof(*C));
	if (fd < 0)
	{
		lr_log("cheats: no %s\n", NE_CHEAT_FILE);
		return 0;
	}
	n = ne_ufs_read(fd, 0, text, NE_CHT_BYTES);
	ne_ufs_close(fd);
	if (n <= 0 || n >= NE_CHT_BYTES)	/* a file cut off would end inside a cheat: none of it */
	{
		lr_log("cheats: %s: %d bytes, not used\n", NE_CHEAT_FILE, n);
		return 0;
	}
	text[n] = 0;
	ne_cht_norm(want, sizeof(want), serial, serial + strlen(serial));
	for (p = text; *p; p = e)
	{
		int ok;

		for (e = p; *e && *e != '\n' && *e != '\r'; e++)
			;
		line++;
		for (s = p; s < e && (*s == ' ' || *s == '\t'); s++)
			;
		if (*e)
		{
			int cr = *e == '\r';

			*e++ = 0;
			if (cr && *e == '\n')
				e++;
		}
		if (*s == '"')
		{
			ne_cht_header(s, s + strlen(s), id, sizeof(id));
			active = id[0] && want[0] && !strcmp(id, want);
			C->sections++;
			C->matched += active;
			c = 0;
			two = 0;
			once = 0;
			continue;
		}
		if (active && *s == '@' && !directive(s, &once))
		{
			bad = line;
			break;
		}
		if (!active || !ne_cht_pair(s, &w[0], &w[1]))
			continue;
		if (C->codes >= NE_CHEAT_PAIRS)
		{
			lr_log("cheats: more than %d lines, none used\n", NE_CHEAT_PAIRS);
			C->codes = 0;
			c = 0;
			break;
		}
		memset(&tab[C->codes], 0, sizeof(code));
		tab[C->codes].once = (u8)once;
		if (two)
		{
			two = 0;
			ok = second(c, &tab[C->codes], w[0], w[1]) && c->once == once;
		}
		else
		{
			c = &tab[C->codes];
			ok = first(c, w[0], w[1], &two);
		}
		if (C->codes < cover && !once)	/* its test runs once, the line every time: unguarded from then on */
			ok = 0;
		if (once && c->kind == K_TEST && C->codes + 1 + c->n > cover)
			cover = C->codes + 1 + c->n;
		C->codes++;
		if (!ok)
		{
			bad = line;
			break;
		}
	}
	if (two && c && !bad)			/* the file ends inside a code */
		bad = line;
	/* one line wrong: none of them. A test left out would let the writes it guards run unguarded */
	if (bad)
	{
		lr_log("cheats: line %u (%08x) is no code this engine runs: none used\n", bad, w[0]);
		C->codes = C->hooks = C->waits = 0;
	}
	lr_log("cheats: %d bytes, serial [%s]: %u lines in effect (%u sections, %u for this disc), %u hook words, %u wait words\n",
		n, want, C->codes, C->sections, C->matched, C->hooks, C->waits);
	C->rep_tb = lr_tb();
	__asm__ volatile("lwsync" ::: "memory");
	C->ready = 1;				/* with no line too: the pass counter is wanted */
	return (int)C->codes;
}

/* ------------------------------------------------------------------ running (SYS's main loop) */

/* is the game's program there? 0 = not yet, nothing may be written */
static int program(void)
{
	u32 k, first, all;

	if (!C->waits)
	{
		if (!C->started)
			C->started = C->starts = 1;
		return 1;
	}
	first = rd32(C->wait_a[0]) == C->wait_v[0];
	for (k = 1, all = first; k < C->waits; k++)
		all &= rd32(C->wait_a[k]) == C->wait_v[k];
	if (!first)
	{
		C->gone = 1;
		C->held = 0;
	}
	else if (!C->started || C->gone)
	{
		C->held++;
		if (all || C->held > NE_CHEAT_GRACE)
		{
			C->started = 1;
			C->gone = 0;
			C->upto = 0;
			C->starts++;
		}
	}
	if (!C->started)
		C->waiting++;
	return C->started != 0;
}

static void run(void)
{
	const code *tab = (const code *)ne_cht_text();
	u32 i, k, n = C->hooks < NE_CHEAT_HOOKS ? C->hooks : NE_CHEAT_HOOKS;

	if (C->hooks)
	{
		for (k = 0; k < n && rd32(C->hook_a[k]) != C->hook_v[k]; k++)
			;
		if (k == n)
		{
			C->idle++;
			return;
		}
	}
	if (!program())
		return;
	for (i = 0; i < C->codes; i++)
	{
		const code *c = &tab[i], *d = c + 1;	/* a two-line code always has its second entry (ne_cheat_load) */
		u32 width = c->x & 0xF, op = c->x >> 4, v, m;

		if (c->once && (i < C->upto || C->gone))
			continue;
		switch (c->kind)
		{
		case K_W8:
		case K_W16:
		case K_W32:
			put(c->a, c->b, width);
			break;
		case K_ADD:
			v = get(c->a, width);
			put(c->a, op ? v - c->b : v + c->b, width);
			break;
		case K_FILL:
			for (k = 0; k < c->b >> 16; k++)
				put(c->a + k * ((c->b & 0xFFFF) * 4), d->a + k * d->b, 4);
			break;
		case K_COPY:
			for (k = 0; k < c->b; k++)
				put(d->a + k, rd8(c->a + k), 1);
			break;
		case K_PTR:
			v = rd32(c->a) & 0x3FFFFFFC;
			m = v + d->b;
			if (m >> 29 == 1)		/* 0x2xxxxxxx / 0x3xxxxxxx: the uncached views of the same RAM */
				m &= 0xFFFFFFF;
			if (!v || m >= EE_SIZE || (m & (width - 1)))
				C->wild++;
			else
				put(m, c->b, width);
			break;
		case K_BIT:
			v = get(c->a, width);
			put(c->a, op == 0 ? v | c->b : op == 1 ? v & c->b : v ^ c->b, width);
			break;
		case K_STOP:
			if (rd32(c->a) != c->b)
				goto stop;
			break;
		case K_TEST:
			v = get(c->a, width);
			m = c->b;
			if (!(op == 0 ? v == m : op == 1 ? v != m : op == 2 ? v < m : op == 3 ? v > m :
				op == 4 ? !(v & m) : op == 5 ? (v & m) != 0 : op == 6 ? !(v | m) : (v | m) != 0))
				i += c->n;
			break;
		default:
			break;
		}
	}
stop:
	if (i > C->upto && !C->gone)
		C->upto = i;
}

static void pass(void)
{
	u64 now;

	if (!C->ready)
		return;
	C->passes++;
	now = lr_tb();
	if (now - C->last < PERIOD)
		return;
	C->last = now - C->last < 2 * PERIOD ? C->last + PERIOD : now;	/* keep the beat; after a gap start afresh */
	C->runs++;
	run();
}

/* netemu's SYS thread calls this in place of its own check for changed PS2 code, which then runs as stock. No loader and no ABI in between:
 * the module is in the same flash file, and the state it looks at is zero from boot until ne_cheat_load is done. */
static const ne_fdesc d_check = { 0x170DA0ULL, NE_TOC };

NE_ENTRY(void, ne_tick, (void))
{
	pass();
	((void (*)(void))(void *)&d_check)();
}

/* ------------------------------------------------------------------ reporting (thread context) */

void ne_cheat_report(void)
{
	u64 now;
	u32 ms, p, r;

	if (!C->ready || C->reports >= REPORTS)
		return;
	now = lr_tb();
	ms = (u32)((now - C->rep_tb) / LR_TB_PER_MS);
	if (ms < REPORT_MS)
		return;
	p = C->passes;
	r = C->runs;
	lr_log("cheats: %u passes and %u runs in %u ms; idle %u, writes %u, wild %u, starts %u, waited %u\n", p - C->rep_passes, r - C->rep_runs, ms,
		C->idle, C->writes, C->wild, C->starts, C->waiting);
	lr_log_flush();
	C->rep_tb = now;
	C->rep_passes = p;
	C->rep_runs = r;
	C->reports++;
}
