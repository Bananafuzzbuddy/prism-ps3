#!/bin/bash
# 12-16: PS2 disc copy to a USB drive (host/usbcopy_test.c). WSL:  bash host/usbcopy_test.sh [SRC_DIR]   Exit 2 = BROKEN
HERE="$(cd "$(dirname "$0")" && pwd)"; SRC="${1:-$HERE/../src}"; W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT
python3 "$HERE/usbcopy_cut.py" "$SRC" "$W" || exit 2
gcc -O2 -Wall -Wno-format-truncation -Wno-unused-function -Wno-unused-variable -I"$W" -I"$SRC" -I"$HERE/stub_sysfs" -I"$HERE/stub" "$HERE/usbcopy_test.c" \
    "$SRC"/{ps2parts,ripcore,usbps2,discid}.c -o "$W/t" 2> "$W/b.txt" || { cat "$W/b.txt"; echo "BROKEN: build"; exit 2; }
timeout 300 "$W/t"
