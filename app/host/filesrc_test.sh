#!/bin/bash
# The patch / cheat address fetch's pure half (src/filesrc_core.c), in WSL. CA_SRC=<dir> tests another copy of src/. Exit code = failures.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; S="${CA_SRC:-$HERE/../src}"; B="$HOME/prism_app_host/filesrc_test"; rm -rf "$B"; mkdir -p "$B"
gcc -g -O1 -Wall -Wextra -Werror -Wno-format-truncation -Wno-unused-function -std=gnu99 -fsanitize=address,undefined -DPRISM_FILE_FETCH=1 -DPRISM_CONFIG_FETCH=1 -DPRISM_PATCH_APPLY=1 -I"$HERE/stub" -I"$S" \
  "$HERE/filesrc_test.c" "$S"/{filesrc_core,cfgsrc_core,pn_fetch_core,cht_core,cht_apply,pnach}.c -o "$B/x" || { echo BUILD-BROKEN; exit 99; }
"$B/x"
