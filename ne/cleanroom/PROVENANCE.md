# Provenance: ne_net.c, ne_limg.c, ne_limg.h (ne55rel clean-room)

Sources opened while writing these files (nothing else was read):

- `lr/netemu_rel/cleanroom/NET_SPEC.md`: the whole specification (interface, init order, log strings, descriptor
  layout, LIMG layout, build/test steps).
- `lr/netemu_rel/cleanroom/carry_records.c`, `carry_rx.c`, `carry_wifi.c`, `carry_wifiprobe_block.c`: copied in as
  given (records block at its place in ne_net_init, RX at the end, wifi helpers above ne_net_init, probe block in init).
- `lr/netemu_rel/src/ne_net.h`, `ne.h`, `ne_libc.h`, `lr.h`: headers (types, NE_FRAME_MAX / NE_RX_N, lr_log, lr_tb).
- `lr/netemu_rel/src/ne_hv.S`: ne_hvcall register convention (regs[0..7] in and out).
- `lr/netemu_rel/src/ne_smap.c` (first 20 lines only): to see the NE_HOST / ne_libc.h include convention.
- `lr/netemu_rel/build_ne.sh`: module list (edited: ne_limg added to compile loop and link line).
- RFC 791 (IPv4 header and checksum), RFC 768 (UDP), IEEE 802.1Q (tag layout), from the spec's description and
  general knowledge; no document was fetched.

Not opened: any file listed in NET_SPEC.md section 0 (old ne_net.c, backups, out*/ copies, lr/tree*, src_ref,
ref_private, cobra_standin.h, debug.c, lr_net.c, any Cobra source, mod_main.c, the test tools' source).
Test tools were only run. No online source was consulted.

## Part 2: NE_ENTRY / NE_ENTRY_LR in src/ne_entry.h

Sources opened:
- `lr/netemu_rel/cleanroom/ENTRY_SPEC.md`: the specification.
- `lr/netemu_rel/src/ne_entry.h`: the file edited (old macro already removed by the integrator; the rest kept).
- `lr/netemu_rel/src/ne_hv.S` (already listed above): the `.opd` descriptor layout (`.quad code,.TOC.@tocbase,0`)
  and the stdu / std r2,40(1) frame pattern.
- 64-bit PowerPC ELF ABI v1 (function descriptors, TOC in r2, linkage area), and GNU as / gcc behaviour
  (`bcl 20,31`, `@ha` / `@l` of `sym - label` as REL16, top-level `asm`), from general knowledge; nothing fetched.

Not opened: any other ne_entry.h, any ps2emu.h, any Cobra / ps2emu stage source.

## Part 3: ne_net_chan / ne_net_chan_r (2026-12-15, Wi-Fi port)

Opened: src/ne_net.c, src/ne_net.h (only the regions around ne_net_wifiprobe and the get_channel call).
Changed: src/ne_net.h gained two extern declarations (ne_net_chan_r, ne_net_chan). src/ne_net.c gained their definitions
(.data, initial 1 and 0) and two assignments right after the existing GET_CHANNEL lv1 call in ne_net_init. No behaviour,
call order or log text changed.
Not opened: cleanroom/NET_SPEC.md, cleanroom/carry_*.c, src/ne.h, src/ne_libc.h, src/lr.h, src/ne_hv.S, and anything outside
the listed files (no other lr/ folder, no Cobra or online source).
