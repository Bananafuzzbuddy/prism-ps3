/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
/* Implementer's own self-test: synthetic ELF + hand-built template, OpenSSL/zlib provider,
 * fake signer (HMAC of the digest). Build: gcc -std=c99 selftest.c ../selfkit.c -lcrypto -lz */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <zlib.h>
#include "../selfkit.h"

static int p_cipher(void *ctx, enum sk_cipher m, const uint8_t *key, const uint8_t *iv, uint8_t *d, size_t len)
{
    EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new();
    const EVP_CIPHER *t = m == SK_CTR ? EVP_aes_128_ctr() : EVP_aes_256_cbc();
    int ol = 0, ok;
    (void)ctx;
    if (m != SK_CTR && len % 16) { EVP_CIPHER_CTX_free(c); return 1; }
    ok = EVP_CipherInit_ex(c, t, NULL, key, iv, m == SK_CBC_DECRYPT ? 0 : 1);
    EVP_CIPHER_CTX_set_padding(c, 0);
    ok = ok && EVP_CipherUpdate(c, d, &ol, d, (int)len);
    EVP_CIPHER_CTX_free(c);
    return !ok;
}
static int p_sha1(void *ctx, const uint8_t *p, size_t n, uint8_t out[20])
{ (void)ctx; return !EVP_Digest(p, n, out, NULL, EVP_sha1(), NULL); }
static int p_sha256(void *ctx, const uint8_t *p, size_t n, uint8_t out[32])
{ (void)ctx; return !EVP_Digest(p, n, out, NULL, EVP_sha256(), NULL); }
static int p_hmac(void *ctx, const uint8_t key[64], const uint8_t *p, size_t n, uint8_t out[20])
{ unsigned l = 20; (void)ctx; return HMAC(EVP_sha1(), key, 64, p, n, out, &l) == NULL; }
static int p_inflate(void *ctx, const uint8_t *in, size_t n, uint8_t *out, size_t out_size)
{
    z_stream z; int r; (void)ctx;
    memset(&z, 0, sizeof z);
    if (inflateInit(&z) != Z_OK) return 1;
    z.next_in = (Bytef *)in; z.avail_in = (uInt)n; z.next_out = out; z.avail_out = (uInt)out_size;
    r = inflate(&z, Z_FINISH);
    inflateEnd(&z);
    return !(r == Z_STREAM_END && z.avail_in == 0 && z.total_out == out_size);
}
static int p_deflate(void *ctx, const uint8_t *in, size_t n, uint8_t *out, size_t cap, size_t *produced)
{
    uLongf l = cap; int r; (void)ctx;
    r = compress(out, &l, in, n);
    if (r == Z_BUF_ERROR) return 1;
    if (r != Z_OK) return -1;
    *produced = l; return 0;
}
static int p_random(void *ctx, uint8_t *p, size_t n) { (void)ctx; return RAND_bytes(p, (int)n) != 1; }
static const uint8_t signkey[64] = "test signing key, not a real one";
static int p_sign(void *ctx, const uint8_t dg[20], uint8_t sig[42])
{ unsigned l = 20; (void)ctx; memset(sig, 0, 42); HMAC(EVP_sha1(), signkey, 64, dg, 20, sig, &l);
  HMAC(EVP_sha1(), signkey, 32, dg, 20, sig + 21, &l); return 0; }
static int p_verify(void *ctx, const uint8_t dg[20], const uint8_t sig[42])
{ uint8_t s[42]; p_sign(ctx, dg, s); return memcmp(s, sig, 42) != 0; }

static struct sk_crypto CR = { NULL, p_cipher, p_sha1, p_sha256, p_hmac, p_inflate, p_deflate, p_random, p_sign, p_verify };

static void w16(uint8_t *p, unsigned v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void w32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = (uint8_t)v; }
static void w64(uint8_t *p, uint64_t v) { w32(p, (uint32_t)(v >> 32)); w32(p + 4, (uint32_t)v); }

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ELF: ehdr, 3 phdrs at 0x40; seg0 @0x1000 (code-like, compressible), seg1 @0x5000 (random: not compressible),
   seg2 @0x9000 (small); shdr table at 0xA000 with 4 entries. */
#define ELF_SIZE (0xA000 + 4 * 0x40)
static void make_elf(uint8_t *e, int seg0_covers_hdr)
{
    unsigned i;
    memset(e, 0, ELF_SIZE);
    e[0] = 0x7F; e[1] = 'E'; e[2] = 'L'; e[3] = 'F'; e[4] = 2; e[5] = 2; e[6] = 1; e[7] = 0x66;
    w16(e + 16, 2); w16(e + 18, 0x15); w32(e + 20, 1); w64(e + 24, 0x10200);
    w64(e + 32, 0x40); w64(e + 40, 0xA000); w16(e + 52, 0x40); w16(e + 54, 0x38); w16(e + 56, 3);
    w16(e + 58, 0x40); w16(e + 60, 4); w16(e + 62, 3);
    {
        uint64_t off[3] = { 0x1000, 0x5000, 0x9000 }, sz[3] = { 0x3800, 0x3000, 0x123 };
        if (seg0_covers_hdr) { off[0] = 0; sz[0] = 0x4800; }
        for (i = 0; i < 3; i++) {
            uint8_t *p = e + 0x40 + i * 0x38;
            w32(p, 1); w32(p + 4, 7 - i); w64(p + 8, off[i]); w64(p + 16, 0x10000 * i); w64(p + 24, 0x10000 * i);
            w64(p + 32, sz[i]); w64(p + 40, sz[i] + 0x100); w64(p + 48, 0x10000);
        }
        for (i = seg0_covers_hdr ? 0x200 : 0x1000; i < 0x4800; i++) e[i] = (uint8_t)((i * 7) ^ (i >> 5));
        RAND_bytes(e + 0x5000, 0x3000);
        for (i = 0x9000; i < 0x9123; i++) e[i] = (uint8_t)i;
        for (i = 0; i < 4; i++) { uint8_t *s = e + 0xA000 + i * 0x40; w32(s, i); w32(s + 4, i ? 1 : 0); w64(s + 24, 0x1000 * i); w64(s + 32, 0x100); }
    }
}

/* Build a template header (plaintext, then encrypted). Sections in the template are placeholders. */
static struct sk_keys KEYS;
#define HS 0x600
static size_t make_template(uint8_t *t, const uint8_t *elf, int enc_mask, int comp_mask, int shdr_as_section)
{
    unsigned i, nsec = shdr_as_section ? 4 : 3, k = 0;
    size_t info = 0x260, c = 0x2A0, segs = 0x2C0, keys = segs + nsec * 0x30, pos = HS, total;
    memset(t, 0, 0x100000);
    memcpy(t, "SCE\0", 4); w32(t + 4, 2); w16(t + 8, 0); w16(t + 10, 1); w32(t + 12, 0x240); w64(t + 16, HS);
    w64(t + 0x20, 3); w64(t + 0x28, 0x70); w64(t + 0x30, 0x90); w64(t + 0x38, 0xD0); w64(t + 0x48, 0x180);
    w64(t + 0x50, 0x1E0); w64(t + 0x58, 0x1F0); w64(t + 0x60, 0x70);
    w64(t + 0x70, 0x1020000401000001ULL); w32(t + 0x78, 0x2000003); w32(t + 0x7C, 3); w64(t + 0x80, 0x4009000000000ULL);
    memcpy(t + 0x90, elf, 0x40); memcpy(t + 0xD0, elf + 0x40, 3 * 0x38);
    w32(t + 0x1E0, 1); w32(t + 0x1E8, 0x10);
    w32(t + 0x1F0, 1); w32(t + 0x1F4, 0x30); w64(t + 0x1F8, 1);
    w32(t + 0x220, 2); w32(t + 0x224, 0x40); w64(t + 0x228, 0);
    RAND_bytes(t + 0x230, 0x14); w64(t + 0x258, 0x0004009000000000ULL);
    /* root header */
    RAND_bytes(t + info, 16); RAND_bytes(t + info + 32, 16);
    w32(t + c + 8, 1); w32(t + c + 12, nsec);
    for (i = 0; i < nsec; i++) {
        uint8_t *q = t + segs + i * 0x30;
        int enc = (enc_mask >> i) & 1, comp = (comp_mask >> i) & 1;
        uint64_t real = i < 3 ? ((uint64_t)elf[0x40 + i * 0x38 + 32 + 6] << 8 | elf[0x40 + i * 0x38 + 32 + 7]) : 0x100;
        uint64_t sz = comp ? 0x10 : real;
        w64(q, pos); w64(q + 8, sz); w32(q + 0x10, i < 3 ? 2 : 1); w32(q + 0x14, i < 3 ? i : 3);
        w32(q + 0x18, 2); w32(q + 0x1C, k); k += 6;
        if (enc) { w32(q + 0x20, 3); w32(q + 0x24, k); w32(q + 0x28, k + 1); k += 2; }
        else { w32(q + 0x20, 1); w32(q + 0x24, 0xFFFFFFFF); w32(q + 0x28, 0xFFFFFFFF); }
        w32(q + 0x2C, comp ? 2 : 1);
        if (i < 3) { uint8_t *x = t + 0x180 + i * 0x20; w64(x, pos); w64(x + 8, sz); w32(x + 16, comp ? 2 : 1); w64(x + 24, 1); }
        pos += (sz + 15) & ~15ULL;
    }
    w32(t + c + 16, k);
    w64(t + c, keys + k * 0x10);
    total = pos;
    if (!shdr_as_section) { w64(t + 0x40, pos); total += 4 * 0x40; memcpy(t + pos, elf + 0xA000, 0x100); }
    else w64(t + 0x40, 0);
    w64(t + 0x18, total - HS);
    /* encrypt metadata and root */
    p_cipher(0, SK_CTR, t + info, t + info + 32, t + c, HS - c);
    p_cipher(0, SK_CBC_ENCRYPT, KEYS.erk, KEYS.riv, t + info, 0x40);
    return total;
}

static uint8_t TMPL[0x100000], CAND[0x100000], ELF[ELF_SIZE], OUT[0x20000], HB[0x1000], SB[0x20000];

static void scenario(int enc, int comp, int shsec, int cover)
{
    size_t tn, cn = 0, w = 0, i;
    struct sk_buffer hb = { HB, sizeof HB }, sb = { SB, sizeof SB }, eb = { OUT, sizeof OUT }, cb = { CAND, sizeof CAND };
    enum sk_result r;
    struct sk_header H;

    make_elf(ELF, cover);
    tn = make_template(TMPL, ELF, enc, comp, shsec);
    r = sk_inspect(TMPL, tn, &H);
    CHECK(r == SK_OK && H.header_size == HS && H.auth_id == 0x1020000401000001ULL, "inspect %d", r);
    r = sk_rewrap(TMPL, tn, &KEYS, &CR, ELF, ELF_SIZE, cb, &cn);
    CHECK(r == SK_OK, "rewrap %d (enc %d comp %d sh %d cov %d)", r, enc, comp, shsec, cover);
    if (r) return;
    r = sk_decrypt(CAND, cn, &KEYS, &CR, hb, sb, eb, &w);
    CHECK(r == SK_OK && w == ELF_SIZE && !memcmp(OUT, ELF, ELF_SIZE), "decrypt %d w %zx", r, w);
    r = sk_verify(TMPL, tn, CAND, cn, &KEYS, &CR, ELF, ELF_SIZE, hb, sb, eb);
    CHECK(r == SK_OK, "verify %d", r);
    printf("scenario enc %d comp %d sh %d cov %d: size %zx\n", enc, comp, shsec, cover, cn);
    /* truncation at every length */
    for (i = 0; i < cn; i += (i < 0x700 ? 1 : 97)) {
        r = sk_decrypt(CAND, i, &KEYS, &CR, hb, sb, eb, &w);
        CHECK(r != SK_OK && w == 0, "trunc %zx -> %d", i, r);
        if (r == SK_OK) break;
    }
    /* tamper every clear signed byte and many section bytes */
    {
        unsigned ns = shsec ? 4 : 3, kk = 0, j;
        size_t sigoff;
        for (j = 0; j < ns; j++) kk += 6 + (((enc >> j) & 1) ? 2 : 0);
        sigoff = 0x2C0 + ns * 0x30 + kk * 0x10;
        for (i = 0; i < cn; i += (i < 0x600 ? 1 : 131)) {
            CAND[i] ^= 0x01;
            r = sk_verify(TMPL, tn, CAND, cn, &KEYS, &CR, ELF, ELF_SIZE, hb, sb, eb);
            CAND[i] ^= 0x01;
            if (i >= 0x70 && i < 0x90 && !(i >= 0x7C && i < 0x80)) {
                if (i >= 0x88) CHECK(r == SK_INTEGRITY, "tamper %zx -> %d", i, r);
                else CHECK(r == SK_MISMATCH, "tamper appinfo %zx -> %d", i, r);
            } else if (i == 8 || i == 9) CHECK(r == SK_MISMATCH, "tamper rev %zx -> %d", i, r);
            else if (i < 0x600 && i >= sigoff + 42) { /* unsigned tail of the metadata: anything */ }
            else if (i < 0x600) CHECK(r == SK_INTEGRITY, "tamper hdr %zx -> %d", i, r);
            else CHECK(r != SK_OK, "tamper body %zx -> %d", i, r);
        }
    }
    r = sk_verify(TMPL, tn, CAND, cn, &KEYS, &CR, ELF, ELF_SIZE, hb, sb, eb);
    CHECK(r == SK_OK, "verify after tamper loop %d", r);
}

int main(void)
{
    size_t w;
    struct sk_buffer hb = { HB, sizeof HB }, sb = { SB, sizeof SB }, eb = { OUT, sizeof OUT };
    RAND_bytes(KEYS.erk, 32); RAND_bytes(KEYS.riv, 16);
    scenario(7, 7, 0, 0);
    scenario(5, 3, 0, 1);
    scenario(0, 0, 0, 0);
    scenario(15, 7, 1, 1);
    scenario(7, 15, 1, 0);
    {   /* wrong key */
        struct sk_keys bad = KEYS; size_t cn = 0;
        struct sk_buffer cb = { CAND, sizeof CAND };
        size_t tn;
        enum sk_result r;
        make_elf(ELF, 0);
        tn = make_template(TMPL, ELF, 7, 7, 0);
        r = sk_rewrap(TMPL, tn, &KEYS, &CR, ELF, ELF_SIZE, cb, &cn);
        bad.erk[0] ^= 1;
        r = sk_decrypt(CAND, cn, &bad, &CR, hb, sb, eb, &w);
        CHECK(r == SK_KEY, "wrong key %d", r);
        sb.capacity = 0x100;
        r = sk_decrypt(CAND, cn, &KEYS, &CR, hb, sb, eb, &w);
        CHECK(r == SK_SPACE && w == 0, "small section %d", r);
        sb.capacity = sizeof SB;
        {
            struct sk_crypto c2 = CR; c2.sign = NULL;
            r = sk_rewrap(TMPL, tn, &KEYS, &c2, ELF, ELF_SIZE, cb, &cn);
            CHECK(r == SK_CRYPTO && cn == 0, "no sign %d", r);
        }
        {
            struct sk_crypto c2 = CR; c2.deflate = NULL;
            r = sk_rewrap(TMPL, tn, &KEYS, &c2, ELF, ELF_SIZE, cb, &cn);
            CHECK(r == SK_OK, "no deflate %d", r);
            r = sk_decrypt(CAND, cn, &KEYS, &CR, hb, sb, eb, &w);
            CHECK(r == SK_OK && !memcmp(OUT, ELF, ELF_SIZE), "no deflate decrypt %d", r);
            printf("no-deflate size %zx\n", cn);
        }
        {   /* patch words */
            uint8_t dg[32]; struct sk_word wd[2] = { { 0x9000, 0x00010203, 0x60000000 }, { 0x9004, 0x04050607, 0x48000000 } };
            p_sha256(0, ELF, ELF_SIZE, dg);
            r = sk_patch_words(ELF, ELF_SIZE, dg, wd, 2, &CR);
            CHECK(r == SK_OK && ELF[0x9000] == 0x60 && ELF[0x9004] == 0x48, "patch %d", r);
            r = sk_patch_words(ELF, ELF_SIZE, dg, wd, 2, &CR);
            CHECK(r == SK_UNKNOWN_BASE, "patch twice %d", r);
        }
    }
    printf("%s (%d failures)\n", fails ? "FAILED" : "ALL OK", fails);
    return fails != 0;
}
