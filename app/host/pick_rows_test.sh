#!/bin/bash
# 0.99 test 9: the pick screen's two address rows (PRISM_FILE_FETCH) driven by buttons, in WSL. CA_SRC=<dir> tests another copy of src/. Headers of the landing tree ($LAND). Exit code = failures.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; S="${CA_SRC:-$HERE/../src}"; L="${LAND:-$HERE/../../app_099ui1}/src"; B="$HOME/prism_app_host/pick_rows_test"
rm -rf "$B"; mkdir -p "$B"/t/{games,patches,my_patches,cheats,hdd,usb000/PRISM_CHEATS,usb000/PRISM_PATCHES} "$B/i"
cp "$L"/*.h "$B/i/"; for h in patchpick patchpick_core patchui patchimg cht_build cht_apply cht_launch pnach cht_core pn_fetch_core; do cp "$S/$h.h" "$B/i/"; cp "$S/$h.c" "$B/i/"; done
cp "$S/gameset.c" "$L/ne_gate.c" "$B/i/"
gcc -g -O1 -Wall -Wextra -Wno-format-truncation -std=gnu99 -fsanitize=address,undefined -DPRISM_PATCH_APPLY=1 -DPRISM_CONFIG_FETCH=1 -DPRISM_FILE_FETCH=1 -DPICK_USB='"t/usb00"' -DCB_USR='"t"' -DCB_OUT='"t/prism_cheats.cht"' -DCB_LOG='"t/log"' \
  -I"$HERE/stub_pick" -I"$HERE/stub" -I"$HERE/stub_ne" -I"$B/i" "$HERE/pick_rows_test.c" "$B"/i/{patchpick,patchpick_core,patchui,cht_build,cht_apply,cht_launch,pnach,cht_core,pn_fetch_core,gameset,ne_gate}.c -o "$B/x" || { echo BUILD-BROKEN; exit 99; }
cd "$B" && ./x
