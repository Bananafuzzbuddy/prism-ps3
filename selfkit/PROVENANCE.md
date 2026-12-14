# Provenance log (clean-room selfkit)

Every URL and file opened by the implementer, with what was used from it.

| # | Source | Used for |
|---|---|---|
| 1 | `lr\netemu\selfkit_cr\SPEC.md` | The task, the interface, the required behaviour and the test command. |
| 2 | https://www.psdevwiki.com/ps3/Certified_File | Certified File header, Encryption Root Header, Certification Header, Segment Certification Header, Attributes layout (HMAC-SHA1 hash 0x20 + key 0x40, then AES key/iv), signature placement and the "signature over decrypted data up to sign_offset" rule. Extract: `docs/Certified_File.md`. |
| 3 | https://www.psdevwiki.com/ps3/SELF_-_SPRX | Extended Header, Program Identification Header, ELF64 headers, Segment Extended Header, Version Header, Supplemental Header Table (type 2 = ELF SHA-1 digest at data+0x14). Extract: `docs/SELF_-_SPRX.md`. |
| 4 | `lr\netemu\backup\flash_before_ne_console_20261202_233848.self` (BYTES, clear header only, via `probe/probe_hdr.py`, `probe/probe_layout.py`) | Header layout as data: header length 0x600, root header at 0x20 + ext size, CTR region runs to the header length, section alignment 0x10, zero gaps, clear shdr table after the last section, file_size = total - header length. |
| 5 | `lr\netemu\out_ne19bench\ps2_netemu_ne.self` (BYTES, same probes) | Same; which clear fields change on a re-wrap (file_size, shdr offset, segment ext offsets/sizes, ELF digest). |

| 6 | `lr\netemu\selfkit_cr_harness\run_cr.sh` | RUN only (never read), per SPEC section 5. Output read: verdict lines only. |

Own files written for testing: `probe/probe_hdr.py`, `probe/probe_layout.py`, `test/selftest.c` (OpenSSL/zlib
provider + synthetic files, all written by the implementer). Generic references used from memory only: ELF64
(Elf64_Ehdr/Elf64_Phdr field offsets), AES/SHA-1/HMAC/zlib provider APIs (OpenSSL EVP, zlib `compress`/`inflate`).

Nothing else was opened. No source code of any SELF/SCE tool was read, locally or online.
