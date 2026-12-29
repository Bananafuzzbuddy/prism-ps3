#!/bin/bash
# option C's screen driven by buttons, in WSL. CA_SRC=<dir> tests another copy of src/. Exit code = failures.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; S="${CA_SRC:-$HERE/../src}"; L="${LAND:-$HERE/../../app_099ui1}/src"; B="$HOME/prism_app_host/cfgsrc_screen"
grep -q "^#define E_TLS[[:space:]]*-3$" "$L/net.c" || { echo "FAIL net.c: E_TLS is not -3"; exit 98; }	# cfgsrc.c NO_TLS
if grep -q "^#define E_SLOW" "$L/net.c"; then grep -q "^#define E_SLOW[[:space:]]*-7$" "$L/net.c" || { echo "FAIL net.c: E_SLOW is not -7"; exit 98; }; else echo "note: this net.c has no E_SLOW yet"; fi	# TOO_SLOW
rm -rf "$B"; mkdir -p "$B"/t/{iso,pack/CUSTOM,pack/NET} "$B/i"; cp "$L"/*.h "$L/ne_gate.c" "$B/i/"
for f in cfgsrc cfgsrc_core cfg_place typebox patchui cht_launch; do cp "$S/$f".[ch] "$B/i/"; done
gcc -g -O1 -Wall -Wextra -Wno-format-truncation -std=gnu99 -fsanitize=address,undefined -DPRISM_CONFIG_FETCH=1 -DPRISM_CONFIG_APPLY=1 -DCP_USR='"t"' -DCP_PACK='"t/pack"' -DCP_LOG='"t/log"' \
  -I"$HERE/stub_pick" -I"$HERE/stub" -I"$HERE/stub_ne" -I"$B/i" "$HERE/cfgsrc_screen_test.c" "$B"/i/{cfgsrc,cfgsrc_core,cfg_place,patchui,cht_launch,ne_gate}.c -o "$B/x" || { echo BUILD-BROKEN; exit 99; }
cd "$B" && ./x
