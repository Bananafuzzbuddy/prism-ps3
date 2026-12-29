#!/bin/bash
# Build the NE loader and module with the ps3dev ppu-gcc (WSL distro PSBBN, ~/ps3dev).
# usage: wsl -d PSBBN -- bash build_ne.sh <out-dir>
# Output: <out>/ne_ldr.{bin,elf,map}, <out>/prism_ne.{elf,map}, <out>/prism_ne_raw.bin (crc not yet set:
# tools/ne_pack.py makes prism_ne.bin from it).
set -e
export PS3DEV="$HOME/ps3dev/ps3dev"
export PATH="$PS3DEV/ppu/bin:/usr/bin:/bin"
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="${NE_SRC:-$HERE/src}"
OUT="${1:-$HERE/out}"
mkdir -p "$OUT"
OBJ="$(mktemp -d)"
trap 'rm -rf "$OBJ"' EXIT

# The S36 flags (gxemu Makefile) plus: no loop -> memcpy/memset pattern calls (our libc IS memcpy),
# no tables of absolute pointers jumped through, traceback tables off.
CFLAGS="-O2 -m64 -mcpu=cell -ffreestanding -fno-builtin -fno-exceptions -fno-asynchronous-unwind-tables
 -fno-tree-loop-distribute-patterns -fno-jump-tables -fno-strict-aliasing -fno-delete-null-pointer-checks
 -mno-altivec -mno-vsx -msoft-float -mno-pltseq -mtraceback=no -Wall -Wno-strict-aliasing --std=gnu99
 -ffunction-sections -fdata-sections -I."
LDFLAGS="-nostartfiles -nostdlib -nodefaultlibs -Wl,-static -Wl,--gc-sections -Wl,--no-warn-rwx-segments"

cd "$SRC"
cc() { ppu-gcc $CFLAGS -c -o "$OBJ/$2" "$1"; }

# ---- loader
cc ldr.c ldr.o
ppu-gcc $CFLAGS $LDFLAGS -T ldr.ld -Wl,-Map="$OUT/ne_ldr.map" -o "$OUT/ne_ldr.elf" "$OBJ/ldr.o"
ppu-objcopy -O binary -R .bss "$OUT/ne_ldr.elf" "$OUT/ne_ldr.bin"

# ---- module
for f in mod_main ne_usbd ne_msc ne_api ne_log ne_libc lr_fs ne_net ne_limg ne_smap ne_dev9 ne_cht ne_cheat ne_vout ne_lat ne_fix ne_usl ne_ohci ne_mic ne_hs hs_dev ne_stop ne_usbh ne_kb ne_ms ne_tb hs_uac ne_pm ne_hub ne_jup ne_wl ne_padps ne_btpad ne_tcp ne_ns ne_hcprobe ne_uhs ne_dnsr ne_card; do cc $f.c $f.o; done
ppu-gcc $CFLAGS -c -o "$OBJ/ne_hv.o" ne_hv.S
ppu-gcc $CFLAGS -c -o "$OBJ/mod_head.o" mod_head.S
ppu-gcc $CFLAGS $LDFLAGS -T mod.ld -Wl,-Map="$OUT/prism_ne.map" -o "$OUT/prism_ne.elf" \
	"$OBJ/mod_head.o" "$OBJ"/mod_main.o "$OBJ"/ne_usbd.o "$OBJ"/ne_msc.o "$OBJ"/ne_api.o "$OBJ"/ne_log.o "$OBJ"/ne_libc.o "$OBJ"/lr_fs.o "$OBJ"/ne_net.o "$OBJ"/ne_limg.o "$OBJ"/ne_smap.o "$OBJ"/ne_dev9.o "$OBJ"/ne_cht.o "$OBJ"/ne_cheat.o "$OBJ"/ne_vout.o "$OBJ"/ne_lat.o "$OBJ"/ne_fix.o "$OBJ"/ne_usl.o "$OBJ"/ne_ohci.o "$OBJ"/ne_mic.o "$OBJ"/ne_hs.o "$OBJ"/hs_dev.o "$OBJ"/ne_stop.o "$OBJ"/ne_usbh.o "$OBJ"/ne_kb.o "$OBJ"/ne_ms.o "$OBJ"/ne_tb.o "$OBJ"/hs_uac.o "$OBJ"/ne_pm.o "$OBJ"/ne_hub.o "$OBJ"/ne_jup.o "$OBJ"/ne_wl.o "$OBJ"/ne_padps.o "$OBJ"/ne_btpad.o "$OBJ"/ne_tcp.o "$OBJ"/ne_ns.o "$OBJ"/ne_hcprobe.o "$OBJ"/ne_uhs.o "$OBJ"/ne_dnsr.o "$OBJ"/ne_card.o "$OBJ"/ne_hv.o
ppu-objcopy -O binary -R .bss "$OUT/prism_ne.elf" "$OUT/prism_ne_raw.bin"

ls -l "$OUT/ne_ldr.bin" "$OUT/prism_ne_raw.bin"
ppu-nm -n "$OUT/ne_ldr.elf" | grep -E " (ne_tr_|__ldr_end|__toc)" || true
ppu-nm -n "$OUT/prism_ne.elf" | grep -E " (__mod_size|__mod_bss_size|__bss_end|ne_mod_hdr)$" || true
