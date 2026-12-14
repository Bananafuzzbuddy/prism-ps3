/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
/*
 * selfkit: read, decrypt, rebuild and re-sign PS3 SCE/SELF files.
 * Written from public format documentation (psdevwiki.com); see README.md and PROVENANCE.md.
 * C99, no allocation, no I/O. All multi-byte fields are read and written byte by byte (endian-neutral).
 */
#ifndef SELFKIT_H
#define SELFKIT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum sk_result { SK_OK, SK_FORMAT, SK_UNSUPPORTED, SK_SPACE, SK_KEY, SK_CRYPTO,
                 SK_INTEGRITY, SK_MISMATCH, SK_UNKNOWN_BASE, SK_GUARD };      /* 0..9 in this order */

struct sk_keys { uint8_t erk[32], riv[16]; };   /* the loader keyset for the metadata-info block */

enum sk_cipher { SK_CBC_DECRYPT, SK_CBC_ENCRYPT, SK_CTR };

struct sk_crypto {                                /* the caller's crypto provider; members in THIS order */
    void *ctx;
    int (*cipher)(void *ctx, enum sk_cipher mode, const uint8_t *key, const uint8_t *iv, uint8_t *data, size_t len);
    int (*sha1)(void *ctx, const uint8_t *p, size_t n, uint8_t out[20]);
    int (*sha256)(void *ctx, const uint8_t *p, size_t n, uint8_t out[32]);
    int (*hmac_sha1)(void *ctx, const uint8_t key[64], const uint8_t *p, size_t n, uint8_t out[20]);
    int (*inflate)(void *ctx, const uint8_t *in, size_t n, uint8_t *out, size_t out_size);
    int (*deflate)(void *ctx, const uint8_t *in, size_t n, uint8_t *out, size_t cap, size_t *produced);
    int (*random)(void *ctx, uint8_t *p, size_t n);
    int (*sign)(void *ctx, const uint8_t digest[20], uint8_t sig[42]);
    int (*verify)(void *ctx, const uint8_t digest[20], const uint8_t sig[42]);
};

struct sk_header { uint64_t auth_id, app_version; uint32_t vendor_id; uint16_t revision; size_t header_size; };
struct sk_buffer { uint8_t *bytes; size_t capacity; };
struct sk_word   { size_t offset; uint32_t original, replacement; };

enum sk_result sk_inspect(const uint8_t *self, size_t n, struct sk_header *out);
enum sk_result sk_decrypt(const uint8_t *self, size_t n, const struct sk_keys *, const struct sk_crypto *,
                          struct sk_buffer header, struct sk_buffer section, struct sk_buffer elf, size_t *written);
enum sk_result sk_rewrap(const uint8_t *tmpl, size_t n, const struct sk_keys *, const struct sk_crypto *,
                         const uint8_t *elf, size_t elf_size, struct sk_buffer candidate, size_t *written);
enum sk_result sk_verify(const uint8_t *original, size_t original_size, const uint8_t *candidate,
                         size_t candidate_size, const struct sk_keys *, const struct sk_crypto *,
                         const uint8_t *expected, size_t expected_size,
                         struct sk_buffer header, struct sk_buffer section, struct sk_buffer elf);
enum sk_result sk_patch_words(uint8_t *elf, size_t n, const uint8_t expected_sha256[32],
                              const struct sk_word *words, size_t count, const struct sk_crypto *);
void sk_wipe(void *p, size_t n);

#ifdef __cplusplus
}
#endif

#endif /* SELFKIT_H */
