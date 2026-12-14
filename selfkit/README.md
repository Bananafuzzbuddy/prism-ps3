# selfkit (clean-room)

A small C99 library that reads, decrypts, rebuilds and re-signs PS3 SCE/SELF files, for Prism.

- `selfkit.h`, `selfkit.c`: the library. No allocation, no I/O, only `<stddef.h> <stdint.h> <string.h>`.
  Every multi-byte field is read and written byte by byte, so it runs unchanged on the big-endian PPU and
  on x86. All cryptography (AES, SHA-1/256, HMAC-SHA1, zlib, randomness, ECDSA) comes from a caller-supplied
  provider (`struct sk_crypto`); the library holds no keys.
- Entry points: `sk_inspect` (clear headers), `sk_decrypt` (rebuild the ELF), `sk_rewrap` (build a new signed
  SELF for an ELF using an existing SELF as the template), `sk_verify` (decrypt a candidate, check its signature
  and compare the ELF), `sk_patch_words` (guarded big-endian word patches on a known ELF), `sk_wipe`.
- Supported subset: SCE version 2, category SELF, extended header version 3, ELF64 big-endian, encrypted
  (not fake) SELFs with an ECDSA160-signed header, sections hashed with HMAC-SHA1, AES-128-CTR or plain,
  zlib or raw. Anything else returns `SK_UNSUPPORTED`.
- `test/selftest.c`: the implementer's own round-trip test (OpenSSL + zlib provider, synthetic files).
- `probe/`: small scripts that print clear header fields of the reference files (no key material).

## Licence

GPL-3.0-or-later. Copyright (C) 2026 The Prism authors.

## Clean-room statement

This code was written without reading the source of any SELF/SCE tool (scetool and forks, RPCS3, ps3tools,
make_self, unself, ManaGunZ, selfdec.py, ne_patch.py, or the earlier Prism implementation). The format was
taken only from the public documentation on psdevwiki.com:

- https://www.psdevwiki.com/ps3/Certified_File
- https://www.psdevwiki.com/ps3/SELF_-_SPRX

together with the project's `SPEC.md` and the clear header bytes of two SELF files examined as data.
Generic algorithms (AES, SHA-1, HMAC, zlib, ECDSA) are supplied by the caller. `PROVENANCE.md` lists every
source opened, and `docs/` keeps extracts of the documentation used.
