/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
/*
 * selfkit: read, decrypt, rebuild and re-sign PS3 SCE/SELF files.
 *
 * Clean-room implementation written from the public format documentation on psdevwiki.com
 * ("Certified File" and "SELF - SPRX"); see README.md and PROVENANCE.md.
 *
 * Layout used (all fields big-endian):
 *   0x00  SCE header (0x20): magic, version 2, attribute (key revision), category 1,
 *         extended-header size, header length, payload size
 *   0x20  extended header (0x50): offsets of the program identification header, ELF header copy,
 *         program header copies, section header table, segment extended headers, version header,
 *         supplemental header table (and its size)
 *   0x20 + ext size: encryption root header (0x40, AES-256-CBC with the loader erk/riv)
 *   then the certification header (0x20), segment certification headers (0x30 each), attributes
 *         (0x10 each), optional headers and the ECDSA signature at sign_offset; this whole region,
 *         up to the header length, is AES-128-CTR with the key/iv from the root header
 *   header length: the stored sections, then (optionally) the clear section header table.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "selfkit.h"

#define SCE_HDR_LEN   0x20u
#define EXT_HDR_LEN   0x50u
#define FIRST_CLEAR   (SCE_HDR_LEN + EXT_HDR_LEN)
#define INFO_LEN      0x40u
#define CERT_HDR_LEN  0x20u
#define SEG_HDR_LEN   0x30u
#define ATTR_LEN      0x10u
#define SIG_LEN       42u
#define EHDR_LEN      0x40u
#define PHDR_LEN      0x38u
#define SHDR_LEN      0x40u
#define SEGEXT_LEN    0x20u
#define APPINFO_LEN   0x20u
#define VERHDR_LEN    0x10u
#define SUPP_HDR_LEN  0x10u

#define SEG_SHDR      1u
#define SEG_PHDR      2u
#define SEG_SCEVER    3u
#define SIGN_ECDSA160 1u
#define HASH_HMACSHA1 2u
#define ENC_NONE      1u
#define ENC_CTR       3u
#define COMP_PLAIN    1u
#define COMP_ZLIB     2u
#define HMAC_SLOTS    6u      /* 0x20 digest + 0x40 HMAC key, in 0x10-byte attribute slots */

/* ------------------------------------------------------------------ byte helpers */

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)(((unsigned)p[0] << 8) | (unsigned)p[1]);
}

static uint32_t rd32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint64_t rd64(const uint8_t *p)
{
    return ((uint64_t)rd32(p) << 32) | (uint64_t)rd32(p + 4);
}

static void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static void wr64(uint8_t *p, uint64_t v)
{
    wr32(p, (uint32_t)(v >> 32));
    wr32(p + 4, (uint32_t)v);
}

/* [off, off + len) lies inside [0, limit) */
static int fits(uint64_t off, uint64_t len, uint64_t limit)
{
    return off <= limit && len <= limit - off;
}

static int ct_equal(const uint8_t *a, const uint8_t *b, size_t n)
{
    unsigned d = 0;
    size_t i;
    for (i = 0; i < n; i++)
        d |= (unsigned)(a[i] ^ b[i]);
    return d == 0;
}

void sk_wipe(void *p, size_t n)
{
    volatile uint8_t *v = (volatile uint8_t *)p;
    if (!p)
        return;
    while (n--)
        *v++ = 0;
}

static void wipe_buf(struct sk_buffer b, size_t used)
{
    if (b.bytes)
        sk_wipe(b.bytes, used < b.capacity ? used : b.capacity);
}

/* ------------------------------------------------------------------ clear header parse */

struct clear {
    size_t hs;            /* header length (offset of the first stored section) */
    size_t total;         /* hs + payload size: the logical end of the file */
    size_t info;          /* encryption root header offset */
    size_t appinfo, ehdr, phdr, segext, supp, supp_size;
    uint64_t shdr_off;    /* extended header's section header offset (0: none) */
    uint16_t revision, phnum, shnum;
    uint64_t phoff, shoff;
    uint64_t extent;      /* size of the rebuilt ELF */
};

static int clear_ok(const struct clear *L, uint64_t off, uint64_t len)
{
    return off >= FIRST_CLEAR && fits(off, len, L->info);
}

static enum sk_result parse_clear(const uint8_t *s, size_t n, struct clear *L)
{
    uint64_t hs, psz, info, v, ext;
    const uint8_t *e;
    unsigned i;

    memset(L, 0, sizeof *L);
    if (!s || n < FIRST_CLEAR)
        return SK_FORMAT;
    if (s[0] != 'S' || s[1] != 'C' || s[2] != 'E' || s[3] != 0)
        return SK_FORMAT;
    if (rd32(s + 4) != 2)
        return SK_UNSUPPORTED;
    if (rd16(s + 0xA) != 1)
        return SK_UNSUPPORTED;
    L->revision = rd16(s + 8);
    if (L->revision & 0x8000u)               /* fake certified file: no encryption layer */
        return SK_UNSUPPORTED;

    info = (uint64_t)SCE_HDR_LEN + rd32(s + 0xC);
    hs = rd64(s + 0x10);
    psz = rd64(s + 0x18);
    if (hs > n)
        return SK_FORMAT;
    if (info < FIRST_CLEAR || !fits(info, INFO_LEN + CERT_HDR_LEN, hs))
        return SK_FORMAT;
    if (psz > (uint64_t)n - hs)               /* truncated payload */
        return SK_FORMAT;
    L->hs = (size_t)hs;
    L->total = (size_t)(hs + psz);
    L->info = (size_t)info;

    if (rd64(s + 0x20) != 3)
        return SK_UNSUPPORTED;

    v = rd64(s + 0x28);
    if (!clear_ok(L, v, APPINFO_LEN))
        return SK_FORMAT;
    L->appinfo = (size_t)v;

    v = rd64(s + 0x30);
    if (!clear_ok(L, v, EHDR_LEN))
        return SK_FORMAT;
    L->ehdr = (size_t)v;
    e = s + L->ehdr;
    if (e[0] != 0x7F || e[1] != 'E' || e[2] != 'L' || e[3] != 'F')
        return SK_FORMAT;
    if (e[4] != 2 || e[5] != 2)               /* ELFCLASS64, ELFDATA2MSB */
        return SK_UNSUPPORTED;
    L->phoff = rd64(e + 0x20);
    L->shoff = rd64(e + 0x28);
    L->phnum = rd16(e + 0x38);
    L->shnum = rd16(e + 0x3C);
    if (L->phnum && rd16(e + 0x36) != PHDR_LEN)
        return SK_FORMAT;
    if (L->shnum && rd16(e + 0x3A) != SHDR_LEN)
        return SK_FORMAT;

    v = rd64(s + 0x38);
    if (!clear_ok(L, v, (uint64_t)L->phnum * PHDR_LEN))
        return SK_FORMAT;
    L->phdr = (size_t)v;

    v = rd64(s + 0x48);
    if (!clear_ok(L, v, (uint64_t)L->phnum * SEGEXT_LEN))
        return SK_FORMAT;
    L->segext = (size_t)v;

    v = rd64(s + 0x50);
    if (v != 0 && !clear_ok(L, v, VERHDR_LEN))
        return SK_FORMAT;

    v = rd64(s + 0x58);
    ext = rd64(s + 0x60);
    if (ext != 0 && !clear_ok(L, v, ext))
        return SK_FORMAT;
    L->supp = (size_t)v;
    L->supp_size = (size_t)ext;
    if (ext != 0) {                           /* walk the supplemental header chain */
        size_t off = L->supp, end = L->supp + L->supp_size;
        for (;;) {
            uint32_t sz;
            if (!fits(off, SUPP_HDR_LEN, end))
                return SK_FORMAT;
            sz = rd32(s + off + 4);
            if (sz < SUPP_HDR_LEN || !fits(off, sz, end))
                return SK_FORMAT;
            if (rd64(s + off + 8) == 0)
                break;
            off += sz;
        }
    }

    L->shdr_off = rd64(s + 0x40);
    if (L->shnum && L->shdr_off != 0) {
        if (L->shdr_off < L->hs || !fits(L->shdr_off, (uint64_t)L->shnum * SHDR_LEN, L->total))
            return SK_FORMAT;
    }

    /* segment extended headers must point inside the file */
    for (i = 0; i < L->phnum; i++) {
        const uint8_t *q = s + L->segext + (size_t)i * SEGEXT_LEN;
        if (!fits(rd64(q), rd64(q + 8), L->total))
            return SK_FORMAT;
    }

    /* the rebuilt ELF's size */
    L->extent = EHDR_LEN;
    if (L->phnum) {
        uint64_t len = (uint64_t)L->phnum * PHDR_LEN;
        if (L->phoff < EHDR_LEN || L->phoff > UINT64_MAX - len)
            return SK_FORMAT;
        if (L->phoff + len > L->extent)
            L->extent = L->phoff + len;
    }
    for (i = 0; i < L->phnum; i++) {
        const uint8_t *p = s + L->phdr + (size_t)i * PHDR_LEN;
        uint64_t off = rd64(p + 8), fsz = rd64(p + 32);
        if (fsz > UINT64_MAX - off)
            return SK_FORMAT;
        if (fsz && off + fsz > L->extent)
            L->extent = off + fsz;
    }
    if (L->shnum) {
        uint64_t len = (uint64_t)L->shnum * SHDR_LEN;
        if (L->shoff < EHDR_LEN || L->shoff > UINT64_MAX - len)
            return SK_FORMAT;
        if (L->shoff + len > L->extent)
            L->extent = L->shoff + len;
    }
    return SK_OK;
}

enum sk_result sk_inspect(const uint8_t *self, size_t n, struct sk_header *out)
{
    struct clear L;
    enum sk_result r;

    if (out)
        memset(out, 0, sizeof *out);
    r = parse_clear(self, n, &L);
    if (r != SK_OK)
        return r;
    if (!out)
        return SK_FORMAT;
    out->auth_id = rd64(self + L.appinfo);
    out->vendor_id = rd32(self + L.appinfo + 8);
    out->app_version = rd64(self + L.appinfo + 0x10);
    out->revision = L.revision;
    out->header_size = L.hs;
    return SK_OK;
}

/* ------------------------------------------------------------------ metadata */

struct meta {
    size_t c;             /* certification header offset */
    size_t segs;          /* first segment certification header */
    size_t keys;          /* first attribute */
    size_t sign_off;
    size_t body_end;      /* end of attributes + optional headers: the recomputed sign_offset */
    uint32_t nsec, nkeys;
    size_t max_stored;
};

struct ent {
    uint64_t off, size;
    uint32_t type, id, salg, sidx, ealg, kidx, iidx, calg;
    uint64_t dest, out_len;   /* where the data goes in the ELF (not for sceversion) */
};

static void read_ent(const uint8_t *h, const struct meta *M, uint32_t i, struct ent *E)
{
    const uint8_t *q = h + M->segs + (size_t)i * SEG_HDR_LEN;
    E->off = rd64(q);
    E->size = rd64(q + 8);
    E->type = rd32(q + 0x10);
    E->id = rd32(q + 0x14);
    E->salg = rd32(q + 0x18);
    E->sidx = rd32(q + 0x1C);
    E->ealg = rd32(q + 0x20);
    E->kidx = rd32(q + 0x24);
    E->iidx = rd32(q + 0x28);
    E->calg = rd32(q + 0x2C);
    E->dest = 0;
    E->out_len = 0;
}

/* h: plaintext header; s: the file (for clear copies), L: its clear layout */
static enum sk_result check_ent(const uint8_t *h, const struct clear *L, const struct meta *M, struct ent *E)
{
    if (E->salg != HASH_HMACSHA1)
        return SK_UNSUPPORTED;
    if ((uint64_t)E->sidx + HMAC_SLOTS > M->nkeys)
        return SK_FORMAT;
    if (E->ealg == ENC_CTR) {
        if (E->kidx >= M->nkeys || E->iidx >= M->nkeys)
            return SK_FORMAT;
    } else if (E->ealg != ENC_NONE) {
        return SK_UNSUPPORTED;
    }
    if (E->calg != COMP_PLAIN && E->calg != COMP_ZLIB)
        return SK_UNSUPPORTED;
    if (E->off < L->hs || !fits(E->off, E->size, L->total))
        return SK_FORMAT;
    if (E->type == SEG_PHDR) {
        const uint8_t *p;
        if (E->id >= L->phnum)
            return SK_FORMAT;
        p = h + L->phdr + (size_t)E->id * PHDR_LEN;
        E->dest = rd64(p + 8);
        E->out_len = rd64(p + 32);
    } else if (E->type == SEG_SHDR) {
        if (L->shnum == 0)
            return SK_FORMAT;
        E->dest = L->shoff;
        E->out_len = (uint64_t)L->shnum * SHDR_LEN;
    } else if (E->type == SEG_SCEVER) {
        E->out_len = E->size;
        return E->calg == COMP_PLAIN ? SK_OK : SK_UNSUPPORTED;
    } else {
        return SK_UNSUPPORTED;
    }
    if (E->calg == COMP_PLAIN && E->size != E->out_len)
        return SK_FORMAT;
    if (E->calg == COMP_ZLIB && E->size == 0)
        return SK_FORMAT;
    return SK_OK;
}

static enum sk_result parse_meta(const uint8_t *h, const struct clear *L, struct meta *M)
{
    uint64_t body, sign;
    uint32_t opt, i;
    struct ent E;
    enum sk_result r;

    memset(M, 0, sizeof *M);
    M->c = L->info + INFO_LEN;
    sign = rd64(h + M->c);
    if (rd32(h + M->c + 8) != SIGN_ECDSA160)
        return SK_UNSUPPORTED;
    M->nsec = rd32(h + M->c + 0xC);
    M->nkeys = rd32(h + M->c + 0x10);
    opt = rd32(h + M->c + 0x14);
    body = (uint64_t)M->c + CERT_HDR_LEN + (uint64_t)M->nsec * SEG_HDR_LEN + (uint64_t)M->nkeys * ATTR_LEN + opt;
    if (body > L->hs)
        return SK_FORMAT;
    if (sign < body || sign > (uint64_t)L->hs - SIG_LEN)
        return SK_FORMAT;
    M->segs = M->c + CERT_HDR_LEN;
    M->keys = M->segs + (size_t)M->nsec * SEG_HDR_LEN;
    M->body_end = (size_t)body;
    M->sign_off = (size_t)sign;
    for (i = 0; i < M->nsec; i++) {
        read_ent(h, M, i, &E);
        r = check_ent(h, L, M, &E);
        if (r != SK_OK)
            return r;
        if (E.size > M->max_stored)
            M->max_stored = (size_t)E.size;
    }
    return SK_OK;
}

/* Copy the header into h and decrypt the root header and the metadata in place. */
static enum sk_result open_header(const uint8_t *s, const struct clear *L, const struct sk_keys *k,
                                  const struct sk_crypto *cr, uint8_t *h, struct meta *M)
{
    unsigned bad = 0, i;
    size_t c = L->info + INFO_LEN;

    memcpy(h, s, L->hs);
    if (cr->cipher(cr->ctx, SK_CBC_DECRYPT, k->erk, k->riv, h + L->info, INFO_LEN))
        return SK_CRYPTO;
    for (i = 0; i < 16; i++)
        bad |= (unsigned)(h[L->info + 16 + i] | h[L->info + 48 + i]);
    if (bad)
        return SK_KEY;
    if (cr->cipher(cr->ctx, SK_CTR, h + L->info, h + L->info + 32, h + c, L->hs - c))
        return SK_CRYPTO;
    return parse_meta(h, L, M);
}

static enum sk_result check_signature(const uint8_t *h, const struct meta *M, const struct sk_crypto *cr)
{
    uint8_t dg[20];
    int bad;

    if (cr->sha1(cr->ctx, h, M->sign_off, dg))
        return SK_CRYPTO;
    bad = cr->verify(cr->ctx, dg, h + M->sign_off);
    sk_wipe(dg, sizeof dg);
    return bad ? SK_INTEGRITY : SK_OK;
}

/* ------------------------------------------------------------------ decrypt */

static enum sk_result decrypt_core(const uint8_t *s, size_t n, const struct sk_keys *k, const struct sk_crypto *cr,
                                   struct sk_buffer hb, struct sk_buffer sb, struct sk_buffer eb,
                                   size_t *out_len, int check_sig)
{
    struct clear L;
    struct meta M;
    struct ent E;
    enum sk_result r;
    size_t h_used = 0, s_used = 0, e_used = 0, ext;
    uint8_t *h, *elf;
    uint32_t i;
    int need_inflate = 0;

    *out_len = 0;
    if (!cr || !cr->cipher || !cr->hmac_sha1)
        return SK_CRYPTO;
    if (check_sig && (!cr->sha1 || !cr->verify))
        return SK_CRYPTO;
    if (!k)
        return SK_KEY;
    r = parse_clear(s, n, &L);
    if (r != SK_OK)
        return r;
    if (!hb.bytes || hb.capacity < L.hs)
        return SK_SPACE;
    h = hb.bytes;
    h_used = L.hs;
    r = open_header(s, &L, k, cr, h, &M);
    if (r != SK_OK)
        goto fail;
    if (check_sig) {
        r = check_signature(h, &M, cr);
        if (r != SK_OK)
            goto fail;
    }
    for (i = 0; i < M.nsec; i++) {
        read_ent(h, &M, i, &E);
        if (E.calg == COMP_ZLIB)
            need_inflate = 1;
    }
    if (need_inflate && !cr->inflate) {
        r = SK_CRYPTO;
        goto fail;
    }
    if (M.max_stored && (!sb.bytes || sb.capacity < M.max_stored)) {
        r = SK_SPACE;
        goto fail;
    }
    if (!eb.bytes || L.extent > eb.capacity) {
        r = SK_SPACE;
        goto fail;
    }
    ext = (size_t)L.extent;
    elf = eb.bytes;
    e_used = ext;
    memset(elf, 0, ext);
    memcpy(elf, s + L.ehdr, EHDR_LEN);
    if (L.phnum)
        memcpy(elf + L.phoff, s + L.phdr, (size_t)L.phnum * PHDR_LEN);
    if (L.shnum && L.shdr_off)
        memcpy(elf + L.shoff, s + L.shdr_off, (size_t)L.shnum * SHDR_LEN);

    for (i = 0; i < M.nsec; i++) {
        uint8_t mac[20];
        size_t sz;
        int bad;

        read_ent(h, &M, i, &E);
        (void)check_ent(h, &L, &M, &E);       /* already validated: fills dest/out_len */
        sz = (size_t)E.size;
        if (sz > s_used)
            s_used = sz;
        memcpy(sb.bytes, s + (size_t)E.off, sz);
        if (E.ealg == ENC_CTR) {
            if (cr->cipher(cr->ctx, SK_CTR, h + M.keys + (size_t)E.kidx * ATTR_LEN,
                           h + M.keys + (size_t)E.iidx * ATTR_LEN, sb.bytes, sz)) {
                r = SK_CRYPTO;
                goto fail;
            }
        }
        if (cr->hmac_sha1(cr->ctx, h + M.keys + ((size_t)E.sidx + 2) * ATTR_LEN, sb.bytes, sz, mac)) {
            r = SK_CRYPTO;
            goto fail;
        }
        bad = !ct_equal(mac, h + M.keys + (size_t)E.sidx * ATTR_LEN, 20);
        sk_wipe(mac, sizeof mac);
        if (bad) {
            r = SK_INTEGRITY;
            goto fail;
        }
        if (E.type == SEG_SCEVER)
            continue;
        if (E.out_len == 0)
            continue;
        if (E.calg == COMP_ZLIB) {
            if (cr->inflate(cr->ctx, sb.bytes, sz, elf + (size_t)E.dest, (size_t)E.out_len)) {
                r = SK_INTEGRITY;
                goto fail;
            }
        } else {
            memcpy(elf + (size_t)E.dest, sb.bytes, sz);
        }
    }

    /* the rebuilt ELF's header and program headers must equal the clear copies */
    if (memcmp(elf, s + L.ehdr, EHDR_LEN) != 0 ||
        (L.phnum && memcmp(elf + L.phoff, s + L.phdr, (size_t)L.phnum * PHDR_LEN) != 0)) {
        r = SK_MISMATCH;
        goto fail;
    }
    wipe_buf(hb, h_used);
    wipe_buf(sb, s_used);
    *out_len = ext;
    return SK_OK;

fail:
    wipe_buf(hb, h_used);
    wipe_buf(sb, s_used);
    wipe_buf(eb, e_used);
    return r;
}

enum sk_result sk_decrypt(const uint8_t *self, size_t n, const struct sk_keys *keys, const struct sk_crypto *cr,
                          struct sk_buffer header, struct sk_buffer section, struct sk_buffer elf, size_t *written)
{
    size_t len = 0;
    enum sk_result r;

    if (written)
        *written = 0;
    r = decrypt_core(self, n, keys, cr, header, section, elf, &len, 0);
    if (r == SK_OK && !written) {
        wipe_buf(elf, len);
        return SK_FORMAT;
    }
    if (r == SK_OK)
        *written = len;
    return r;
}

/* ------------------------------------------------------------------ verify */

enum sk_result sk_verify(const uint8_t *original, size_t original_size, const uint8_t *candidate,
                         size_t candidate_size, const struct sk_keys *keys, const struct sk_crypto *cr,
                         const uint8_t *expected, size_t expected_size,
                         struct sk_buffer header, struct sk_buffer section, struct sk_buffer elf)
{
    struct sk_header a, b;
    struct clear L, C;
    uint8_t info[INFO_LEN];
    unsigned bad = 0, i;
    int differ;
    size_t len = 0;
    enum sk_result r;

    if (!cr || !cr->cipher || !cr->hmac_sha1 || !cr->sha1 || !cr->verify)
        return SK_CRYPTO;
    if (!keys)
        return SK_KEY;
    r = sk_inspect(original, original_size, &a);
    if (r != SK_OK)
        return r;
    r = sk_inspect(candidate, candidate_size, &b);
    if (r != SK_OK)
        return SK_INTEGRITY;                  /* the original is well formed: the candidate was altered */
    (void)parse_clear(original, original_size, &L);
    (void)parse_clear(candidate, candidate_size, &C);
    differ = a.revision != b.revision || a.auth_id != b.auth_id || a.vendor_id != b.vendor_id ||
             a.app_version != b.app_version;
    if (differ && C.appinfo == L.appinfo)
        return SK_MISMATCH;

    /* the keys must open the original */
    memcpy(info, original + L.info, INFO_LEN);
    if (cr->cipher(cr->ctx, SK_CBC_DECRYPT, keys->erk, keys->riv, info, INFO_LEN)) {
        sk_wipe(info, sizeof info);
        return SK_CRYPTO;
    }
    for (i = 0; i < 16; i++)
        bad |= (unsigned)(info[16 + i] | info[48 + i]);
    sk_wipe(info, sizeof info);
    if (bad)
        return SK_KEY;

    r = decrypt_core(candidate, candidate_size, keys, cr, header, section, elf, &len, 1);
    if (r == SK_FORMAT || r == SK_UNSUPPORTED || r == SK_KEY)
        r = SK_INTEGRITY;
    if (r != SK_OK)
        return r;
    if (differ) {
        /* a validly signed candidate whose identification header moved and differs */
        wipe_buf(elf, len);
        return SK_MISMATCH;
    }
    if (!expected || expected_size != len || memcmp(elf.bytes, expected, len) != 0) {
        wipe_buf(elf, len);
        return SK_MISMATCH;
    }
    return SK_OK;
}

/* ------------------------------------------------------------------ rewrap */

static size_t align16(size_t x)
{
    return (x + 15u) & ~(size_t)15u;
}

enum sk_result sk_rewrap(const uint8_t *tmpl, size_t n, const struct sk_keys *keys, const struct sk_crypto *cr,
                         const uint8_t *elf, size_t elf_size, struct sk_buffer candidate, size_t *written)
{
    struct clear L;
    struct meta M;
    struct ent E;
    enum sk_result r;
    uint8_t *h;
    size_t cap, used = 0, end, start, raw_len, stored, total;
    size_t clear_shdr = 0;      /* 1: a clear section header table follows the sections */
    uint8_t dg[20], sig[SIG_LEN];
    uint32_t i;

    if (written)
        *written = 0;
    if (!written)
        return SK_FORMAT;
    if (!cr || !cr->cipher || !cr->sha1 || !cr->hmac_sha1 || !cr->random || !cr->sign)
        return SK_CRYPTO;
    if (!keys)
        return SK_KEY;
    r = parse_clear(tmpl, n, &L);
    if (r != SK_OK)
        return r;
    if (!elf)
        return SK_FORMAT;

    /* the ELF must have the template's layout */
    if ((uint64_t)elf_size != L.extent)
        return SK_MISMATCH;
    if (memcmp(elf, tmpl + L.ehdr, EHDR_LEN) != 0)
        return SK_MISMATCH;
    if (L.phnum && memcmp(elf + L.phoff, tmpl + L.phdr, (size_t)L.phnum * PHDR_LEN) != 0)
        return SK_MISMATCH;

    cap = candidate.capacity;
    if (!candidate.bytes || cap < L.hs)
        return SK_SPACE;
    h = candidate.bytes;
    used = L.hs;
    r = open_header(tmpl, &L, keys, cr, h, &M);
    if (r != SK_OK)
        goto fail;

    /* is the template's section header table stored clear (not as a section)? */
    if (L.shnum && L.shdr_off) {
        clear_shdr = 1;
        for (i = 0; i < M.nsec; i++) {
            read_ent(h, &M, i, &E);
            if (E.type == SEG_SHDR && E.off == L.shdr_off)
                clear_shdr = 0;
        }
    }

    /* fresh metadata key and iv */
    if (cr->random(cr->ctx, h + L.info, 16) || cr->random(cr->ctx, h + L.info + 32, 16)) {
        r = SK_CRYPTO;
        goto fail;
    }

    end = L.hs;
    for (i = 0; i < M.nsec; i++) {
        uint8_t *q = h + M.segs + (size_t)i * SEG_HDR_LEN;
        const uint8_t *src;
        int compressed = 0;

        read_ent(h, &M, i, &E);
        (void)check_ent(h, &L, &M, &E);
        if (E.type == SEG_SCEVER) {
            r = SK_UNSUPPORTED;
            goto fail;
        }
        src = elf + (size_t)E.dest;
        raw_len = (size_t)E.out_len;
        start = (i == 0) ? end : align16(end);
        if (start > cap) {
            r = SK_SPACE;
            goto fail;
        }
        if (start > used)
            used = start;
        memset(h + end, 0, start - end);

        if (E.calg == COMP_ZLIB && cr->deflate && raw_len > 1) {
            size_t room = cap - start, lim = raw_len - 1, produced = 0;
            int dr;
            if (room < lim)
                lim = room;
            dr = cr->deflate(cr->ctx, src, raw_len, h + start, lim, &produced);
            if (start + lim > used)
                used = start + lim;
            if (dr == 0) {
                if (produced > lim) {
                    r = SK_CRYPTO;
                    goto fail;
                }
                if (produced < raw_len)
                    compressed = 1;
            } else if (dr != 1) {
                r = SK_CRYPTO;
                goto fail;
            }
            stored = compressed ? produced : raw_len;
        } else {
            stored = raw_len;
        }
        if (!compressed) {
            if (cap - start < raw_len) {
                r = SK_SPACE;
                goto fail;
            }
            memcpy(h + start, src, raw_len);
        }
        if (start + stored > used)
            used = start + stored;

        /* describe the new payload */
        wr64(q, (uint64_t)start);
        wr64(q + 8, (uint64_t)stored);
        wr32(q + 0x2C, compressed ? COMP_ZLIB : COMP_PLAIN);
        if (E.type == SEG_PHDR) {
            uint8_t *x = h + L.segext + (size_t)E.id * SEGEXT_LEN;
            wr64(x, (uint64_t)start);
            wr64(x + 8, (uint64_t)stored);
            wr32(x + 0x10, compressed ? COMP_ZLIB : COMP_PLAIN);
        } else if (E.type == SEG_SHDR && L.shdr_off == E.off) {
            wr64(h + 0x40, (uint64_t)start);
        }

        /* fresh HMAC key, digest over the stored plaintext, then fresh AES key/iv and encrypt */
        {
            uint8_t *slot = h + M.keys + (size_t)E.sidx * ATTR_LEN;
            if (cr->random(cr->ctx, slot + 2 * ATTR_LEN, 64) ||
                cr->hmac_sha1(cr->ctx, slot + 2 * ATTR_LEN, h + start, stored, slot)) {
                r = SK_CRYPTO;
                goto fail;
            }
        }
        if (E.ealg == ENC_CTR) {
            uint8_t *key = h + M.keys + (size_t)E.kidx * ATTR_LEN;
            uint8_t *iv = h + M.keys + (size_t)E.iidx * ATTR_LEN;
            if (cr->random(cr->ctx, key, 16) || cr->random(cr->ctx, iv, 16) ||
                cr->cipher(cr->ctx, SK_CTR, key, iv, h + start, stored)) {
                r = SK_CRYPTO;
                goto fail;
            }
        }
        end = start + stored;
    }

    if (clear_shdr) {
        size_t len = (size_t)L.shnum * SHDR_LEN;
        start = align16(end);
        if (start > cap || cap - start < len) {
            r = SK_SPACE;
            goto fail;
        }
        memset(h + end, 0, start - end);
        memcpy(h + start, elf + (size_t)L.shoff, len);
        wr64(h + 0x40, (uint64_t)start);
        end = start + len;
        if (end > used)
            used = end;
    }
    total = end;
    wr64(h + 0x18, (uint64_t)(total - L.hs));

    /* the ELF digest carried by the supplemental header table */
    if (L.supp_size) {
        size_t off = L.supp;
        for (;;) {
            uint32_t sz = rd32(h + off + 4);
            if (rd32(h + off) == 2 && sz == 0x40) {
                if (cr->sha1(cr->ctx, elf, elf_size, h + off + 0x24)) {
                    r = SK_CRYPTO;
                    goto fail;
                }
            }
            if (rd64(h + off + 8) == 0)
                break;
            off += sz;
        }
    }

    /* signature input length, then sign the plaintext header */
    if (M.body_end > L.hs - SIG_LEN) {
        r = SK_FORMAT;
        goto fail;
    }
    wr64(h + M.c, (uint64_t)M.body_end);
    if (cr->sha1(cr->ctx, h, M.body_end, dg) || cr->sign(cr->ctx, dg, sig)) {
        r = SK_CRYPTO;
        goto fail;
    }
    memcpy(h + M.body_end, sig, SIG_LEN);
    if (cr->verify && cr->verify(cr->ctx, dg, h + M.body_end)) {
        r = SK_CRYPTO;
        goto fail;
    }

    /* encrypt the metadata, then the root header */
    if (cr->cipher(cr->ctx, SK_CTR, h + L.info, h + L.info + 32, h + M.c, L.hs - M.c) ||
        cr->cipher(cr->ctx, SK_CBC_ENCRYPT, keys->erk, keys->riv, h + L.info, INFO_LEN)) {
        r = SK_CRYPTO;
        goto fail;
    }
    sk_wipe(dg, sizeof dg);
    sk_wipe(sig, sizeof sig);
    *written = total;
    return SK_OK;

fail:
    sk_wipe(dg, sizeof dg);
    sk_wipe(sig, sizeof sig);
    wipe_buf(candidate, used);
    return r;
}

/* ------------------------------------------------------------------ patch words */

enum sk_result sk_patch_words(uint8_t *elf, size_t n, const uint8_t expected_sha256[32],
                              const struct sk_word *words, size_t count, const struct sk_crypto *cr)
{
    uint8_t dg[32];
    size_t i;
    int same;

    if (!cr || !cr->sha256)
        return SK_CRYPTO;
    if (!elf || !expected_sha256)
        return SK_FORMAT;
    if (cr->sha256(cr->ctx, elf, n, dg))
        return SK_CRYPTO;
    same = ct_equal(dg, expected_sha256, sizeof dg);
    sk_wipe(dg, sizeof dg);
    if (!same)
        return SK_UNKNOWN_BASE;
    if (count && !words)
        return SK_GUARD;
    for (i = 0; i < count; i++) {
        size_t off = words[i].offset;
        if (off % 4u != 0 || n < 4 || off > n - 4)
            return SK_GUARD;
        if (i > 0 && off < words[i - 1].offset + 4)   /* sorted and disjoint */
            return SK_GUARD;
        if (rd32(elf + off) != words[i].original)
            return SK_GUARD;
    }
    for (i = 0; i < count; i++)
        wr32(elf + words[i].offset, words[i].replacement);
    return SK_OK;
}
