/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sk_crypto: Prism's crypto provider for selfkit (lr/netemu/selfkit_cr, the clean-room GPL-3.0 build), written 2026-12-05 by a session for the
 * "patch this console's own netemu" path (lr/netemu/PRISM_OWNPATCH_HANDOVER.md).
 *   AES-256-CBC, AES-128-CTR (full 128-bit counter, as scetool / OpenSSL), SHA-1, SHA-256, HMAC-SHA1 (64-byte key):
 *     BearSSL (lr/third_party/BearSSL, MIT), already linked into the app for HTTPS.
 *   zlib framing inflate / deflate (default level): zlib 1.3.1 (lr/third_party/zlib, zlib licence).
 *   ECDSA over the loader's own 160-bit curve (SHA-1 digest, 21-byte big-endian r and s): our own small code here.
 * Keys are the USER's scetool files (keys + ldr_curves), read from a USB stick by the caller. Nothing here writes,
 * logs or keeps them: skc_wipe() clears every copy. The [lv2ldr] entry's pub line is NOT trusted (it does not match
 * its priv): Q = d * G is derived, and Sony's own signatures verify against that (a session, 12-05). */
#ifndef PRISM_SK_CRYPTO_H
#define PRISM_SK_CRYPTO_H
#include <stddef.h>
#include <stdint.h>
#include "selfkit.h"

#define SKC_LIMBS 6	/* 192 bits: the loader curve's p is 160 bits, its order n 161 */

struct skc_ctx {
	uint32_t p[SKC_LIMBS], a[SKC_LIMBS], b[SKC_LIMBS], n[SKC_LIMBS];
	uint32_t gx[SKC_LIMBS], gy[SKC_LIMBS];
	uint32_t d[SKC_LIMBS], qx[SKC_LIMBS], qy[SKC_LIMBS];
	int have_curve, have_priv;
	int (*rng)(uint8_t *out, size_t n);	/* NULL: the platform's (PS3 sysGetRandomNumber, host /dev/urandom) */
};

/* Find the [lv2ldr] type=SELF revision=0000 version=0004002100000000 self_type=LV2 entry in the scetool keys text
 * (CRLF or LF), take its erk / riv / priv / ctype, read the curve record ctype from ldr_curves (121 bytes per
 * record, stored XOR 0xFF), check the curve (G on it, d in [1, n-1]) and derive Q = d * G.
 * Returns 0, or < 0 with a one-line reason in why (never any key bytes). */
int skc_load(const char *keys, size_t keys_len, const uint8_t *curves, size_t curves_len,
	     struct sk_keys *out, struct skc_ctx *ctx, char *why, int whyn);

/* Fill selfkit's provider with this context's callbacks. */
void skc_provider(struct sk_crypto *out, struct skc_ctx *ctx);

/* Known-answer checks of AES / SHA / HMAC / zlib, and, when a curve and key are loaded, one sign + verify round and
 * a tampered-digest refusal. 0 = all good, else the number of the first check that failed. */
int skc_selftest(struct skc_ctx *ctx);

/* Clear the context and the selfkit keys (call when done, whatever happened). */
void skc_wipe(struct skc_ctx *ctx, struct sk_keys *keys);

/* Exposed for the host test (lr/app/host/skc_test.c): raw ECDSA over a loaded curve. */
int skc_ecdsa_sign(struct skc_ctx *ctx, const uint8_t digest[20], uint8_t sig[42]);
int skc_ecdsa_verify(struct skc_ctx *ctx, const uint8_t digest[20], const uint8_t sig[42]);
int skc_set_curve(struct skc_ctx *ctx, const uint8_t curve[121]);	/* plain (not inverted) record */
int skc_set_priv(struct skc_ctx *ctx, const uint8_t d[21]);		/* also derives Q */
void skc_get_pub(const struct skc_ctx *ctx, uint8_t q[40]);
#endif
