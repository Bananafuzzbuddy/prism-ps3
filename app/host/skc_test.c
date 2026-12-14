/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Host test of src/sk_crypto.c against OpenSSL (2026-12-05, a session). Runtime keys and the standard secp160r1 /
 * secp160k1 curves only: no real key file is ever read. Prints verdicts and counts, never key bytes.
 * Build + run: host/skc_test.sh (WSL PSBBN). */
#include <stdio.h>
#include <string.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/ec.h>
#include <openssl/ecdsa.h>
#include <openssl/bn.h>
#include <openssl/obj_mac.h>
#include <openssl/rand.h>
#include "sk_crypto.h"

static int pass, fail;
static void ok(const char *what, int cond)
{
	if (cond)
		pass++;
	else {
		fail++;
		printf("FAIL %s\n", what);
	}
}

static int ossl_cipher(const EVP_CIPHER *alg, int enc, const uint8_t *key, const uint8_t *iv, uint8_t *data, int n)
{
	EVP_CIPHER_CTX *x = EVP_CIPHER_CTX_new();
	int l1 = 0, l2 = 0, okk;
	uint8_t out[512];
	okk = EVP_CipherInit_ex(x, alg, NULL, key, iv, enc) && EVP_CIPHER_CTX_set_padding(x, 0) &&
	      EVP_CipherUpdate(x, out, &l1, data, n) && EVP_CipherFinal_ex(x, out + l1, &l2);
	EVP_CIPHER_CTX_free(x);
	if (okk)
		memcpy(data, out, n);
	return okk && l1 + l2 == n ? 0 : -1;
}

static void bn_be(const BIGNUM *b, uint8_t *out, int len)
{
	BN_bn2binpad(b, out, len);
}

/* the 121-byte loader curve record (plain) from an OpenSSL named curve */
static void record_of(EC_GROUP *g, uint8_t rec[121])
{
	BIGNUM *p = BN_new(), *a = BN_new(), *b = BN_new(), *x = BN_new(), *y = BN_new();
	BN_CTX *bc = BN_CTX_new();
	EC_GROUP_get_curve(g, p, a, b, bc);
	EC_POINT_get_affine_coordinates(g, EC_GROUP_get0_generator(g), x, y, bc);
	bn_be(p, rec, 20);
	bn_be(a, rec + 20, 20);
	bn_be(b, rec + 40, 20);
	bn_be(EC_GROUP_get0_order(g), rec + 60, 21);
	bn_be(x, rec + 81, 20);
	bn_be(y, rec + 101, 20);
	BN_free(p); BN_free(a); BN_free(b); BN_free(x); BN_free(y); BN_CTX_free(bc);
}

static void curve_rounds(int nid, const char *name)
{
	EC_GROUP *g = EC_GROUP_new_by_curve_name(nid);
	BN_CTX *bc = BN_CTX_new();
	uint8_t rec[121], d[21], q[40], q2[40], dig[20], sig[42];
	struct skc_ctx c;
	char what[96];
	int round;
	record_of(g, rec);
	memset(&c, 0, sizeof c);
	snprintf(what, sizeof what, "%s: the curve record is accepted", name);
	ok(what, skc_set_curve(&c, rec) == 0);
	for (round = 0; round < 12; round++) {
		BIGNUM *bd = BN_new(), *x = BN_new(), *y = BN_new(), *r, *s;
		EC_POINT *Q = EC_POINT_new(g);
		EC_KEY *k = EC_KEY_new();
		ECDSA_SIG *es;
		BN_rand_range(bd, EC_GROUP_get0_order(g));
		if (BN_is_zero(bd))
			BN_one(bd);
		bn_be(bd, d, 21);
		snprintf(what, sizeof what, "%s round %d: the key is accepted", name, round);
		ok(what, skc_set_priv(&c, d) == 0);
		EC_POINT_mul(g, Q, bd, NULL, NULL, bc);
		EC_POINT_get_affine_coordinates(g, Q, x, y, bc);
		bn_be(x, q2, 20);
		bn_be(y, q2 + 20, 20);
		skc_get_pub(&c, q);
		snprintf(what, sizeof what, "%s round %d: Q = d G matches OpenSSL", name, round);
		ok(what, !memcmp(q, q2, 40));
		EC_KEY_set_group(k, g);
		EC_KEY_set_private_key(k, bd);
		EC_KEY_set_public_key(k, Q);
		RAND_bytes(dig, 20);
		/* ours signs, OpenSSL verifies */
		snprintf(what, sizeof what, "%s round %d: sign", name, round);
		ok(what, skc_ecdsa_sign(&c, dig, sig) == 0);
		r = BN_bin2bn(sig, 21, NULL);
		s = BN_bin2bn(sig + 21, 21, NULL);
		es = ECDSA_SIG_new();
		ECDSA_SIG_set0(es, r, s);
		snprintf(what, sizeof what, "%s round %d: OpenSSL verifies our signature", name, round);
		ok(what, ECDSA_do_verify(dig, 20, es, k) == 1);
		ECDSA_SIG_free(es);
		/* OpenSSL signs, ours verifies; then a tampered digest and a tampered s are refused */
		es = ECDSA_do_sign(dig, 20, k);
		bn_be(ECDSA_SIG_get0_r(es), sig, 21);
		bn_be(ECDSA_SIG_get0_s(es), sig + 21, 21);
		ECDSA_SIG_free(es);
		snprintf(what, sizeof what, "%s round %d: we verify OpenSSL's signature", name, round);
		ok(what, skc_ecdsa_verify(&c, dig, sig) == 0);
		dig[7] ^= 0x10;
		snprintf(what, sizeof what, "%s round %d: a changed digest is refused", name, round);
		ok(what, skc_ecdsa_verify(&c, dig, sig) != 0);
		dig[7] ^= 0x10;
		sig[30] ^= 1;
		snprintf(what, sizeof what, "%s round %d: a changed s is refused", name, round);
		ok(what, skc_ecdsa_verify(&c, dig, sig) != 0);
		BN_free(bd); BN_free(x); BN_free(y); EC_POINT_free(Q); EC_KEY_free(k);
	}
	/* r = 0 and r = n are refused (the range check), with a key loaded */
	{
		uint8_t z[42];
		memset(z, 0, 21);
		memcpy(z + 21, sig + 21, 21);
		snprintf(what, sizeof what, "%s: r = 0 is refused", name);
		ok(what, skc_ecdsa_verify(&c, dig, z) != 0);
		memcpy(z, rec + 60, 21);
		snprintf(what, sizeof what, "%s: r = n is refused", name);
		ok(what, skc_ecdsa_verify(&c, dig, z) != 0);
	}
	/* a wrong order: n + 2 (G is still on the curve, but n G is not the point at infinity) */
	{
		uint8_t bad[121];
		memcpy(bad, rec, 121);
		bad[80] += 2;
		snprintf(what, sizeof what, "%s: a record with the wrong order n is refused", name);
		ok(what, skc_set_curve(&c, bad) != 0);
	}
	/* a bad curve: G moved off the curve */
	rec[120] ^= 1;
	snprintf(what, sizeof what, "%s: a curve whose G is not on it is refused", name);
	ok(what, skc_set_curve(&c, rec) != 0);
	EC_GROUP_free(g);
	BN_CTX_free(bc);
}

static void hex(char *out, const uint8_t *b, int n)
{
	int i;
	for (i = 0; i < n; i++)
		sprintf(out + 2 * i, "%02X", b[i]);
}

static void keyfile_tests(void)
{
	EC_GROUP *g = EC_GROUP_new_by_curve_name(NID_secp160k1);
	BIGNUM *bd = BN_new();
	uint8_t rec[121], curves[3 * 121], d[21], erk[32], riv[16], junk[40];
	char text[4096], erkh[65], rivh[33], privh[43], pubh[81], why[128];
	struct skc_ctx c;
	struct sk_keys k;
	int i;
	record_of(g, rec);
	RAND_bytes(curves, sizeof curves);		/* records 0 and 2 are noise */
	for (i = 0; i < 121; i++)
		curves[121 + i] = rec[i] ^ 0xFF;	/* record 1 is the curve, stored inverted */
	BN_rand_range(bd, EC_GROUP_get0_order(g));
	bn_be(bd, d, 21);
	RAND_bytes(erk, 32);
	RAND_bytes(riv, 16);
	RAND_bytes(junk, 40);			/* the pub line is wrong on purpose: it must be ignored */
	hex(erkh, erk, 32); hex(rivh, riv, 16); hex(privh, d, 21); hex(pubh, junk, 40);
	snprintf(text, sizeof text,
		 "[metldr]\r\ntype=SELF\r\nrevision=00\r\nself_type=LV0\r\nerk=00\r\n"
		 "[lv2ldr]\r\ntype=SELF\r\nrevision=0000\r\nversion=0003005500000000\r\nself_type=LV2\r\nerk=%s\r\nriv=%s\r\npub=%s\r\npriv=%s\r\nctype=00\r\n"
		 "[lv2ldr]\r\ntype=SELF\r\nrevision=0000\r\nversion=0004002100000000\r\nself_type=LV2\r\nerk=%s\r\nriv=%s\r\npub=%s\r\npriv=%s\r\nctype=01\r\n",
		 erkh, rivh, pubh, privh, erkh, rivh, pubh, privh);
	ok("keys: the 4.21 entry loads (CRLF, a decoy 3.55 entry before it, a wrong pub line)",
	   skc_load(text, strlen(text), curves, sizeof curves, &k, &c, why, sizeof why) == 0);
	ok("keys: erk and riv are the entry's", !memcmp(k.erk, erk, 32) && !memcmp(k.riv, riv, 16));
	ok("keys: the selftest signs and verifies with the loaded key", skc_selftest(&c) == 0);
	skc_wipe(&c, &k);
	ok("keys: wipe clears the context", !c.have_priv && !c.have_curve);
	ok("keys: a curves file too short for ctype 1 is refused",
	   skc_load(text, strlen(text), curves, 121, &k, &c, why, sizeof why) != 0);
	{
		char *v = strstr(text, "0004002100000000");
		v[6] = '9';	/* now 0004009100000000: no 4.21 entry left */
		ok("keys: no 4.21 entry is refused", skc_load(text, strlen(text), curves, sizeof curves, &k, &c, why, sizeof why) != 0);
		ok("keys: the refusal names the entry", strstr(why, "0004002100000000") != NULL);
		v[6] = '2';
	}
	{
		char *p = strstr(strstr(text, "0004002100000000"), "priv=") + 5;
		char save = p[0];
		p[0] = 'G';
		ok("keys: a damaged priv is refused", skc_load(text, strlen(text), curves, sizeof curves, &k, &c, why, sizeof why) != 0);
		p[0] = save;
	}
	/* a 40-digit priv (no leading zero byte) loads and gives the same key */
#define KEYS_FMT "[lv2ldr]\ntype=SELF\nrevision=0000\nversion=0004002100000000\nself_type=LV2\nerk=%s\nriv=%s\npub=%s\npriv=%s\nctype=01\n"
	{
		char text2[4096], priv40[41];
		uint8_t q1[40], q2[40];
		struct sk_keys k2;
		struct skc_ctx c2;
		do {
			BN_rand_range(bd, EC_GROUP_get0_order(g));
			bn_be(bd, d, 21);
		} while (d[0] != 0 || BN_is_zero(bd));
		hex(privh, d, 21);
		memcpy(priv40, privh + 2, 41);
		snprintf(text2, sizeof text2, KEYS_FMT, erkh, rivh, pubh, privh);
		ok("keys: a 42-digit priv loads", skc_load(text2, strlen(text2), curves, sizeof curves, &k2, &c2, why, sizeof why) == 0);
		skc_get_pub(&c2, q1);
		snprintf(text2, sizeof text2, KEYS_FMT, erkh, rivh, pubh, priv40);
		ok("keys: the same priv in 40 digits loads", skc_load(text2, strlen(text2), curves, sizeof curves, &k2, &c2, why, sizeof why) == 0);
		skc_get_pub(&c2, q2);
		ok("keys: 40 and 42 digits give the same Q", !memcmp(q1, q2, 40));
		skc_wipe(&c2, &k2);
	}
	EC_GROUP_free(g);
	BN_free(bd);
}

int main(void)
{
	uint8_t key[32], iv[16], a[100], b[100], h1[20], h2[20], hk[64];
	unsigned int hl = 0;
	struct sk_crypto prov;
	struct skc_ctx c;
	memset(&c, 0, sizeof c);
	skc_provider(&prov, &c);
	ok("selftest without a key", skc_selftest(NULL) == 0);
	/* AES-128-CTR with an IV that carries across all 128 bits, 100 bytes (not a block multiple) */
	RAND_bytes(key, 16);
	memset(iv, 0xFF, 16);
	iv[0] = 0x12;
	RAND_bytes(a, sizeof a);
	memcpy(b, a, sizeof a);
	ok("CTR runs", prov.cipher(prov.ctx, SK_CTR, key, iv, a, sizeof a) == 0);
	ok("OpenSSL CTR runs", ossl_cipher(EVP_aes_128_ctr(), 1, key, iv, b, sizeof b) == 0);
	ok("CTR matches OpenSSL across the 128-bit carry", !memcmp(a, b, sizeof a));
	/* AES-256-CBC both ways, 96 bytes */
	RAND_bytes(key, 32);
	RAND_bytes(iv, 16);
	RAND_bytes(a, 96);
	memcpy(b, a, 96);
	prov.cipher(prov.ctx, SK_CBC_ENCRYPT, key, iv, a, 96);
	ossl_cipher(EVP_aes_256_cbc(), 1, key, iv, b, 96);
	ok("CBC encrypt matches OpenSSL", !memcmp(a, b, 96));
	prov.cipher(prov.ctx, SK_CBC_DECRYPT, key, iv, a, 96);
	ossl_cipher(EVP_aes_256_cbc(), 0, key, iv, b, 96);
	ok("CBC decrypt matches OpenSSL", !memcmp(a, b, 96));
	ok("CBC refuses a partial block", prov.cipher(prov.ctx, SK_CBC_DECRYPT, key, iv, a, 95) != 0);
	/* HMAC-SHA1 with a 64-byte key */
	RAND_bytes(hk, 64);
	prov.hmac_sha1(prov.ctx, hk, a, 77, h1);
	HMAC(EVP_sha1(), hk, 64, a, 77, h2, &hl);
	ok("HMAC-SHA1 matches OpenSSL", hl == 20 && !memcmp(h1, h2, 20));
	/* inflate must produce EXACTLY the requested size: a larger output buffer is refused */
	{
		uint8_t raw[64], z[128], back[128];
		size_t got = 0;
		memset(raw, 'Q', sizeof raw);
		ok("deflate runs", prov.deflate(prov.ctx, raw, sizeof raw, z, sizeof z, &got) == 0);
		ok("inflate to the exact size works", prov.inflate(prov.ctx, z, got, back, sizeof raw) == 0 && !memcmp(back, raw, sizeof raw));
		ok("inflate into a larger buffer is refused", prov.inflate(prov.ctx, z, got, back, sizeof back) != 0);
		ok("inflate with a trailing byte is refused", prov.inflate(prov.ctx, z, got + 1, back, sizeof raw) != 0);
	}
	curve_rounds(NID_secp160r1, "secp160r1");
	curve_rounds(NID_secp160k1, "secp160k1 (a = 0)");
	keyfile_tests();
	printf("skc_test: %d checks, %d FAILED\n", pass + fail, fail);
	return fail ? 1 : 0;
}
