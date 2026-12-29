#!/bin/bash
# The patch / cheat address fetch's screens (src/filesrc.c) driven by buttons, in WSL. CA_SRC=<dir> tests another copy of src/.
# Exit code = failures.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; S="${CA_SRC:-$HERE/../src}"; L="${LAND:-$HERE/..}/src"; B="$HOME/prism_app_host/filesrc_screen"
grep -q "^#define E_TLS[[:space:]]*-3$" "$L/net.c" || { echo "FAIL net.c: E_TLS is not -3"; exit 98; }	# filesrc.c NO_TLS
grep -q "^#define E_SLOW[[:space:]]*-7$" "$L/net.c" || { echo "FAIL net.c: E_SLOW is not -7"; exit 98; }	# TOO_SLOW
# the folders a fetched file goes to are the ones the pick screen lists and a start reads (cht_build.h CB_USR = cfg_place.h CP_USR)
a="$(grep -h '^#define CB_USR' "$L/cht_build.h" | sed 's/.*"\(.*\)".*/\1/')"; b="$(grep -h '^#define CP_USR' "$L/cfg_place.h" | sed 's/.*"\(.*\)".*/\1/')"
[ -n "$a" ] && [ "$a" = "$b" ] || { echo "FAIL the pick screen's folder [$a] is not the fetch's [$b]"; exit 98; }
grep -q 'CB_USR "/%s", i == 0 ? "my_patches" : i == 1 ? "cheats" : i == 2 ? "patches" : PP_GOT_CHEATS' "$L/patchpick_core.c" || { echo "FAIL patchpick_core.c no longer lists the two downloaded folders"; exit 98; }
grep -q '"%s/" CB_GOT_CHEATS "/%s", CB_USR' "$L/cht_build.c" && grep -q '"%s/patches/%s", CB_USR' "$L/cht_build.c" || { echo "FAIL cht_build.c no longer reads the two downloaded folders"; exit 98; }
rm -rf "$B"; mkdir -p "$B"/t/{iso,pack/CUSTOM,pack/NET} "$B/i"; cp "$L"/*.h "$L/ne_gate.c" "$B/i/"
for f in filesrc filesrc_core cfgsrc cfgsrc_core cfg_place patchui cht_launch pn_fetch_core cht_core; do cp "$S/$f".[ch] "$B/i/"; done
gcc -g -O1 -Wall -Wextra -Wno-format-truncation -std=gnu99 -fsanitize=address,undefined -DPRISM_FILE_FETCH=1 -DPRISM_CONFIG_FETCH=1 -DPRISM_CONFIG_APPLY=1 -DPRISM_PATCH_APPLY=1 -DCP_USR='"t"' -DCP_PACK='"t/pack"' -DCP_LOG='"t/log"' \
  -I"$HERE/stub_pick" -I"$HERE/stub" -I"$HERE/stub_ne" -I"$B/i" "$HERE/filesrc_screen_test.c" "$B"/i/{filesrc,filesrc_core,cfgsrc,cfgsrc_core,cfg_place,patchui,cht_launch,ne_gate,pn_fetch_core,cht_core}.c -o "$B/x" || { echo BUILD-BROKEN; exit 99; }
cd "$B" && ./x
