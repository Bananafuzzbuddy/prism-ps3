# NE_ENTRY: clean-room spec (ne55rel, part 2)

Same clean-room rules as NET_SPEC.md section 0, plus: do not open any `ne_entry.h` other than the one in
`lr/netemu_rel/src/` (whose old macro has been removed), any `ps2emu.h`, or any Cobra / ps2emu stage source.
Allowed: this spec, the 64-bit PowerPC ELF ABI v1 (public), GNU as / gcc docs. Add what you used to
`cleanroom/PROVENANCE.md`. Licence header: as in NET_SPEC.md (`ne_entry.h` keeps a short file comment; put
`/* SPDX-License-Identifier: GPL-3.0-or-later */` first).

## The problem

NE is linked as one image (64-bit PowerPC, ELF ABI v1: function descriptors in `.opd`, TOC pointer in r2,
`.TOC.@tocbase`; the linker script defines `__toc`). Some NE functions are entered DIRECTLY by foreign code (a
patched `bl` in Sony's emulator, or another payload's long jump) with the foreign code's r2, not ours. Also: the image
may execute at an address other than its link-time address (it is copied into place), so r2 must be computed from
the code's own run-time position, not loaded from a stored absolute value.

## What to write (in `lr/netemu_rel/src/ne_entry.h`, where the marker `/* NE_ENTRY_X: clean-room, see ENTRY_SPEC.md */` is)

`#define NE_ENTRY(ret, name, args)` and `#define NE_ENTRY_LR(ret, name, args)`. Usage (already in ldr.c, don't
change it):

```c
NE_ENTRY(int, ne_tr_open_iso, (int unk, char *path))
{ ...body using globals, calling other module functions... }
NE_ENTRY_LR(int, ne_tr_usleep, (u64 us, u64 lr))
{ ...body; `lr` = the address the foreign caller will return to... }
```

The macro expands to: (a) a global function `name` (with its `.opd` descriptor, so `&name` is a normal function
pointer, and also a plain code label the foreign `bl` can target), written in assembly (top-level `asm`), and
(b) the declarations `ret name args;` and `ret _##name args` so the following `{...}` block becomes the C function
`_name` (the body).

`name`'s code must:
1. Keep the foreign caller's r2 and return address safe for the duration (the body follows the normal ABI and may
   use its own stack frame below the current r1; it must not clobber what you saved).
2. Set r2 to NE's own TOC pointer, computed position-independently: the link-time value of `__toc`, plus
   (run-time address of some instruction in this wrapper − that instruction's link-time address).
3. Call `_name` with r3..r10 exactly as received (all arguments pass through untouched).
   NE_ENTRY_LR only: r4 = the return address `name` was entered with (the foreign caller's LR) instead.
   NE_ENTRY_LR is used only for one-argument bodies (r4 is free).
4. On return: restore the caller's r2 and return address, keep r3 (the result), return to the caller.
5. No other registers need preserving beyond what the ABI already guarantees across the `_name` call
   (non-volatiles are preserved by `_name` itself).

Constraints: no relocations that need run-time fix-up (the image is not relocated; use `@high`/`@l` or `@ha`/`@l`
of link-time symbols and PC-relative arithmetic). Each macro use must be self-contained (unique local labels per
`name`, e.g. `.L.name`). Keep `ne_fdesc`, `NE_FN` and the comments around them as they are.

## Test

Build + `ne_patch.py pack` as in NET_SPEC.md section 7, then run (RUN ONLY) `tools/ne_tests.py`,
`tools/ne_tests_usl.py`, `tools/ne_tests_rel.py`, `tools/ne_tests_pm.py`, `tools/ne_tests_multi.py`: all PASS.
The stand-in executes the real PowerPC code, including foreign-r2 entry into these wrappers at a run-time
address different from the link address.
