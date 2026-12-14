# NE network + LIMG: clean-room spec (ne55rel)

You are writing two C files for NE, a module that runs inside Sony's PS2 emulator `ps2_netemu` on a PS3
(64-bit PowerPC, big-endian, freestanding C, no libc beyond `ne_libc.h`: memcpy/memset/memcmp/strlen).
The project is licensed **GPL-3.0-or-later**. Your files start with
`/* SPDX-License-Identifier: GPL-3.0-or-later */` and `/* Copyright (C) 2026 The Prism authors */`.

## 0. Clean-room rules (strict)

You must NOT open, read, grep or search any of these. Running a listed tool is allowed; reading its source is not.
- `lr/netemu/src/ne_net.c`, `lr/netemu/backup/ne_net_c_*`, any `ne_net.c` under `lr/netemu/out*/`, `lr/netemu_rel/out*/`.
- Anything under `lr/tree*/` (all of them), `lr/netemu/src_ref/`, `lr/vshplug/ref_private/`, `lr/app*/host/cobra_standin.h`.
- Any file named `debug.c` or `lr_net.c` anywhere, any Cobra / "cobra" source anywhere, on disk or online.
- `lr/netemu_rel/src/mod_main.c` lines near `limg` (you don't need that file at all).
- The test tools' source: `tools/ne_harness.py`, `tools/ne_tests*.py`. RUN them only; read only their PASS/FAIL output.

Allowed: this spec; the files in `lr/netemu_rel/cleanroom/carry_*.c` (copy them in as given);
`lr/netemu_rel/src/` headers (`ne.h`, `ne_libc.h`, `lr.h`, `ne_net.h`, `ne_dev9.h`, ...); `src/ne_hv.S`;
the public Linux kernel source `drivers/net/ethernet/toshiba/ps3_gelic_net.{c,h}` and
`arch/powerpc/include/asm/lv1call.h` (GPL-2.0-or-later; online); psdevwiki.com (PS3 hypervisor calls, repository);
RFC 791 / 768 / IEEE 802.1Q. Log every source you open in `cleanroom/PROVENANCE.md` (path or URL, what you used).

## 1. Deliverables

1. `lr/netemu_rel/src/ne_net.c`: the whole file, implementing `src/ne_net.h` exactly (do not change the header).
   The current `src/ne_net.c` is a stub; overwrite it.
2. `lr/netemu_rel/src/ne_limg.c` + `src/ne_limg.h`: section 6.
3. `cleanroom/PROVENANCE.md`.
4. Build and test (section 7); report the results.

## 2. Environment facts

- Hypervisor calls: `s64 ne_hvcall(u64 n, u64 *regs)` (src/ne_hv.S). `regs[0..7]` go in as the call's 8 arguments
  and come back holding what lv1 returned in those registers; **outputs 1 and 2 of a call are `regs[1]` and
  `regs[2]`**. The return value is lv1's status (0 = ok).
- Logging: `lr_log(fmt, ...)` (printf subset: %d %u %x %lx %ld %s %02x). Time: `lr_tb()` = timebase ticks,
  `LR_TB_PER_MS` ticks per ms.
- `.bss` is nearly full. Big statics are fine only where this spec says so (the DMA block below is in .bss today
  and must stay where the linker puts it; do NOT move it to .data). New small statics: use
  `__attribute__((section(".data")))`.
- DMA addresses: the module's memory is identity-mapped for DMA purposes: the "LPAR address" of any module static
  equals its effective address (cast pointer to u64), **only** inside `0x800000 <= ea < 0x3200000`.

## 3. Shared state (names are fixed: the carry-over code uses them)

```c
#define HV_REPO 91 / HV_OPEN 170 / HV_DMA_ALLOC 174 / HV_DMA_FREE 175 / HV_DMA_MAP 176
#define HV_TX_START 187 / HV_TX_STOP 188 / HV_RX_START 189 / HV_RX_STOP 190
#define HV_IRQ_STATUS 191 / HV_IRQ_MASK 193 / HV_NET_CTRL 194
#define WLAN_IRQ_BITS 0xc0000000ULL
#define GET_MAC 1, GET_PORT 2, GET_VLAN 4, GET_CHANNEL 6, WLAN_POST 9, WLAN_RESULT 10, WLAN_EVENT 11
#define EURUS_GET_COMMON_CFG 6, EURUS_GET_RSSI_CFG 11
#define VLAN_TX_ETH0 2, VLAN_RX_ETH0 0x12
/* descriptor status, Linux ps3_gelic_net.h names in brackets */
#define D_CARDOWNED 0xa0000000u  /* [GELIC_DESCR_DMA_CARDOWNED] */
#define D_STAT_MASK 0xf0000000u  /* the top 4 bits = descriptor state */
#define D_TX_IKE    0x00080000u  /* [GELIC_DESCR_TX_DMA_IKE] */
#define D_TX_TAIL   0x00040000u  /* [GELIC_DESCR_TX_DMA_FRAME_TAIL] */
#define D_FRAME_END 0x40000000u  /* [GELIC_DESCR_DMA_FRAME_END] */
#define D_NOT_IN_USE 0xb0000000u /* [GELIC_DESCR_DMA_NOT_IN_USE] */
#define D_RX_CHAIN_END 0x00000002u
```
- `typedef struct { volatile u32 buf_addr, buf_size, next, cmd_status, result_size, valid_size, data_status,
  data_error; } __attribute__((aligned(32))) gdesc;` (the hardware descriptor, all fields big-endian u32 = native).
- The DMA block, one static, page aligned, in this field order:
  `typedef struct { gdesc tx; gdesc rx[NE_RX_N]; u8 txbuf[NE_FRAME_MAX] aligned(128); u8 rxbuf[NE_RX_N][NE_FRAME_MAX] aligned(128); } netblk;`
  `static netblk blk __attribute__((aligned(4096)));`
- `ne_net_state ne_net;` (header) and `int ne_net_wifiprobe __attribute__((section(".data")));`
  `static volatile u64 wl_irq_status __attribute__((section(".data"), aligned(64)));`
- `static u64 bus_base;` = the DMA bus address of `blk`. `static u32 rx_next;`
- Helpers the carry-over code calls (you write them):
  - `static s64 hv(u64 n, u64 a0, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5, u64 *o1, u64 *o2)`: one call with six
    arguments (the rest 0); stores outputs 1 / 2 through o1 / o2 when non-NULL; returns the status.
  - `static u32 bus_of(const void *p)`: the bus address of a byte inside `blk` = bus_base + offset in blk.

## 4. ne_net_init(src_ip, port) -> 0 or a negative code

Zero `ne_net`; set ip, port; `vlan_tx = -1`. Then in this order:
1. **Find the device** through the hypervisor repository (lv1 91 `read_repository_node(lpar_id, key1, key2, key3,
   key4)` with lpar_id 1; output 1 = the value). Key strings are packed big-endian, left-aligned in a u64, NUL padded
   (so "type" = 0x7479706500000000). For bus index b = 0..9: key1 = 0x62757300 + b ("bus" packed into the low
   32 bits, plus b); read key2 = "type", "id", "num_dev" (key3 = key4 = 0). Skip the bus if any read fails. For
   device d = 0 .. min(num_dev, 32) - 1: key2 = "dev" packed + d, key3 = "type" then "id"; skip on failure. The
   first device whose type is **3** (gelic) wins: `ne_net.bus` = that bus's "id" value, `ne_net.dev` = that
   device's "id" value. None: log `net: no gelic device in the repository\n`, return -1.
2. **Open**: lv1 170 `open_device(bus, dev, 0)`. Log `net: gelic bus %d dev %d, open -> %lx\n` (status). A non-zero
   status is NOT an error (may mean already open); continue.
3. Paste `cleanroom/carry_records.c` here (its #defines go at file scope).
4. **Range check**: size = sizeof(blk) rounded up to 4096. If `blk` does not lie wholly inside
   [0x800000, 0x3200000): log `net: block %lx is outside ra_data_rw; no DMA\n` (its address), return -2.
   `ne_net.lpar` = address of blk.
5. **DMA**: lv1 174 `allocate_device_dma_region(bus, dev, size, 12 /* 4 KB pages */, 0)` -> output 1 = bus_base.
   Failure: log `net: dma alloc %lx\n` (status), return -3. lv1 176 `map_device_dma_region(bus, dev, lpar,
   bus_base, size, 0xf800000000000000)`. Failure: log `net: dma map lpar %lx -> %lx\n` (lpar, status), lv1 175
   `free_device_dma_region(bus, dev, bus_base)`, return -4.
6. **MAC**: lv1 194 `net_control(bus, dev, GET_MAC, 0, 0, 0)`. Failure: log `net: get mac %lx\n`, return -5. The MAC
   is the low 48 bits of output 1, most significant byte first (Linux: `v1 <<= 16`, then the 6 high bytes).
7. **VLAN / port**: `net_control(GET_VLAN, VLAN_TX_ETH0)` ok -> `vlan_tx` = output 1; `GET_VLAN, VLAN_RX_ETH0`
   ok -> `vlan_rx`; `GET_PORT, VLAN_TX_ETH0` ok -> `port_status`. Failures leave the defaults (-1 / 0 / 0) silently.
8. Paste `cleanroom/carry_wifiprobe_block.c` here (it calls `wifi_cmd_probe()` from carry_wifi.c; put
   carry_wifi.c's functions above ne_net_init).
9. Zero the whole of `blk`; prepare the datagram header (section 5); `ne_net.up = 1`; log exactly
   `net: up: lpar %lx bus %lx mac %02x:%02x:%02x:%02x:%02x:%02x vlan tx %d rx %d port %lx\n`
   (lpar, bus_base, mac[0..5], vlan_tx, vlan_rx, port_status). Return 0.

## 5. Sending

**`int ne_net_tx(frame, len)`** is called from two contexts that can interrupt each other on one CPU: make it
exclusive by turning external interrupts off (MSR bit 0x8000, `mfmsr` / `mtmsrd x,1`) and taking a spinlock
(`__sync_lock_test_and_set` / `__sync_lock_release`), then restoring the MSR. Inside:
- `!ne_net.up`, len 0, or len > NE_FRAME_MAX: return -1.
- If the TX descriptor's state (top 4 bits) is card-owned: `tx_busy++`, return -2.
- Copy the frame to `blk.txbuf`; a frame shorter than 60 bytes is zero-padded to 60.
- Descriptor: buf_addr = bus_of(txbuf), buf_size = len, next = 0, result_size = 0, data_status = 0. Memory barrier
  (`sync`). cmd_status = D_CARDOWNED | D_TX_IKE | D_TX_TAIL. Barrier.
- lv1 187 `net_start_tx_dma(bus, dev, bus_of(&blk.tx), 0)`. Failure: cmd_status = 0, `tx_err++`, return -3.
- Wait while the state is still card-owned, at most 2 ms. On timeout: lv1 188 `net_stop_tx_dma(bus, dev, 0)`,
  cmd_status = 0, `tx_timeout++`; if `tx_timeout >= 8 && tx_ok == 0` set `ne_net.up = 0` (no link / no NIC: stop
  trying); return -4.
- Done: `tx_ok++`, return 0.

**`void ne_net_udp(msg, len)`**: send `msg` as one IPv4/UDP **broadcast** datagram. Nothing when not up or len <= 0.
Frame: Ethernet dst ff:ff:ff:ff:ff:ff, src = our MAC; if `vlan_tx >= 0` an 802.1Q tag (TPID 0x8100, TCI = vlan_tx);
EtherType 0x0800. IPv4 (RFC 791): version 4, IHL 5, TOS 0, total length = 28 + len, identification = a 16-bit counter
(starts at 0, +1 per datagram), flags/fragment 0, TTL 16, protocol 17, correct header checksum, source = ne_net.ip,
destination 255.255.255.255. UDP (RFC 768): source port = destination port = ne_net.port, length = 8 + len,
checksum 0 (none). Payload = msg, truncated so the whole frame fits NE_FRAME_MAX. Send with ne_net_tx. Build the
fixed part once at init if you like (ne_net.ip / port / vlan / mac don't change after init).

**RX**: paste `cleanroom/carry_rx.c` at the end of the file as given (ne_net_rx_start / ne_net_rx_poll).

## 6. LIMG header (ne_limg.c / ne_limg.h)

`void ne_limg_header(u8 *buf, u32 size, u64 img_bytes, int is_cd, int is_raw);`
The emulator's first read of the disc image expects a 16-byte "LIMG" header. Zero `size` bytes of `buf`, then four
big-endian u32 words: [0] = 0x4C494D47 ("LIMG"); [1] = 1 for a DVD image, 2 for a CD image; [2] = number of
sectors = img_bytes / sector size; [3] = sector size: 0x800, except a raw CD image (is_cd && is_raw) uses 0x930.
`size` is always >= 16.

## 7. Build and test (run from lr/netemu_rel; Git Bash; Python = python)

- Add `ne_limg` to the module list in `build_ne.sh` (both the compile loop and the link line), next to ne_net.
- Build: `MSYS_NO_PATHCONV=1 wsl -d PSBBN -- bash "<project>/lr/netemu_rel/build_ne.sh" "<project>/lr/netemu_rel/out"` (no warnings allowed),
  then `MSYS_NO_PATHCONV=1 $PY tools/ne_patch.py pack` (must print no FAIL line).
- Tests (RUN ONLY): `MSYS_NO_PATHCONV=1 $PY tools/ne_tests_net.py` (all must PASS, "0 failed"), and
  `MSYS_NO_PATHCONV=1 $PY tools/ne_tests.py` (all). Report the summary lines. If a test fails, you may read its
  printed FAIL message, not its source; re-check your code against this spec.
- I (the integrator) will wire ne_limg_header into mod_main.c myself; you don't touch mod_main.c.
