#!/bin/bash
# config apply's placing, in WSL. CA_SRC=<dir> tests another copy of src/. Exit code = failures.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; S="${CA_SRC:-$HERE/../src}"; B="$HOME/prism_app_host/cfg_place_test"
rm -rf "$B"; mkdir -p "$B"/t/{iso,pack/CUSTOM,pack/NET,pack/GX}
gcc -g -O1 -Wall -Wextra -Werror -Wno-format-truncation -std=gnu99 -fsanitize=address,undefined -DPRISM_CONFIG_APPLY=1 -DCP_USR='"t"' -DCP_PACK='"t/pack"' -DCP_LOG='"t/log"' \
  -I"$HERE/stub" -I"$HERE/stub_ne" -I"$S" "$HERE/cfg_place_test.c" "$S"/{cfg_place,cht_launch}.c -o "$B/x" || { echo BUILD-BROKEN; exit 99; }
cd "$B" && ./x
