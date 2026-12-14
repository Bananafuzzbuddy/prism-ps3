/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sk_crypto.c: see sk_crypto.h. Written 2026-12-05 (a session). Not constant-time: it runs on the user's own console,
 * offline, once per install. The ECDSA nonce never depends on the RNG alone: k = HMAC-SHA256(d, digest || 32 random
 * bytes || i) widened and reduced into [1, n-1], so a weak RNG cannot repeat k for two different digests (the
 * failure that leaked this very key). */
#include <string.h>
#include <stdio.h>
#include "sk_crypto.h"
#include "bearssl.h"
#include "zlib.h"

#if defined(__PPU__)
#include <lv2/system.h>
static int platform_rng(uint8_t *out, size_t n)
{
	return sysGetRandomNumber(out, n) == 0 ? 0 : -1;
}
#else
static int platform_rng(uint8_t *out, size_t n)
{
	FILE *f = fopen("/dev/urandom", "rb");
	size_t got;
	if (!f)
		return -1;
	got = fread(out, 1, n, f);
	fclose(f);
	return got == n ? 0 : -1;
}
#endif

/* ---------------------------------------------------------------- 192-bit numbers, little-endian 32-bit limbs */
#define L SKC_LIMBS

static void bn_zero(uint32_t *a) { memset(a, 0, L * 4); }
static void bn_copy(uint32_t *r, const uint32_t *a) { memmove(r, a, L * 4); }
static void bn_one(uint32_t *a) { bn_zero(a); a[0] = 1; }

static int bn_is_zero(const uint32_t *a)
{
	uint32_t x = 0;
	int i;
	for (i = 0; i < L; i++)
		x |= a[i];
	return x == 0;
}

static int bn_cmp(const uint32_t *a, const uint32_t *b)
{
	int i;
	for (i = L - 1; i >= 0; i--)
		if (a[i] != b[i])
			return a[i] > b[i] ? 1 : -1;
	return 0;
}

static uint32_t bn_add(uint32_t *r, const uint32_t *a, const uint32_t *b)
{
	uint64_t c = 0;
	int i;
	for (i = 0; i < L; i++) {
		c += (uint64_t)a[i] + b[i];
		r[i] = (uint32_t)c;
		c >>= 32;
	}
	return (uint32_t)c;
}

static uint32_t bn_sub(uint32_t *r, const uint32_t *a, const uint32_t *b)
{
	uint64_t br = 0;
	int i;
	for (i = 0; i < L; i++) {
		uint64_t t = (uint64_t)a[i] - b[i] - br;
		r[i] = (uint32_t)t;
		br = (t >> 63) & 1;
	}
	return (uint32_t)br;
}

/* big-endian bytes (len <= 4 * limbs) into limbs */
static void be_in(uint32_t *r, int limbs, const uint8_t *b, int len)
{
	int i;
	memset(r, 0, limbs * 4);
	for (i = 0; i < len; i++) {
		int pos = len - 1 - i;
		r[pos / 4] |= (uint32_t)b[i] << (8 * (pos % 4));
	}
}

static void be_out(uint8_t *out, int len, const uint32_t *a)
{
	int i;
	for (i = 0; i < len; i++) {
		int pos = len - 1 - i;
		out[i] = pos / 4 < L ? (uint8_t)(a[pos / 4] >> (8 * (pos % 4))) : 0;
	}
}

static int bits(const uint32_t *x, int limbs)
{
	int i, j;
	for (i = limbs - 1; i >= 0; i--)
		if (x[i])
			for (j = 31; j >= 0; j--)
				if (x[i] >> j & 1)
					return i * 32 + j + 1;
	return 0;
}

/* r = x mod m, x has xl limbs, m < 2^191 (so the shifted accumulator never leaves L limbs) */
static void reduce(uint32_t *r, const uint32_t *x, int xl, const uint32_t *m)
{
	uint32_t acc[L];
	int i, k;
	bn_zero(acc);
	for (i = bits(x, xl) - 1; i >= 0; i--) {
		for (k = L - 1; k > 0; k--)
			acc[k] = acc[k] << 1 | acc[k - 1] >> 31;
		acc[0] = acc[0] << 1 | (x[i / 32] >> (i % 32) & 1);
		if (bn_cmp(acc, m) >= 0)
			bn_sub(acc, acc, m);
	}
	bn_copy(r, acc);
}

static void modadd(uint32_t *r, const uint32_t *a, const uint32_t *b, const uint32_t *m)
{
	uint32_t t[L];
	if (bn_add(t, a, b) || bn_cmp(t, m) >= 0)
		bn_sub(t, t, m);
	bn_copy(r, t);
}

static void modsub(uint32_t *r, const uint32_t *a, const uint32_t *b, const uint32_t *m)
{
	uint32_t t[L];
	if (bn_sub(t, a, b))
		bn_add(t, t, m);
	bn_copy(r, t);
}

static void modmul(uint32_t *r, const uint32_t *a, const uint32_t *b, const uint32_t *m)
{
	uint32_t prod[2 * L];
	int i, j;
	memset(prod, 0, sizeof prod);
	for (i = 0; i < L; i++) {
		uint64_t c = 0;
		for (j = 0; j < L; j++) {
			c += (uint64_t)a[i] * b[j] + prod[i + j];
			prod[i + j] = (uint32_t)c;
			c >>= 32;
		}
		prod[i + L] = (uint32_t)c;
	}
	reduce(r, prod, 2 * L, m);
}

/* m prime: a^(m-2) */
static void modinv(uint32_t *r, const uint32_t *a, const uint32_t *m)
{
	uint32_t e[L], two[L], acc[L], base[L];
	int i;
	bn_zero(two);
	two[0] = 2;
	bn_sub(e, m, two);
	bn_copy(base, a);
	bn_one(acc);
	for (i = bits(e, L) - 1; i >= 0; i--) {
		modmul(acc, acc, acc, m);
		if (e[i / 32] >> (i % 32) & 1)
			modmul(acc, acc, base, m);
	}
	bn_copy(r, acc);
}

/* ---------------------------------------------------------------- the curve, Jacobian coordinates, z = 0 = infinity */
struct jp {
	uint32_t x[L], y[L], z[L];
};

static void jp_double(const struct skc_ctx *c, struct jp *r, const struct jp *p)
{
	const uint32_t *P = c->p;
	uint32_t yy[L], s[L], m[L], t[L], x3[L], y3[L], z3[L];
	if (bn_is_zero(p->z) || bn_is_zero(p->y)) {
		bn_zero(r->x); bn_zero(r->y); bn_zero(r->z);
		return;
	}
	modmul(yy, p->y, p->y, P);		/* Y^2 */
	modmul(s, p->x, yy, P);			/* X Y^2 */
	modadd(s, s, s, P);
	modadd(s, s, s, P);			/* S = 4 X Y^2 */
	modmul(m, p->x, p->x, P);		/* X^2 */
	modadd(t, m, m, P);
	modadd(m, t, m, P);			/* 3 X^2 */
	modmul(t, p->z, p->z, P);		/* Z^2 */
	modmul(t, t, t, P);			/* Z^4 */
	modmul(t, t, c->a, P);			/* a Z^4 */
	modadd(m, m, t, P);			/* M */
	modmul(x3, m, m, P);
	modsub(x3, x3, s, P);
	modsub(x3, x3, s, P);			/* X3 = M^2 - 2S */
	modsub(t, s, x3, P);
	modmul(y3, m, t, P);			/* M (S - X3) */
	modmul(t, yy, yy, P);			/* Y^4 */
	modadd(t, t, t, P);
	modadd(t, t, t, P);
	modadd(t, t, t, P);			/* 8 Y^4 */
	modsub(y3, y3, t, P);
	modmul(z3, p->y, p->z, P);
	modadd(z3, z3, z3, P);			/* Z3 = 2 Y Z */
	bn_copy(r->x, x3); bn_copy(r->y, y3); bn_copy(r->z, z3);
}

static void jp_add(const struct skc_ctx *c, struct jp *r, const struct jp *p, const struct jp *q)
{
	const uint32_t *P = c->p;
	uint32_t z1z1[L], z2z2[L], u1[L], u2[L], s1[L], s2[L], h[L], rr[L], hh[L], hhh[L], v[L], t[L];
	struct jp o;
	if (bn_is_zero(p->z)) { *r = *q; return; }
	if (bn_is_zero(q->z)) { *r = *p; return; }
	modmul(z1z1, p->z, p->z, P);
	modmul(z2z2, q->z, q->z, P);
	modmul(u1, p->x, z2z2, P);
	modmul(u2, q->x, z1z1, P);
	modmul(s1, p->y, q->z, P);
	modmul(s1, s1, z2z2, P);
	modmul(s2, q->y, p->z, P);
	modmul(s2, s2, z1z1, P);
	if (bn_cmp(u1, u2) == 0) {
		if (bn_cmp(s1, s2) == 0) {
			jp_double(c, r, p);
		} else {
			bn_zero(r->x); bn_zero(r->y); bn_zero(r->z);
		}
		return;
	}
	modsub(h, u2, u1, P);
	modsub(rr, s2, s1, P);
	modmul(hh, h, h, P);
	modmul(hhh, h, hh, P);
	modmul(v, u1, hh, P);
	modmul(o.x, rr, rr, P);
	modsub(o.x, o.x, hhh, P);
	modsub(o.x, o.x, v, P);
	modsub(o.x, o.x, v, P);			/* X3 = R^2 - H^3 - 2 U1 H^2 */
	modsub(t, v, o.x, P);
	modmul(o.y, rr, t, P);
	modmul(t, s1, hhh, P);
	modsub(o.y, o.y, t, P);			/* Y3 = R (U1 H^2 - X3) - S1 H^3 */
	modmul(o.z, p->z, q->z, P);
	modmul(o.z, o.z, h, P);			/* Z3 = Z1 Z2 H */
	*r = o;
}

static void jp_mul(const struct skc_ctx *c, struct jp *r, const uint32_t *k, const uint32_t *x, const uint32_t *y)
{
	struct jp acc, base;
	int i;
	bn_zero(acc.x); bn_zero(acc.y); bn_zero(acc.z);
	bn_copy(base.x, x); bn_copy(base.y, y); bn_one(base.z);
	for (i = bits(k, L) - 1; i >= 0; i--) {
		jp_double(c, &acc, &acc);
		if (k[i / 32] >> (i % 32) & 1)
			jp_add(c, &acc, &acc, &base);
	}
	*r = acc;
}

static int jp_affine(const struct skc_ctx *c, uint32_t *x, uint32_t *y, const struct jp *p)
{
	uint32_t zi[L], zi2[L];
	if (bn_is_zero(p->z))
		return -1;
	modinv(zi, p->z, c->p);
	modmul(zi2, zi, zi, c->p);
	modmul(x, p->x, zi2, c->p);
	modmul(zi2, zi2, zi, c->p);
	modmul(y, p->y, zi2, c->p);
	return 0;
}

static int on_curve(const struct skc_ctx *c, const uint32_t *x, const uint32_t *y)
{
	uint32_t l[L], r[L], t[L];
	if (bn_cmp(x, c->p) >= 0 || bn_cmp(y, c->p) >= 0)
		return 0;
	modmul(l, y, y, c->p);
	modmul(r, x, x, c->p);
	modmul(r, r, x, c->p);
	modmul(t, c->a, x, c->p);
	modadd(r, r, t, c->p);
	modadd(r, r, c->b, c->p);
	return bn_cmp(l, r) == 0;
}

int skc_set_curve(struct skc_ctx *c, const uint8_t rec[121])
{
	struct jp t;
	c->have_curve = 0;
	be_in(c->p, L, rec, 20);
	be_in(c->a, L, rec + 20, 20);
	be_in(c->b, L, rec + 40, 20);
	be_in(c->n, L, rec + 60, 21);
	be_in(c->gx, L, rec + 81, 20);
	be_in(c->gy, L, rec + 101, 20);
	if (!(c->p[0] & 1) || bits(c->p, L) < 150 || bits(c->n, L) < 150 || !(c->n[0] & 1))
		return -1;
	if (bn_cmp(c->a, c->p) >= 0 || bn_cmp(c->b, c->p) >= 0 || !on_curve(c, c->gx, c->gy))
		return -2;
	jp_mul(c, &t, c->n, c->gx, c->gy);	/* n G must be the point at infinity */
	if (!bn_is_zero(t.z))
		return -3;
	c->have_curve = 1;
	return 0;
}

int skc_set_priv(struct skc_ctx *c, const uint8_t d[21])
{
	struct jp q;
	c->have_priv = 0;
	if (!c->have_curve)
		return -1;
	be_in(c->d, L, d, 21);
	if (bn_is_zero(c->d) || bn_cmp(c->d, c->n) >= 0)
		return -2;
	jp_mul(c, &q, c->d, c->gx, c->gy);
	if (jp_affine(c, c->qx, c->qy, &q) || !on_curve(c, c->qx, c->qy))
		return -3;
	c->have_priv = 1;
	return 0;
}

void skc_get_pub(const struct skc_ctx *c, uint8_t q[40])
{
	be_out(q, 20, c->qx);
	be_out(q + 20, 20, c->qy);
}

static void digest_mod_n(const struct skc_ctx *c, uint32_t *e, const uint8_t digest[20])
{
	uint32_t w[L];
	be_in(w, L, digest, 20);
	reduce(e, w, L, c->n);
}

int skc_ecdsa_sign(struct skc_ctx *c, const uint8_t digest[20], uint8_t sig[42])
{
	uint32_t e[L], k[L], r[L], s[L], t[L], ki[L], nm1[L], one[L], kw[2 * L];
	uint8_t dbytes[21], rnd[32], h[64], msg[20 + 32 + 1];
	br_hmac_key_context kc;
	br_hmac_context hc;
	struct jp R;
	uint32_t x[L], y[L];
	int (*rng)(uint8_t *, size_t) = c->rng ? c->rng : platform_rng;
	int tries, ret = -1;
	if (!c->have_curve || !c->have_priv)
		return -1;
	digest_mod_n(c, e, digest);
	be_out(dbytes, 21, c->d);
	bn_one(one);
	bn_sub(nm1, c->n, one);
	br_hmac_key_init(&kc, &br_sha256_vtable, dbytes, sizeof dbytes);
	for (tries = 0; tries < 16; tries++) {
		if (rng(rnd, sizeof rnd))
			break;
		memcpy(msg, digest, 20);
		memcpy(msg + 20, rnd, 32);
		msg[52] = (uint8_t)(2 * tries);
		br_hmac_init(&hc, &kc, 0);
		br_hmac_update(&hc, msg, sizeof msg);
		br_hmac_out(&hc, h);
		msg[52] = (uint8_t)(2 * tries + 1);
		br_hmac_init(&hc, &kc, 0);
		br_hmac_update(&hc, msg, sizeof msg);
		br_hmac_out(&hc, h + 32);
		be_in(kw, 2 * L, h, 48);		/* 384 bits, reduced into [0, n-2], plus 1 */
		reduce(k, kw, 2 * L, nm1);
		bn_add(k, k, one);
		jp_mul(c, &R, k, c->gx, c->gy);
		if (jp_affine(c, x, y, &R))
			continue;
		reduce(r, x, L, c->n);
		if (bn_is_zero(r))
			continue;
		modinv(ki, k, c->n);
		modmul(t, r, c->d, c->n);
		modadd(t, t, e, c->n);
		modmul(s, ki, t, c->n);
		if (bn_is_zero(s))
			continue;
		be_out(sig, 21, r);
		be_out(sig + 21, 21, s);
		ret = 0;
		break;
	}
	memset(k, 0, sizeof k);
	memset(ki, 0, sizeof ki);
	memset(kw, 0, sizeof kw);
	memset(h, 0, sizeof h);
	memset(dbytes, 0, sizeof dbytes);
	memset(&kc, 0, sizeof kc);
	memset(&hc, 0, sizeof hc);
	return ret;
}

int skc_ecdsa_verify(struct skc_ctx *c, const uint8_t digest[20], const uint8_t sig[42])
{
	uint32_t e[L], r[L], s[L], w[L], u1[L], u2[L], x[L], y[L], v[L];
	struct jp a, b, sum;
	if (!c->have_curve || !c->have_priv)
		return -1;
	be_in(r, L, sig, 21);
	be_in(s, L, sig + 21, 21);
	if (bn_is_zero(r) || bn_is_zero(s) || bn_cmp(r, c->n) >= 0 || bn_cmp(s, c->n) >= 0)
		return -1;
	digest_mod_n(c, e, digest);
	modinv(w, s, c->n);
	modmul(u1, e, w, c->n);
	modmul(u2, r, w, c->n);
	jp_mul(c, &a, u1, c->gx, c->gy);
	jp_mul(c, &b, u2, c->qx, c->qy);
	jp_add(c, &sum, &a, &b);
	if (jp_affine(c, x, y, &sum))
		return -1;
	reduce(v, x, L, c->n);
	return bn_cmp(v, r) == 0 ? 0 : -1;
}

/* ---------------------------------------------------------------- selfkit callbacks */
static void aes_block(const br_aes_ct_cbcenc_keys *k, const uint8_t in[16], uint8_t out[16])
{
	uint8_t iv[16] = { 0 };
	memcpy(out, in, 16);
	br_aes_ct_cbcenc_run(k, iv, out, 16);	/* one block of CBC with a zero IV = ECB */
}

static int cb_cipher(void *ctx, enum sk_cipher mode, const uint8_t *key, const uint8_t *iv, uint8_t *data, size_t n)
{
	uint8_t v[16];
	(void)ctx;
	memcpy(v, iv, 16);
	if (mode == SK_CBC_DECRYPT || mode == SK_CBC_ENCRYPT) {
		if (n % 16)
			return -1;
		if (mode == SK_CBC_DECRYPT) {
			br_aes_ct_cbcdec_keys k;
			br_aes_ct_cbcdec_init(&k, key, 32);
			br_aes_ct_cbcdec_run(&k, v, data, n);
			memset(&k, 0, sizeof k);
		} else {
			br_aes_ct_cbcenc_keys k;
			br_aes_ct_cbcenc_init(&k, key, 32);
			br_aes_ct_cbcenc_run(&k, v, data, n);
			memset(&k, 0, sizeof k);
		}
		return 0;
	}
	if (mode == SK_CTR) {
		br_aes_ct_cbcenc_keys k;
		uint8_t ks[16];
		size_t off, i;
		int j;
		br_aes_ct_cbcenc_init(&k, key, 16);
		for (off = 0; off < n; off += 16) {
			aes_block(&k, v, ks);
			for (i = 0; i < 16 && off + i < n; i++)
				data[off + i] ^= ks[i];
			for (j = 15; j >= 0; j--)	/* the whole 128-bit counter, big-endian, as OpenSSL / scetool */
				if (++v[j])
					break;
		}
		memset(&k, 0, sizeof k);
		memset(ks, 0, sizeof ks);
		return 0;
	}
	return -1;
}

static int cb_sha1(void *ctx, const uint8_t *p, size_t n, uint8_t *out)
{
	br_sha1_context h;
	(void)ctx;
	br_sha1_init(&h);
	br_sha1_update(&h, p, n);
	br_sha1_out(&h, out);
	return 0;
}

static int cb_sha256(void *ctx, const uint8_t *p, size_t n, uint8_t *out)
{
	br_sha256_context h;
	(void)ctx;
	br_sha256_init(&h);
	br_sha256_update(&h, p, n);
	br_sha256_out(&h, out);
	return 0;
}

static int cb_hmac_sha1(void *ctx, const uint8_t *key, const uint8_t *p, size_t n, uint8_t *out)
{
	br_hmac_key_context kc;
	br_hmac_context hc;
	(void)ctx;
	br_hmac_key_init(&kc, &br_sha1_vtable, key, 64);
	br_hmac_init(&hc, &kc, 0);
	br_hmac_update(&hc, p, n);
	br_hmac_out(&hc, out);
	memset(&kc, 0, sizeof kc);
	memset(&hc, 0, sizeof hc);
	return 0;
}

static int cb_inflate(void *ctx, const uint8_t *in, size_t n, uint8_t *out, size_t outn)
{
	z_stream z;
	int r;
	(void)ctx;
	memset(&z, 0, sizeof z);
	if (inflateInit(&z) != Z_OK)
		return -1;
	z.next_in = (Bytef *)in;
	z.avail_in = (uInt)n;
	z.next_out = out;
	z.avail_out = (uInt)outn;
	r = inflate(&z, Z_FINISH);
	inflateEnd(&z);
	return r == Z_STREAM_END && z.avail_in == 0 && z.total_out == outn ? 0 : -1;
}

static int cb_deflate(void *ctx, const uint8_t *in, size_t n, uint8_t *out, size_t outn, size_t *got)
{
	uLongf dl = (uLongf)outn;
	int r;
	(void)ctx;
	r = compress2(out, &dl, in, (uLong)n, Z_DEFAULT_COMPRESSION);
	if (r == Z_BUF_ERROR)
		return 1;
	if (r != Z_OK)
		return -1;
	*got = (size_t)dl;
	return 0;
}

static int cb_random(void *ctx, uint8_t *out, size_t n)
{
	struct skc_ctx *c = ctx;
	return (c && c->rng ? c->rng : platform_rng)(out, n);
}

static int cb_sign(void *ctx, const uint8_t *digest, uint8_t *out)
{
	return skc_ecdsa_sign(ctx, digest, out);
}

static int cb_verify(void *ctx, const uint8_t *digest, const uint8_t *in)
{
	return skc_ecdsa_verify(ctx, digest, in);
}

void skc_provider(struct sk_crypto *out, struct skc_ctx *ctx)
{
	memset(out, 0, sizeof *out);
	out->ctx = ctx;
	out->cipher = cb_cipher;
	out->sha1 = cb_sha1;
	out->sha256 = cb_sha256;
	out->hmac_sha1 = cb_hmac_sha1;
	out->inflate = cb_inflate;
	out->deflate = cb_deflate;
	out->random = cb_random;
	out->sign = cb_sign;
	out->verify = cb_verify;
}

/* ---------------------------------------------------------------- the user's scetool files */
static int hexval(int ch)
{
	if (ch >= '0' && ch <= '9') return ch - '0';
	if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
	if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
	return -1;
}

/* exactly 2 * n hex digits */
static int hexbytes(const char *s, size_t len, uint8_t *out, size_t n)
{
	size_t i;
	if (len != 2 * n)
		return -1;
	for (i = 0; i < n; i++) {
		int hi = hexval(s[2 * i]), lo = hexval(s[2 * i + 1]);
		if (hi < 0 || lo < 0)
			return -1;
		out[i] = (uint8_t)(hi << 4 | lo);
	}
	return 0;
}

static void why_set(char *why, int whyn, const char *msg)
{
	if (why && whyn > 0) {
		strncpy(why, msg, whyn - 1);
		why[whyn - 1] = 0;
	}
}

struct kv {
	const char *v;
	size_t vl;
};

int skc_load(const char *keys, size_t kl, const uint8_t *curves, size_t cl, struct sk_keys *out,
	     struct skc_ctx *c, char *why, int whyn)
{
	size_t pos = 0;
	int found = 0;
	uint8_t d[21], rec[121];
	memset(c, 0, sizeof *c);
	memset(out, 0, sizeof *out);
	while (pos < kl && !found) {
		/* the next line */
		size_t end = pos, ll;
		const char *line = keys + pos;
		while (end < kl && keys[end] != '\n')
			end++;
		ll = end - pos;
		if (ll && line[ll - 1] == '\r')
			ll--;
		pos = end + 1;
		if (ll == 8 && !memcmp(line, "[lv2ldr]", 8)) {
			struct kv type = { 0 }, rev = { 0 }, ver = { 0 }, st = { 0 }, erk = { 0 }, riv = { 0 }, priv = { 0 }, ct = { 0 };
			size_t p2 = pos;
			while (p2 < kl) {
				size_t e2 = p2, l2, eq;
				const char *ln = keys + p2;
				while (e2 < kl && keys[e2] != '\n')
					e2++;
				l2 = e2 - p2;
				if (l2 && ln[l2 - 1] == '\r')
					l2--;
				if (l2 && ln[0] == '[')
					break;
				p2 = e2 + 1;
				for (eq = 0; eq < l2 && ln[eq] != '='; eq++)
					;
				if (eq >= l2)
					continue;
#define TAKE(name, slot) if (eq == sizeof name - 1 && !memcmp(ln, name, eq)) { slot.v = ln + eq + 1; slot.vl = l2 - eq - 1; }
				TAKE("type", type)
				TAKE("revision", rev)
				TAKE("version", ver)
				TAKE("self_type", st)
				TAKE("erk", erk)
				TAKE("riv", riv)
				TAKE("priv", priv)
				TAKE("ctype", ct)
#undef TAKE
			}
			if (type.vl == 4 && !memcmp(type.v, "SELF", 4) && rev.vl == 4 && !memcmp(rev.v, "0000", 4) &&
			    ver.vl == 16 && !memcmp(ver.v, "0004002100000000", 16) && st.vl == 3 && !memcmp(st.v, "LV2", 3)) {
				unsigned long ctype = 0;
				size_t i;
				if (hexbytes(erk.v, erk.vl, out->erk, 32) || hexbytes(riv.v, riv.vl, out->riv, 16) ||
				    (priv.vl == 40 ? (d[0] = 0, hexbytes(priv.v, 40, d + 1, 20)) : hexbytes(priv.v, priv.vl, d, 21)) ||
				    !ct.vl || ct.vl > 4) {	/* priv: 42 hex digits, or 40 (left zero byte), as other keys files carry it */
					why_set(why, whyn, "the [lv2ldr] 4.21 entry in keys is damaged (erk, riv, priv or ctype)");
					goto fail;
				}
				for (i = 0; i < ct.vl; i++) {
					int h = hexval(ct.v[i]);
					if (h < 0) {
						why_set(why, whyn, "the [lv2ldr] 4.21 entry's ctype is not hex");
						goto fail;
					}
					ctype = ctype * 16 + (unsigned long)h;
				}
				if ((ctype + 1) * 121 > cl) {
					why_set(why, whyn, "ldr_curves is too short for this entry's ctype");
					goto fail;
				}
				for (i = 0; i < 121; i++)
					rec[i] = curves[ctype * 121 + i] ^ 0xFF;
				found = 1;
			}
			pos = p2;
		}
	}
	if (!found) {
		why_set(why, whyn, "keys has no [lv2ldr] SELF revision 0000 version 0004002100000000 LV2 entry");
		goto fail;
	}
	if (skc_set_curve(c, rec)) {
		why_set(why, whyn, "the curve from ldr_curves is not a valid curve (wrong ldr_curves file?)");
		goto fail;
	}
	if (skc_set_priv(c, d)) {
		why_set(why, whyn, "the [lv2ldr] priv is not a valid key on its curve");
		goto fail;
	}
	memset(d, 0, sizeof d);
	memset(rec, 0, sizeof rec);
	return 0;
fail:
	memset(d, 0, sizeof d);
	memset(rec, 0, sizeof rec);
	skc_wipe(c, out);
	return -1;
}

void skc_wipe(struct skc_ctx *c, struct sk_keys *keys)
{
	if (c)
		memset(c, 0, sizeof *c);
	if (keys)
		memset(keys, 0, sizeof *keys);
}

/* ---------------------------------------------------------------- self-test */
int skc_selftest(struct skc_ctx *c)
{
	/* FIPS-197 C.3 (AES-256) as one CBC block with a zero IV, SHA-1("abc"), SHA-256("abc") */
	static const uint8_t k256[32] = { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31 };
	static const uint8_t pt[16] = { 0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff };
	static const uint8_t ct256[16] = { 0x8e,0xa2,0xb7,0xca,0x51,0x67,0x45,0xbf,0xea,0xfc,0x49,0x90,0x4b,0x49,0x60,0x89 };
	static const uint8_t sha1abc[20] = { 0xa9,0x99,0x3e,0x36,0x47,0x06,0x81,0x6a,0xba,0x3e,0x25,0x71,0x78,0x50,0xc2,0x6c,
					     0x9c,0xd0,0xd8,0x9d };
	static const uint8_t sha256abc[32] = { 0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
					       0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad };
	uint8_t iv[16] = { 0 }, buf[64], out[64], h[32], sig[42];
	size_t got;
	memcpy(buf, pt, 16);
	if (cb_cipher(NULL, SK_CBC_ENCRYPT, k256, iv, buf, 16) || memcmp(buf, ct256, 16))
		return 1;
	if (cb_cipher(NULL, SK_CBC_DECRYPT, k256, iv, buf, 16) || memcmp(buf, pt, 16))
		return 2;
	cb_sha1(NULL, (const uint8_t *)"abc", 3, h);
	if (memcmp(h, sha1abc, 20))
		return 3;
	cb_sha256(NULL, (const uint8_t *)"abc", 3, h);
	if (memcmp(h, sha256abc, 32))
		return 4;
	memset(buf, 'P', sizeof buf);
	if (cb_deflate(NULL, buf, sizeof buf, out, sizeof out, &got) || cb_inflate(NULL, out, got, h, 32) == 0)
		return 5;	/* inflate must refuse a wrong output size */
	{
		uint8_t back[64];
		if (cb_inflate(NULL, out, got, back, sizeof back) || memcmp(back, buf, sizeof back))
			return 6;
	}
	if (c && c->have_curve && c->have_priv) {
		memset(h, 0x5a, 20);
		if (skc_ecdsa_sign(c, h, sig) || skc_ecdsa_verify(c, h, sig))
			return 7;
		h[0] ^= 1;
		if (skc_ecdsa_verify(c, h, sig) == 0)
			return 8;
	}
	return 0;
}
