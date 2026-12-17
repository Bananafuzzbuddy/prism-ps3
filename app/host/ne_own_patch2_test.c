/* NEPATCH2 (the copy table) in src/ne_own.c, on the PC. Includes the .c to reach apply(). Run by ne_own_patch2.sh.
 * args: [stock.elf ne64dns_v2.nepatch [keys ldr_curves stock.self other.self]]. Verdicts only: never a key byte or a Sony byte. */
#include "ne_own.c"
#include <stdio.h>
#include <stdlib.h>

static int checks, fails;
static void ok(const char *w, int g) { checks++; if (!g) fails++; printf("%s %s\n", g ? "PASS" : "FAIL", w); }
static void w32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static uint8_t *rd(const char *p, size_t *n)
{
	FILE *f = fopen(p, "rb"); long z; uint8_t *b;
	if (!f) { printf("BROKEN no %s\n", p); exit(2); }
	fseek(f, 0, SEEK_END); z = ftell(f); rewind(f);
	b = malloc((size_t)z + 1); *n = fread(b, 1, (size_t)z, f); b[*n] = 0; fclose(f);
	return b;
}
/* an exact-size heap copy, so that ASan sees a read one byte past the end */
static int chk(const uint8_t *p, size_t n)
{
	uint8_t *q = malloc(n ? n : 1); int r;
	memcpy(q, p, n); r = ne_own_patch_check(q, n, NULL, NULL, NULL); free(q);
	return r;
}
/* ELF of 64 bytes, 1 record: 4 bytes at 0; nc copies 40 <- 16, 8 bytes (the next ones 8 further) */
static size_t mk(uint8_t *p, int nc)
{
	int i; size_t at;
	memset(p, 0, 512); memcpy(p, "NEPATCH2", 8); w32(p + 48, 64); w32(p + 52, 1);
	p[61] = 4; memcpy(p + 62, "\1\2\3\4", 4); at = 66; w32(p + at, (uint32_t)nc);
	for (i = 0; i < nc; i++) { w32(p + at + 4 + 12 * i, 40 + 8 * (uint32_t)i); w32(p + at + 8 + 12 * i, 16); w32(p + at + 12 + 12 * i, 8); }
	return at + 4 + 12 * (size_t)nc;
}
static int bad(uint32_t to, uint32_t from, uint32_t len)
{
	uint8_t p[512]; size_t n = mk(p, 1);
	w32(p + 70, to); w32(p + 74, from); w32(p + 78, len);
	return chk(p, n) == -1;
}

int main(int c, char **v)
{
	uint8_t p[512], e[64], s0[64]; size_t n; int i, r; uint32_t k, x = 1;

	n = mk(p, 1);
	for (i = 0; i < 64; i++) e[i] = s0[i] = (uint8_t)(i + 100);
	ok("a good NEPATCH2", chk(p, n) == 0);
	apply(e, p);
	ok("the record is written, the 8 bytes are copied, nothing else changes", !memcmp(e, "\1\2\3\4", 4) && !memcmp(e + 4, s0 + 4, 36) && !memcmp(e + 40, s0 + 16, 8) && !memcmp(e + 48, s0 + 48, 16));
	n = mk(p, 2); ok("two copies", chk(p, n) == 0);
	memcpy(e, s0, 64); apply(e, p); ok("both of them are made", !memcmp(e + 40, s0 + 16, 8) && !memcmp(e + 48, s0 + 16, 8) && !memcmp(e + 56, s0 + 56, 8));
	n = mk(p, 1); memcpy(p, "NEPATCH1", 8); ok("NEPATCH1 with a table behind it is refused", chk(p, n) == -1); ok("NEPATCH1 without one is good", chk(p, 66) == 0);
	for (i = 0; i < 64; i++) e[i] = s0[i];
	apply(e, p); ok("NEPATCH1 copies nothing", !memcmp(e + 4, s0 + 4, 60));
	n = mk(p, 1); p[7] = '3'; ok("NEPATCH3 is refused", chk(p, n) == -1);
	n = mk(p, 1); for (r = 0, i = 0; i < (int)n; i++) r |= !chk(p, (size_t)i); ok("every shorter file is refused", !r);
	p[n] = 0; ok("one byte more is refused", chk(p, n + 1) == -1);
	mk(p, 0); ok("an empty table is refused", chk(p, 70) == -1);
	n = mk(p, 16); for (i = 0; i < 16; i++) { w32(p + 70 + 12 * i, 40); } ok("16 copies are allowed", chk(p, n) == 0);
	n = mk(p, 17); for (i = 0; i < 17; i++) { w32(p + 70 + 12 * i, 40); } ok("17 are not", chk(p, n) == -1);
	n = mk(p, 1); w32(p + 66, 0x15555557); ok("a count that wraps 32 bits is refused", chk(p, n) == -1);
	ok("length 0", bad(40, 16, 0)); ok("to: one past the end", bad(57, 16, 8)); ok("to: the last place is good", !bad(56, 16, 8));
	ok("from: one past the end", bad(40, 57, 8)); ok("from: the last place is good", !bad(40, 56, 8));
	ok("to / from / length of 4 GB", bad(0xFFFFFFF8, 16, 8) && bad(40, 0xFFFFFFF8, 8) && bad(40, 16, 0xFFFFFFFF));
	ok("from inside a record: refused", bad(40, 3, 8) && bad(40, 0, 2)); ok("from right behind the record: good", !bad(40, 4, 8));
	ok("from inside its own target: refused", bad(16, 16, 8) && bad(20, 16, 8) && bad(12, 16, 8)); ok("side by side: good", !bad(24, 16, 8) && !bad(8, 16, 8));
	n = mk(p, 2); w32(p + 86, 44); ok("from inside another copy's target: refused", chk(p, n) == -1);
	{	/* length limit, in a big enough ELF */
		n = mk(p, 1); w32(p + 48, 0x10000); w32(p + 70, 0x8000); w32(p + 78, 4096); r = chk(p, n); w32(p + 78, 4097); ok("4096 bytes at most", r == 0 && chk(p, n) == -1);
	}
	for (r = 0, k = 0; k < 3000000; k++)
	{	/* random damage: whatever is accepted must stay inside the ELF (ASan) */
		uint8_t *h; uint32_t es; int m;
		n = mk(p, 1 + (int)(k % 3)); for (m = 0; m < 1 + (int)(k % 4); m++) { x = x * 1103515245u + 12345; p[48 + (x >> 16) % (n - 48)] = (uint8_t)((x >> 8) & (k & 1 ? 255 : 63)); }
		if (ne_own_patch_check(p, n, NULL, NULL, &es) || es > 4096) continue;
		h = calloc(1, es ? es : 1); apply(h, p); free(h); r++;
	}
	printf("     fuzz: %d of 3000000 damaged patches accepted and applied inside the ELF\n", r); ok("fuzz reached apply()", r > 1000);
	if (c > 2)
	{
		size_t en, pn; uint8_t *el = rd(v[1], &en), *pa = rd(v[2], &pn), b[20], t[20], d[20], *q; uint32_t sz; char hx[41]; struct sk_crypto cr; struct skc_ctx *cx = calloc(1, sizeof *cx);
		skc_provider(&cr, cx);
		ok("the real patch checks", !ne_own_patch_check(pa, pn, b, t, &sz) && sz == en); cr.sha1(cr.ctx, el, en, d); ok("its base is the stock ELF", !memcmp(b, d, 20));
		q = malloc(en); memcpy(q, el, en); apply(q, pa); cr.sha1(cr.ctx, q, en, d); ok("applied = its target", !memcmp(t, d, 20)); ne_own_patch_target_hex(pa, pn, hx); ok("the target is b3b6ee8c", !strncmp(hx, "b3b6ee8c", 8));
		memcpy(q, el, en); q[0x88a1b0] ^= 1; cr.sha1(cr.ctx, q, en, d); ok("bytes not there (1 bit off): another base sha1, so refused before anything is written", memcmp(b, d, 20) != 0);
		if (c > 6)
		{
			size_t kn, cn, sn, on, xn; char msg[300]; uint8_t *out = NULL, *ke = rd(v[3], &kn), *cu = rd(v[4], &cn), *s = rd(v[5], &sn), *o2 = rd(v[6], &xn);
#define GO(S, N) (r = ne_own_prepare(S, N, (char *)ke, kn, cu, cn, pa, pn, &out, &on, msg, sizeof msg), printf("     rc %d: %s\n", r, msg), r)
			ok("the console's stock file: patched, signed and verified", GO(s, sn) == NEO_OK && out && on); free(out); out = NULL;
			ok("another netemu: refused, no output", GO(o2, xn) == NEO_BASE && !out);
			s[sn - 100] ^= 1; ok("a damaged stock file: refused, no output", GO(s, sn) != NEO_OK && !out); s[sn - 100] ^= 1;
			w32(pa + pn - 8, 0x88a1b4); ok("the table points 4 bytes off: wrong result, refused, no output", GO(s, sn) == NEO_TARGET && !out); w32(pa + pn - 8, 0x88a1b0);
			w32(pa + pn - 8, (uint32_t)en); ok("the table points past the end: refused as damaged", GO(s, sn) == NEO_PATCH && !out); w32(pa + pn - 8, 0x88a1b0);
			ok("and the good one again", GO(s, sn) == NEO_OK); free(out);
		}
	}
	printf("ne_own_patch2: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
