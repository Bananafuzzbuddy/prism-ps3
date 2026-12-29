/* 0.98: src/fwguard.h (the XMB modules' reader of fw_row.bin) against the app's own writer (fwrow_core.c), on the PC.
 * The live XMB is a stand-in here: a list of (address, word) and a record of every address the checker read. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fwrow.h"

static u32 mem_a[FW_GUARD_MAX + 8], mem_w[FW_GUARD_MAX + 8], reads[4096];
static int mem_n, n_reads;

static u32 peek(u32 a)
{
	int i;

	if (n_reads < 4096)
		reads[n_reads] = a;
	n_reads++;
	for (i = 0; i < mem_n; i++)
		if (mem_a[i] == a)
			return mem_w[i];
	return 0xEEEEEEEEu;	/* not a word any row holds */
}

#define FWG_PEEK(a) peek(a)
#include "fwguard.h"

static int ok, bad;
#define CHECK(c, ...) do { if (c) ok++; else { bad++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void mem_from(const fw_row_t *r)
{
	int i;

	mem_n = r->n_guard;
	for (i = 0; i < mem_n; i++)
	{
		mem_a[i] = r->guard[i][0];
		mem_w[i] = r->guard[i][1];
	}
}

static void put32(unsigned char *p, u32 v) { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; }
static void fix(unsigned char *b, int n) { put32(b + n - 4, fw_crc32(b, (size_t)n - 4)); }	/* the app's CRC, not the module's */

/* one run of the checker on a private copy, so that a read past n is a read of 0xA5 and not of the next test's bytes */
static int run(const unsigned char *b, int n, u32 *at, u32 *count)
{
	static unsigned char buf[FWG_FILE_MAX + 64];

	memset(buf, 0xA5, sizeof buf);
	if (n > 0)
		memcpy(buf, b, (size_t)(n > (int)sizeof buf ? (int)sizeof buf : n));
	n_reads = 0;
	return fwg_check(buf, (u32)n, at, count);
}

int main(void)
{
	static unsigned char f[FW_ROW_FILE_MAX + 64], t[FW_ROW_FILE_MAX + 64];
	static fw_rowfile_t pf;
	u32 at, cnt;
	int i, j, k, n, r, g0;
	const fw_row_t *z = fw_row_at(0);

	CHECK(fw_row_count() >= 2, "rows %d", fw_row_count());
	CHECK(FWG_FILE_MAX == FW_ROW_FILE_MAX && FWG_GUARD_MAX == FW_GUARD_MAX && FWG_FORMAT == FW_ROW_FORMAT, "the two headers disagree on the format");
	CHECK(!memcmp(FW_ROW_MAGIC, "PRSMFWR1", 8), "magic");

	/* every row: its own file against its own XMB = go, and exactly its guard addresses were read, once each, in order */
	for (i = 0; i < fw_row_count(); i++)
	{
		const fw_row_t *row = fw_row_at(i);

		n = fw_row_file(row, f, (int)sizeof f);
		CHECK(n > 0, "row %d: no file", i);
		mem_from(row);
		r = run(f, n, &at, &cnt);
		CHECK(r == FWG_OK && cnt == row->n_guard && at == 0, "row %d: own file refused r=%d at=%u count=%u", i, r, at, cnt);
		CHECK(n_reads == row->n_guard, "row %d: %d reads for %d guards", i, n_reads, row->n_guard);
		for (k = 0; k < row->n_guard && k < n_reads; k++)
			if (reads[k] != row->guard[k][0])
				break;
		CHECK(k == row->n_guard, "row %d: read %d was not guard %d's address", i, k, k);
		for (k = 1; k < row->n_guard; k++)
			if (row->guard[k][0] <= row->guard[k - 1][0])
				break;
		CHECK(k >= row->n_guard, "row %d: the generated guards are not in rising order at %d (the modules would refuse this row)", i, k);
		CHECK(fw_row_parse(f, n, &pf) == 0 && pf.n_guard == row->n_guard, "row %d: the app's own parser disagrees", i);

		/* planted mismatch B: ONE live word wrong, every guard in turn: refused at that guard, nothing read after it */
		for (k = 0; k < row->n_guard; k++)
		{
			mem_w[k] ^= 1u << (k % 32);
			r = run(f, n, &at, &cnt);
			CHECK(r == FWG_GUARD && at == (u32)k, "row %d guard %d wrong: r=%d at=%u", i, k, r, at);
			CHECK(n_reads == k + 1 && reads[k] == row->guard[k][0], "row %d guard %d wrong: %d reads", i, k, n_reads);
			mem_w[k] ^= 1u << (k % 32);
		}
		/* a word missing from the XMB altogether (other code there) */
		k = row->n_guard / 2;
		mem_a[k] ^= 0x40000000u;
		r = run(f, n, &at, &cnt);
		CHECK(r == FWG_GUARD && at == (u32)k, "row %d guard %d absent: r=%d at=%u", i, k, r, at);
		mem_a[k] ^= 0x40000000u;

		/* planted mismatch A: this row's file on every OTHER row's XMB. The truth is worked out here, word by word. */
		for (j = 0; j < fw_row_count(); j++)
		{
			const fw_row_t *o = fw_row_at(j);
			int first = -1, a, b;

			for (a = 0; a < row->n_guard && first < 0; a++)
			{
				u32 live = 0xEEEEEEEEu;

				for (b = 0; b < o->n_guard; b++)
					if (o->guard[b][0] == row->guard[a][0])
						live = o->guard[b][1];
				if (live != row->guard[a][1])
					first = a;
			}
			mem_from(o);
			r = run(f, n, &at, &cnt);
			if (first < 0)
				CHECK(r == FWG_OK && n_reads == row->n_guard, "row %d file on row %d's XMB (same guard words): r=%d", i, j, r);
			else
				CHECK(r == FWG_GUARD && at == (u32)first && n_reads == first + 1, "row %d file on row %d's XMB: r=%d at=%u want at=%d, %d reads", i, j, r, at, first, n_reads);
		}
	}

	/* the file itself, row 0. Every refusal here must come with NO read of the XMB at all. */
	n = fw_row_file(z, f, (int)sizeof f);
	g0 = (int)FWG_HEAD + 4;
	mem_from(z);
#define REFUSED(want, what) do { r = run(t, k, &at, &cnt); CHECK(r == (want), "%s: r=%d, wanted %d", what, r, want); CHECK(n_reads == 0, "%s: %d reads of the XMB", what, n_reads); } while (0)
	memcpy(t, f, (size_t)n); k = n - 1; REFUSED(FWG_LENGTH, "one byte short");
	memcpy(t, f, (size_t)n); t[n] = 0; k = n + 1; REFUSED(FWG_LENGTH, "one byte long");
	k = 0; REFUSED(FWG_LENGTH, "empty file");
	k = (int)FWG_HEAD + 7; REFUSED(FWG_LENGTH, "shorter than a file with no guards");
	memset(t, 0, sizeof t); k = (int)FWG_FILE_MAX + 1; REFUSED(FWG_LENGTH, "longer than any file");
	k = (int)FWG_FILE_MAX + 4; REFUSED(FWG_LENGTH, "a full read buffer");
	for (i = 0; i < 8; i++)
	{
		memcpy(t, f, (size_t)n); t[i] ^= 0x20; k = n; REFUSED(FWG_MAGIC, "magic byte changed");
		fix(t, n); REFUSED(FWG_MAGIC, "magic byte changed, CRC made right");
	}
	memcpy(t, f, (size_t)n); put32(t + 8, 2); fix(t, n); k = n; REFUSED(FWG_VERSION, "format 2");
	memcpy(t, f, (size_t)n); put32(t + 8, 0); fix(t, n); k = n; REFUSED(FWG_VERSION, "format 0");
	memcpy(t, f, (size_t)n); put32(t + FWG_HEAD, z->n_guard + 1u); fix(t, n); k = n; REFUSED(FWG_LENGTH, "one guard more than the length holds");
	memcpy(t, f, (size_t)n); put32(t + FWG_HEAD, z->n_guard - 1u); fix(t, n); k = n; REFUSED(FWG_LENGTH, "one guard fewer than the length holds");
	memcpy(t, f, (size_t)n); put32(t + FWG_HEAD, 0x10000000u + z->n_guard); fix(t, n); k = n; REFUSED(FWG_LENGTH, "a guard count that wraps");
	memcpy(t, f, (size_t)n); put32(t + FWG_HEAD, 257); k = (int)FWG_HEAD + 4 + 257 * 8 + 4; REFUSED(FWG_LENGTH, "257 guards");
	/* any one bit of the file changed, CRC left alone: never a go, never a read */
	for (i = 0; i < n; i++)
	{
		memcpy(t, f, (size_t)n); t[i] ^= (unsigned char)(1u << (i % 8));
		r = run(t, n, &at, &cnt);
		if (r == FWG_OK || n_reads)
			break;
	}
	CHECK(i == n, "byte %d changed: r=%d, %d reads", i, r, n_reads);
	for (i = g0; i < n - 4; i++)	/* the guard table, CRC left alone: the CRC answer, not a later one */
	{
		memcpy(t, f, (size_t)n); t[i] ^= 0x80;
		if (run(t, n, &at, &cnt) != FWG_CRC)
			break;
	}
	CHECK(i == n - 4, "guard table byte %d changed: not refused by the CRC", i);
	memcpy(t, f, (size_t)n); t[n - 1] ^= 1; k = n; REFUSED(FWG_CRC, "CRC's last bit");
	memcpy(t, f, (size_t)n); t[20] ^= 1; k = n; REFUSED(FWG_CRC, "one bit of the sha256 field");
	/* no guards at all, CRC right */
	memcpy(t, f, (size_t)FWG_HEAD); put32(t + FWG_HEAD, 0); k = (int)FWG_HEAD + 8; fix(t, k); REFUSED(FWG_EMPTY, "no guards");
	/* guard addresses the module must never read, CRC right: refused at that guard before any read */
	{
		static const u32 out[] = { 0, 4, 0xFFFCu, 0x00800000u, 0x007FFFFDu, 0x007FFFFEu, 0x00800004u, 0x80000000u, 0xD0010000u, 0xFFFFFFFCu, 0x00010001u, 0x00010002u, 0x00370519u };
		static const int where[] = { 0, 1, 29, 58, 59 };
		unsigned a, w;

		for (a = 0; a < sizeof out / sizeof out[0]; a++)
			for (w = 0; w < sizeof where / sizeof where[0]; w++)
			{
				memcpy(t, f, (size_t)n); put32(t + g0 + where[w] * 8, out[a]); fix(t, n); k = n;
				r = run(t, k, &at, &cnt);
				CHECK(r == FWG_WINDOW && at == (u32)where[w], "address %08x at guard %d: r=%d at=%u", out[a], where[w], r, at);
				CHECK(n_reads == 0, "address %08x at guard %d: %d reads of the XMB", out[a], where[w], n_reads);
			}
		/* the two ends of the window are allowed addresses (then the word decides) */
		memcpy(t, f, (size_t)n); put32(t + g0, FWG_LO); fix(t, n);
		r = run(t, n, &at, &cnt);
		CHECK(r == FWG_GUARD && at == 0 && n_reads == 1 && reads[0] == FWG_LO, "lowest address: r=%d at=%u", r, at);
		memcpy(t, f, (size_t)n); put32(t + g0 + 59 * 8, FWG_HI - 4u); fix(t, n);
		r = run(t, n, &at, &cnt);
		CHECK(r == FWG_GUARD && at == 59 && n_reads == 60 && reads[59] == FWG_HI - 4u, "highest address: r=%d at=%u", r, at);
	}
	/* order: two neighbours swapped, the same address twice */
	for (i = 1; i < z->n_guard; i += 7)
	{
		memcpy(t, f, (size_t)n); memcpy(t + g0 + (i - 1) * 8, f + g0 + i * 8, 8); memcpy(t + g0 + i * 8, f + g0 + (i - 1) * 8, 8); fix(t, n); k = n;
		r = run(t, k, &at, &cnt);
		CHECK(r == FWG_ORDER && at == (u32)i && n_reads == 0, "guards %d and %d swapped: r=%d at=%u reads=%d", i - 1, i, r, at, n_reads);
		memcpy(t, f, (size_t)n); memcpy(t + g0 + i * 8, f + g0 + (i - 1) * 8, 8); fix(t, n);
		r = run(t, k, &at, &cnt);
		CHECK(r == FWG_ORDER && at == (u32)i && n_reads == 0, "guard %d twice: r=%d at=%u reads=%d", i - 1, r, at, n_reads);
	}
	/* the log words: fixed texts, no number in them */
	{
		static const char *const w[] = { "fwrow ok", "fwrow refused why=missing", "fwrow refused why=length", "fwrow refused why=magic", "fwrow refused why=version",
			"fwrow refused why=crc", "fwrow refused why=empty", "fwrow refused why=window", "fwrow refused why=order", "fwrow refused why=guard" };

		for (i = 0; i < 10; i++)
			CHECK(!strcmp(fwg_why(i), w[i]), "fwg_why(%d) = %s", i, fwg_why(i));
	}
	printf("fwguard: %d checks, %d failed\n", ok + bad, bad);
	return bad != 0;
}
