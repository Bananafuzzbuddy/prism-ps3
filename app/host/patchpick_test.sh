#!/bin/bash
# the pick screen's core, in WSL. CA_SRC=<dir> tests another copy of src/. Exit code = failures.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; S="${CA_SRC:-$HERE/../src}"; B="$HOME/prism_app_host/patchpick_test"
rm -rf "$B"; mkdir -p "$B"/t/{games,patches,my_patches,cheats,hdd,usb000/PRISM_CHEATS,usb000/PRISM_PATCHES,usb001/PRISM_PATCHES}
gcc -g -O1 -Wall -Wextra -Werror -Wno-format-truncation -std=gnu99 -fsanitize=address,undefined -DPRISM_PATCH_APPLY=1 -DCB_USR='"t"' -DCB_OUT='"t/prism_cheats.cht"' -DCB_LOG='"t/log"' \
  -I"$HERE/stub" -I"$HERE/stub_ne" -I"$S" "$HERE/patchpick_test.c" "$S"/{patchpick_core,cht_build,cht_apply,cht_launch,pnach,cht_core,gameset}.c -o "$B/x" || { echo BUILD-BROKEN; exit 99; }
cd "$B" && ./x
