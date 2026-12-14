# selfkit (clean-room) — specification for the implementer

Owner: Bananafuzzbuddy (Prism). Licence of everything you write here: **GPL-3.0-or-later**, header
`/* SPDX-License-Identifier: GPL-3.0-or-later */` + `/* Copyright (C) 2026 The Prism authors */`.
Written 2026-12-05 by the spec writer (Claude lr-37), who has seen the old implementation and therefore
does NOT write code. You write all code, from public format documentation only.

## 0. Clean-room rules (binding)

You may read:
- psdevwiki.com pages on the SCE / SELF format (start: https://www.psdevwiki.com/ps3/SELF_-_SPRX and
  https://www.psdevwiki.com/ps3/Certified_File; follow links on those pages within psdevwiki), and the PS3
  developer wiki mirrors of the same pages (playstationdev.wiki).
- Generic standards: the ELF64 specification, FIPS 186 / SEC 1 (ECDSA), FIPS 197 (AES), RFC 2104 (HMAC),
  RFC 1950/1951 (zlib/deflate), zlib's manual.
- This SPEC.md, and the BYTES of the two real files named in section 5 (data, not code).

You must NOT open, read, search or fetch, locally or online:
- anything under `<project>\lr\netemu\selfkit\` (the old implementation),
  `...\lr\netemu\selfkit_cr_harness\` (the tester's harness; you may RUN `run_cr.sh`, never read it),
  `...\lr\netemu\codex\` (except the one-line `HARNESS scratch` name the harness prints; never open files there),
  `...\re\tools\selfdec.py`, `...\lr\netemu\tools\ne_patch.py`, `...\lr\netemu\pc_kit\`, `...\src\rip_ref\`,
  `...\ps3tools\` (scetool and its data);
- the source code of scetool, any scetool fork, RPCS3, ps3tools, make_self, unself, ManaGunZ, or any other
  SELF/SCE implementation. psdevwiki prose and tables are fine; if a psdevwiki page embeds a large code
  listing from such a tool, do not copy from it.

Keep a provenance log: `PROVENANCE.md` in this folder, listing every URL and file you opened, with one line on
what you used from it. If you open something forbidden by accident, stop and say so in your report.
No key values ever: you never need or see keys; the harness supplies them at run time.

## 1. Files to produce (in `lr\netemu\selfkit_cr\`)
- `selfkit.h`, `selfkit.c`: C99, no allocation, no I/O, only `<stddef.h> <stdint.h> <string.h>`. Must build
  warning-free with `gcc -std=c99 -O2 -Wall -Wextra -Werror` and be endian-neutral (it will run on the PS3's
  big-endian PPU as well as x86): read/write every multi-byte field with explicit byte operations; never cast a
  struct onto a buffer.
- `README.md`: what it is, the licence, and a clean-room statement naming the sources used.
- `PROVENANCE.md` (above).

## 2. The interface (names, types and order are FIXED: the test suites compile against them)

```c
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
```

Callback contract (all return 0 on success, non-zero on failure):
- `cipher`: AES, in place, no padding. CBC modes use a 32-byte key (AES-256) and 16-byte IV; `SK_CTR` uses a
  16-byte key (AES-128) and a 16-byte initial counter block.
- `hmac_sha1`: HMAC-SHA1 with a 64-byte key.
- `inflate`: zlib-framed; must consume the whole input and produce exactly `out_size` bytes, else fail.
- `deflate`: zlib-framed; returns 0 and `*produced` on success, 1 if `cap` is too small, negative on error.
  May be NULL: then nothing is compressed.
- `random`: fresh random bytes.
- `sign` / `verify`: ECDSA over the given SHA-1 digest; the signature is r then s, each 21 bytes big-endian.
  The provider owns the curve and keys. `verify` returns 0 only for a valid signature.

## 3. Required behaviour

General: never read outside `[self, self + n)` or write outside a buffer's capacity; every input truncated at
ANY length must be rejected (non-OK) with `*written == 0`; on every error set `*written = 0` and wipe any output
buffer you wrote into; caller buffers may be reused across calls; all spans are disjoint.
Supported subset: SCE header type SELF, key revision / version as in the inputs, ELF64 big-endian, encrypted LV2
SELF, sections hashed with HMAC-SHA1 and either encrypted (AES-CTR) or plain, either zlib-compressed or raw.
Anything else: `SK_UNSUPPORTED`. Malformed structure: `SK_FORMAT`. Buffer too small: `SK_SPACE`.

- `sk_inspect`: parse the clear headers (no keys). `revision` = the SCE header's key revision; `header_size` =
  the SCE header's header length; `auth_id`, `vendor_id`, `app_version` from the application info.
- `sk_decrypt`: decrypt the metadata-info block (AES-256-CBC with `erk`/`riv`); if its padding is not all zero
  the key is wrong: `SK_KEY`. Decrypt the metadata (AES-128-CTR with the key/iv from the info block); validate
  every count, offset and index against the header and file sizes. For each section: decrypt if encrypted,
  check its HMAC-SHA1 (mismatch: `SK_INTEGRITY`), inflate if compressed (failure: `SK_INTEGRITY`). Rebuild the ELF:
  ELF header and program headers from the SELF's clear copies, every section at its ELF file offset, the section
  header table (stored clear in the SELF, or as a section), and zero-fill every gap. The rebuilt ELF's header and
  program headers must equal the clear copies (`SK_MISMATCH` otherwise). Does NOT check the signature.
  `header` scratch holds `header_size` bytes; `section` scratch holds the largest stored section.
- `sk_rewrap`: build a new SELF for `elf` using `tmpl` as the template. Requires `cipher`, `sha1`, `hmac_sha1`,
  `random` and `sign` (missing: `SK_CRYPTO`, `*written = 0`); `verify` if present must accept the new signature.
  - Keep the template's header size, application info, ELF/program header copies, section policy (which
    sections are encrypted / compressible) and every clear field that does not describe the new payload.
    The ELF must have the same layout as the template's (same program/section header counts and placement;
    else `SK_MISMATCH`).
  - Fresh per-file material from `random`: the metadata key/iv, and per section the AES key/iv and the HMAC key.
  - Compression: for each section the template compresses, deflate it and keep the compressed form only if it is
    SMALLER than the raw data; otherwise store raw (and mark it raw everywhere the format records it).
  - Recompute everything that describes the payload: section offsets/sizes in every table that records them,
    compression flags, HMAC digests, the SHA-1 digest of the ELF that the control information carries, and the
    metadata header's signature input length.
  - Place sections contiguously after the header in template order, and any clear section-header table after them,
    exactly as the format and the reference file (section 5) show.
  - Sign: SHA-1 over the header bytes from 0 to the signature offset, with the METADATA IN PLAINTEXT, passed to
    `sign`; the 42-byte result goes at the signature offset. Then encrypt the metadata (CTR) and the info block
    (CBC encrypt).
  - Fact to match the reference (zlib's `compress()`): use zlib's DEFAULT compression level in the host
    provider; your code must not assume a level (the provider decides).
- `sk_verify`: `SK_MISMATCH` unless `revision`, `auth_id`, `vendor_id` and `app_version` match between
  original and candidate. Decrypt the candidate as `sk_decrypt` does, AND check the signature (SHA-1 of the
  plaintext header up to the signature offset, via `verify`; bad: `SK_INTEGRITY`; `sha1`/`verify` missing:
  `SK_CRYPTO`). The rebuilt ELF must equal `expected` (else `SK_MISMATCH`). Any changed byte of a section's
  ciphertext or of the clear signed header must give `SK_INTEGRITY`.
- `sk_patch_words`: SHA-256 of the whole buffer must equal `expected_sha256`, else `SK_UNKNOWN_BASE`. Words must
  be sorted by offset, disjoint, 4-byte aligned, inside the buffer, and each current big-endian value must equal
  `original`; any violation: `SK_GUARD`. On any failure the buffer is unchanged; on success every word is set to
  `replacement` (big-endian).
- `sk_wipe`: zero memory in a way the compiler cannot remove.

## 4. Facts established outside any code (bench and data, 2026-12-05)
- Sony's own netemu SELF's signature verifies when the digest is SHA-1 over the header up to the signature
  offset with the metadata in plaintext (as section 3 says).
- The reference SELF (section 5) is what the console accepted; a candidate with the same length and the same
  structure (all clear bytes, metadata header and entries, optional headers, and the SHA-1 of every decrypted
  stored section) also ran on the console. Only key material, nonce, HMAC digests and ciphertext may differ.

## 5. How you are tested (run it; do not read it)
```
wsl.exe --exec bash "<project>/lr/netemu/selfkit_cr_harness/run_cr.sh"
```
It copies your `selfkit.c/.h` into a scratch tree, builds and runs a synthetic suite (14 checks) and a real
suite against the console's real netemu files, and prints only verdict lines. **Done = `23 passed, 0 failed`
and `HARNESS exit 0`.** Run at most one harness at a time (it takes a few minutes; CPU is shared).
Real files you may examine as DATA (clear parts only; you have no keys, and need none to see the layout):
- template: `<project>\lr\netemu\backup\flash_before_ne_console_20261202_233848.self`
- reference re-wrap of a patched ELF (the target structure): `...\lr\netemu\out_ne19bench\ps2_netemu_ne.self`
Never copy these files anywhere, and never print more than header fields from them.
