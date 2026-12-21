#!/bin/bash
# 0.97 RC2: src/bt_pads.c against mk_padfile.py / padfile.py (bt_pads_vec.py). BT_PADS_SRC overrides the source (mutants).
# BT_PADS_REAL=<xRegistry.sys> adds a real registry; its vector file is deleted after the run (it holds keys).
HERE="$(cd "$(dirname "$0")" && pwd)"; S="${BT_PADS_SRC:-$HERE/../src}"; B="$HOME/prism_app_host/bt_pads"; mkdir -p "$B"
[ -f "$B/vectors.bin" ] && [ -z "$BT_PADS_REAL" ] && [ "$B/vectors.bin" -nt "$HERE/bt_pads_vec.py" ] || python3 "$HERE/bt_pads_vec.py" "$B" "${BT_PADS_REAL:--}" || exit 1
gcc -Wall -Wextra -O1 -fsanitize=address,undefined -I"$HERE/../src" -o "$B/t" "$HERE/bt_pads_test.c" "$S/bt_pads.c" && "$B/t" "$B/vectors.bin"; r=$?
[ -n "$BT_PADS_REAL" ] && rm -f "$B/vectors.bin"
exit $r
