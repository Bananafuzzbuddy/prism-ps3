#!/bin/bash
# cht_build.c with real files, in WSL. CA_SRC=<dir> tests another copy of src/. Exit code = failures.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; S="${CA_SRC:-$HERE/../src}"; B="${CB_WORK:-$HOME/prism_app_host/cht_build_test}"
rm -rf "$B"; mkdir -p "$B"/t/{patches,my_patches,cheats,patch_picks}
gcc -g -O1 -Wall -Wextra -Werror -std=gnu99 -fsanitize=address,undefined -fno-sanitize-recover=undefined -DPRISM_PATCH_APPLY=1 \
  -DCB_USR='"t"' -DCB_OUT='"t/prism_cheats.cht"' -DCB_LOG='"t/log"' -I"$HERE/stub" -I"$HERE/stub_ne" -I"$S" "$HERE/cht_build_test.c" \
  "$S"/{cht_build,cht_apply,cht_launch,pnach,cht_core,gameset}.c -o "$B/x" || { echo BUILD-BROKEN; exit 99; }
cd "$B" && ./x
