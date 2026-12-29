/* Per-game EE patches from a FILE (ne16, 12-01; Bananafuzzbuddy: "one flash for every game").
 *
 * The file is /dev_hdd0/tmp/prism_ne.cht in the PS2RD / OPL .cht text format the revival communities publish
 * (e.g. SaveMGO's codes, verbatim):
 *   "Title /ID SLUS_212.43"      a game section; the codes under it apply only when this disc's serial matches
 *   Mastercode / DNAS / ...      cheat names: ignored (every code in a matching section is on)
 *   d1322414 00007474            a raw (decrypted) code pair
 *   // comment
 * Codes before the first "/ID" header apply to every game; a file with no /ID header at all applies whole.
 * The serial comes from the disc's SYSTEM.CNF (BOOT2) when NE serves the disc, or from cfg id=.
 *
 * Code types (ps2rd Documentation/code_types.txt): the address is the first word & 0x1FFFFFF (25 bits). SaveMGO's
 * guard d1322414 is EE 0x1322414, NOT 0x322414: ne13-ne15 dropped bit 24 and so watched the wrong word all along.
 *   0aaaaaaa 000000vv   8-bit write          Caaaaaaa vvvvvvvv   stop the list unless the 32-bit word == v
 *   1aaaaaaa 0000vvvv   16-bit write         Daaaaaaa nnt0vvvv   16-bit test, run the next n pairs if true
 *   2aaaaaaa vvvvvvvv   32-bit write         Daaaaaaa nnt100vv   8-bit test   (t: 0 ==  1 !=  2 <  3 >; n 0 = 1)
 *   4aaaaaaa nnnnssss   n words from a, step s*4, value v + k*i (second pair: vvvvvvvv iiiiiiii)
 *   E0nnvvvv taaaaaaa / E1nn00vv taaaaaaa   = the D test (deprecated form)
 *   9aaaaaaa vvvvvvvv (the engine hook): NE needs no hook, but CodeBreaker / PS2RD run the codes only FROM it, i.e. only
 *   while that game ELF is in memory. So here the codes run only while one of the 9-lines' words is there (no 9-line =
 *   always). SaveMGO's 90183688 0c07b869 is MGS3_N.ELF's own word (its unpacked image), not the boot ELF's; without
 *   this, unguarded lines (their Widescreen 2026D1DC) would write into whatever ELF is running. Everything else (3, 5, 6, 7, D tests 4-7) is REJECTED and
 *   kept as a no-op pair, so a D test's line count still covers the lines its author meant. The first rejected line
 *   is logged with its number. 3 and 7 modify in place, and NE runs the list at its own rate, not once per frame.
 * Writes are write-if-different, every evaluation (a code the game overwrites comes back at the next one).
 *
 * WHERE it runs: netemu's JIT translator 0x17f0d4 calls netemu's own CONFIG patcher (0x122a4c) right before it
 * translates each new EE block (0x17f148; the lookup 0x170fc8 missed). The loader puts ne_tr_jit on that call: the
 * module runs this list there, then netemu's patcher runs as before. So a patch lands before the code it changes is
 * first translated, the moment netemu chose for its own patches, on SYS's thread under the JIT's lock, reading and
 * writing EE memory through EA 0x2_0000_0000 exactly as 0x122a4c does (ldbrx/stdbrx, no invalidation call). The old
 * trigger (MECHA's disc reads) was rare while online: ne15's live lines show 3 disc reads while 4000+ adapter reads
 * went by. Under that lock: no log, no I/O, no wait. ne_cht_report() logs from MECHA afterwards.
 * A patch written after its block was ALREADY translated may not take effect (netemu's own patches share this). */
#include "ne.h"
#include "ne_libc.h"
#include "ne_api.h"
#include "ne_cht.h"
#include "ne_dev9.h"
#include "lr.h"

#define EE_WIN		0x200000000ULL		/* the EE address space as netemu's patcher sees it, little-endian */
#define EE_ADDR(w)	((w) & 0x1FFFFFFu)
#define CHT_BYTES	NE_CHT_BYTES
#define CHT_PAIRS	1024
#define SER_MAX		4096			/* a 4-type's count limit */
#define SCAN_LO		0x100000u
#define SCAN_HI		0x2000000u
#define SCAN_STEP	0x10000u

enum { K_NOP, K_W8, K_W16, K_W32, K_SER, K_SERDATA, K_C, K_T16, K_T8 };

typedef struct
{
	u32 a, b;		/* the pair as given (E converted to D form) */
	u8 kind, t, n, pad;
} code;

/* The module's .bss had 5.8 KB left (ne15), so the file and the table live in XBUF's unused tail (ne_dev9.h): RA = EA in
 * ra_data_rw, zeroed by netemu's patched boot clear every boot. */
typedef struct
{
	code codes[CHT_PAIRS];
	char text[CHT_BYTES + 1];
} cht_area;
typedef char cht_area_fits[(sizeof(cht_area) <= NE_CHT_END - NE_CHT_BASE) ? 1 : -1];
#define CODES	(((cht_area *)NE_CHT_BASE)->codes)
#define TEXT	(((cht_area *)NE_CHT_BASE)->text)

ne_cht_stats ne_cht;
static volatile int ready;
static int reported_true, reported_write, reported_scan;
static const char *needle[NE_CHT_NEEDLES] = { "https://", "konamionline", 0 };	/* [2] = the serial */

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

static void wr8(u32 a, u32 v)
{
	*(volatile u8 *)(EE_WIN + a) = (u8)v;
}

static void wr16(u32 a, u32 v)
{
	__asm__ volatile("sthbrx %0,0,%1" :: "r"(v), "r"(EE_WIN + a) : "memory");
}

static void wr32(u32 a, u32 v)
{
	__asm__ volatile("stwbrx %0,0,%1" :: "r"(v), "r"(EE_WIN + a) : "memory");
}

/* ------------------------------------------------------------------ parsing (thread context) */

char *ne_cht_text(void)
{
	return TEXT;
}

static int hexval(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

/* "XXXXXXXX YYYYYYYY" (spaces/tabs around, nothing else but a // comment after) -> 1 */
int ne_cht_pair(const char *s, u32 *a, u32 *b)
{
	u32 w[2] = { 0, 0 };
	int k, i;

	for (k = 0; k < 2; k++)
	{
		while (*s == ' ' || *s == '\t')
			s++;
		for (i = 0; i < 8; i++, s++)
		{
			int h = hexval(*s);

			if (h < 0)
				return 0;
			w[k] = (w[k] << 4) | (u32)h;
		}
		if (*s && *s != ' ' && *s != '\t' && *s != '/')
			return 0;
	}
	while (*s == ' ' || *s == '\t')
		s++;
	if (*s && !(s[0] == '/' && s[1] == '/'))
		return 0;
	*a = w[0];
	*b = w[1];
	return 1;
}

/* letters and digits only, upper case: SLUS_212.43 and SLUS-21243 are the same disc */
void ne_cht_norm(char *out, int n, const char *s, const char *end)
{
	int k = 0;

	for (; s < end && *s && k < n - 1; s++)
	{
		char c = *s;

		if (c >= 'a' && c <= 'z')
			c = (char)(c - 32);
		if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
			out[k++] = c;
	}
	out[k] = 0;
}

/* a header line: the normalised /ID token into id ("" = a header without one) */
void ne_cht_header(const char *s, const char *end, char *id, int n)
{
	const char *p, *q;

	id[0] = 0;
	for (p = s; p + 4 <= end; p++)
		if (p[0] == '/' && (p[1] == 'I' || p[1] == 'i') && (p[2] == 'D' || p[2] == 'd') && p[3] == ' ')
			break;
	if (p + 4 > end)
		return;
	p += 4;
	while (p < end && *p == ' ')
		p++;
	for (q = p; q < end && *q != ' ' && *q != '"' && *q != '\t'; q++)
		;
	ne_cht_norm(id, n, p, q);
}

static void reject(u32 line, u32 a)
{
	if (!ne_cht.rejected++)
	{
		ne_cht.bad_line = line;
		ne_cht.bad_word = a;
	}
}

/* one pair in effect -> CODES[]; returns 0 when the table is full */
static int add(u32 line, u32 a, u32 b, int *pending_ser)
{
	code *c;
	u32 type = a >> 28, t, sz;

	if (ne_cht.codes >= CHT_PAIRS)
		return 0;
	c = &CODES[ne_cht.codes++];
	memset(c, 0, sizeof(*c));
	c->a = a;
	c->b = b;
	c->kind = K_NOP;
	if (*pending_ser)
	{
		*pending_ser = 0;
		c->kind = K_SERDATA;
		return 1;
	}
	switch (type)
	{
	case 0x0:
		c->kind = K_W8;
		break;
	case 0x1:
		if (a & 1)
			reject(line, a);
		else
			c->kind = K_W16;
		break;
	case 0x2:
		if (a & 3)
			reject(line, a);
		else
			c->kind = K_W32;
		break;
	case 0x4:
		*pending_ser = 1;		/* its second pair is data, even when the code is rejected */
		if ((a & 3) || (b >> 16) > SER_MAX)
			reject(line, a);
		else
			c->kind = K_SER;
		break;
	case 0xC:
		if (a & 3)
			reject(line, a);
		else
			c->kind = K_C;
		break;
	case 0xE:
		/* E0nnvvvv taaaaaaa (16-bit) / E1nn00vv taaaaaaa (8-bit) -> the D form */
		sz = (a >> 24) & 0xF;
		t = b >> 28;
		c->a = 0xD0000000u | EE_ADDR(b);
		c->b = (((a >> 16) & 0xFF) << 24) | (t << 20) | (sz << 16) | (a & (sz ? 0xFF : 0xFFFF));
		a = c->a;
		b = c->b;
		/* fall through */
	case 0xD:
		t = (b >> 20) & 0xF;
		sz = (b >> 16) & 0xF;
		if (t > 3 || sz > 1 || (!sz && (a & 1)))
		{
			reject(line, a);
			break;
		}
		c->kind = sz ? K_T8 : K_T16;
		c->t = (u8)t;
		c->n = (u8)((b >> 24) ? (b >> 24) : 1);
		break;
	case 0x9:
		if (ne_cht.hooks < NE_CHT_HOOKS)
		{
			ne_cht.hook_a[ne_cht.hooks] = EE_ADDR(a) & ~3u;
			ne_cht.hook_v[ne_cht.hooks] = b;
		}
		ne_cht.hooks++;		/* a no-op in the list, a condition on all of it */
		break;
	default:
		reject(line, a);
		break;
	}
	return 1;
}

/* thread context, at setup: read the file, keep the pairs that apply to this disc. -> pairs in effect */
int ne_cht_load(const char *serial, const char *peeks, int scan)
{
	int fd = ne_ufs_open(NE_CHT_FILE), n, active = 1, pending_ser = 0;
	char want[16], id[16];
	char *p, *e;
	u32 line = 0;

	memset(&ne_cht, 0, sizeof(ne_cht));
	ne_cht_norm(want, sizeof(want), serial, serial + strlen(serial));
	strcpy(ne_cht.serial, want);
	needle[2] = ne_cht.serial[0] ? serial : 0;
	ne_cht.scan_done = !scan;
	ne_cht.scan_next = SCAN_LO;
	/* peek=1322414,36b1e8,...: EE words the translator samples (diag) */
	for (p = (char *)peeks; p && *p && ne_cht.npeek < NE_CHT_PEEKS;)
	{
		u32 v = 0;

		if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X'))
			p += 2;
		while (hexval(*p) >= 0)
			v = (v << 4) | (u32)hexval(*p++);
		ne_cht.peek_addr[ne_cht.npeek++] = EE_ADDR(v) & ~3u;
		while (*p && hexval(*p) < 0)
			p++;
	}
	if (fd < 0)
	{
		lr_log("cht: no %s (no patches)%s\n", NE_CHT_FILE, ne_cht.npeek || scan ? "; peek/scan only" : "");
		goto done;
	}
	n = ne_ufs_read(fd, 0, TEXT, CHT_BYTES);
	ne_ufs_close(fd);
	if (n <= 0)
	{
		lr_log("cht: %s unreadable (%d)\n", NE_CHT_FILE, n);
		goto done;
	}
	TEXT[n] = 0;
	for (p = TEXT; *p; p = e)
	{
		u32 a, b;
		char *s;

		for (e = p; *e && *e != '\n' && *e != '\r'; e++)
			;
		line++;
		s = p;
		while (s < e && (*s == ' ' || *s == '\t'))
			s++;
		if (*e)
		{
			*e++ = 0;
			if (e[-1] == '\r' && *e == '\n')
				e++;
		}
		if (*s == '"')
		{
			ne_cht_header(s, s + strlen(s), id, sizeof(id));
			if (id[0])
			{
				ne_cht.sections++;
				active = want[0] && !strcmp(id, want);
				ne_cht.matched += active;
			}
			pending_ser = 0;
			continue;
		}
		if (!active || !ne_cht_pair(s, &a, &b))
			continue;
		if (!add(line, a, b, &pending_ser))
		{
			lr_log("cht: more than %d pairs; the rest are ignored\n", CHT_PAIRS);
			break;
		}
	}
	if (pending_ser)
		reject(line, 0x40000000u);	/* a 4-type with no second pair */
	lr_log("cht: %s %d bytes, serial [%s]: %u pairs in effect (%u /ID sections, %u for this disc), %u hook words, "
		"%u rejected\n", NE_CHT_FILE, n, ne_cht.serial, ne_cht.codes, ne_cht.sections, ne_cht.matched,
		ne_cht.hooks, ne_cht.rejected);
	if (ne_cht.rejected)
		lr_log("cht: first rejected: line %u (%08x): not a type NE runs (0 1 2 4 C D E; D/E tests 0-3)\n",
			ne_cht.bad_line, ne_cht.bad_word);
	if (ne_cht.sections && !ne_cht.matched)
		lr_log("cht: no section names this disc%s\n", want[0] ? "" : " (serial unknown: set cfg id=)");
done:
	if (ne_cht.npeek)
		lr_log("cht: peek %x %x %x %x\n", ne_cht.peek_addr[0], ne_cht.peek_addr[1], ne_cht.peek_addr[2],
			ne_cht.peek_addr[3]);
	__asm__ volatile("lwsync" ::: "memory");
	ready = ne_cht.codes || ne_cht.npeek || !ne_cht.scan_done;
	return (int)ne_cht.codes;
}

/* ------------------------------------------------------------------ the translator hook */

static int test(const code *c)
{
	u32 v = c->kind == K_T8 ? rd8(EE_ADDR(c->a)) : rd16(EE_ADDR(c->a));
	u32 w = c->b & (c->kind == K_T8 ? 0xFF : 0xFFFF);

	switch (c->t)
	{
	case 0:
		return v == w;
	case 1:
		return v != w;
	case 2:
		return v < w;
	default:
		return v > w;
	}
}

static void put(u32 a, u32 v, int size, u32 pc)
{
	u32 now = size == 1 ? rd8(a) : size == 2 ? rd16(a) : rd32(a);

	if (now == v)
		return;
	if (size == 1)
		wr8(a, v);
	else if (size == 2)
		wr16(a, v);
	else
		wr32(a, v);
	if (!ne_cht.writes++)
	{
		ne_cht.first_write_pc = pc;
		ne_cht.first_write_eval = ne_cht.evals;
	}
}

static void scan_step(void)
{
	u32 a = ne_cht.scan_next, end = a + SCAN_STEP, k;

	for (; a < end; a++)
	{
		u32 c0 = rd8(a);

		for (k = 0; k < NE_CHT_NEEDLES; k++)
		{
			const char *s = needle[k];
			u32 i;

			if (!s || c0 != (u8)s[0] || a + strlen(s) > SCAN_HI)
				continue;
			for (i = 1; s[i] && rd8(a + i) == (u8)s[i]; i++)
				;
			if (!s[i] && ne_cht.nhits[k]++ < NE_CHT_HITS)
				ne_cht.hit[k][ne_cht.nhits[k] - 1] = a;
		}
	}
	ne_cht.scan_next = end;
	if (end >= SCAN_HI)
		ne_cht.scan_done = 1;
}

void ne_cht_jit(u64 pc64)
{
	u32 pc = (u32)pc64, i, skip = 0;

	if (!ready)
		return;
	ne_cht.evals++;
	for (i = 0; i < ne_cht.npeek; i++)
		ne_cht.peek[i] = rd32(ne_cht.peek_addr[i]);
	if (!ne_cht.scan_done)
		scan_step();
	if (ne_cht.hooks)
	{
		u32 k, n = ne_cht.hooks < NE_CHT_HOOKS ? ne_cht.hooks : NE_CHT_HOOKS;

		for (k = 0; k < n && rd32(ne_cht.hook_a[k]) != ne_cht.hook_v[k]; k++)
			;
		if (k == n)
		{
			ne_cht.idle++;		/* none of the codes' ELFs is in memory */
			return;
		}
	}
	for (i = 0; i < ne_cht.codes; i++)
	{
		const code *c = &CODES[i];
		u32 a = EE_ADDR(c->a);

		if (skip)
		{
			skip--;
			continue;
		}
		switch (c->kind)
		{
		case K_W8:
			put(a, c->b & 0xFF, 1, pc);
			break;
		case K_W16:
			put(a, c->b & 0xFFFF, 2, pc);
			break;
		case K_W32:
			put(a, c->b, 4, pc);
			break;
		case K_SER:
			if (i + 1 < ne_cht.codes)
			{
				u32 k, cnt = c->b >> 16, step = (c->b & 0xFFFF) * 4, v = CODES[i + 1].a, inc = CODES[i + 1].b;

				for (k = 0; k < cnt && a + k * step + 4 <= SCAN_HI; k++)
					put(a + k * step, v + k * inc, 4, pc);
			}
			i++;			/* its data pair */
			break;
		case K_C:
			ne_cht.conds++;
			if (rd32(a) != c->b)
				return;
			ne_cht.trues++;
			break;
		case K_T16:
		case K_T8:
			ne_cht.conds++;
			if (test(c))
			{
				if (!ne_cht.trues++)
				{
					ne_cht.first_true_pc = pc;
					ne_cht.first_true_eval = ne_cht.evals;
				}
			}
			else
				skip = c->n;
			break;
		default:
			break;			/* K_NOP, K_SERDATA reached by a skip that ended inside a 4-type */
		}
	}
}

/* ------------------------------------------------------------------ reporting (thread context / any) */

void ne_cht_report(void)
{
	u32 k;

	if (!ready)
		return;
	if (ne_cht.trues && !reported_true)
	{
		reported_true = 1;
		lr_log("cht: a test first held at eval %u (translating EE %08x)\n", ne_cht.first_true_eval,
			ne_cht.first_true_pc);
		lr_log_flush();
	}
	if (ne_cht.writes && !reported_write)
	{
		reported_write = 1;
		lr_log("cht: first write at eval %u (translating EE %08x); peek %08x %08x %08x %08x\n",
			ne_cht.first_write_eval, ne_cht.first_write_pc, ne_cht.peek[0], ne_cht.peek[1], ne_cht.peek[2],
			ne_cht.peek[3]);
		lr_log_flush();
	}
	if (ne_cht.scan_done && ne_cht.scan_next > SCAN_LO && !reported_scan)
	{
		reported_scan = 1;
		for (k = 0; k < NE_CHT_NEEDLES; k++)
			if (needle[k])
				lr_log("cht: scan [%s] %u hits: %08x %08x %08x %08x\n", needle[k], ne_cht.nhits[k], ne_cht.hit[k][0],
					ne_cht.hit[k][1], ne_cht.hit[k][2], ne_cht.hit[k][3]);
		lr_log_flush();
	}
}

int ne_cht_live(char *out, int n)
{
	if (!ready)
		return 0;
	return lr_fmt(out, n, "cht live: n %u e %u idle %u t %u/%u w %u pk %08x %08x %08x %08x scan %x/%u.%u.%u\n",
		ne_cht.codes, ne_cht.evals, ne_cht.idle, ne_cht.trues, ne_cht.conds, ne_cht.writes, ne_cht.peek[0], ne_cht.peek[1],
		ne_cht.peek[2], ne_cht.peek[3], ne_cht.scan_next, ne_cht.nhits[0], ne_cht.nhits[1], ne_cht.nhits[2]);
}
