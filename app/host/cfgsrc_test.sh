#!/bin/bash
# option C's pure half, in WSL. CA_SRC=<dir> tests another copy of src/. Exit code = failures.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; S="${CA_SRC:-$HERE/../src}"; B="$HOME/prism_app_host/cfgsrc_test"; rm -rf "$B"; mkdir -p "$B"
gcc -g -O1 -Wall -Wextra -Werror -Wno-format-truncation -std=gnu99 -fsanitize=address,undefined -DPRISM_CONFIG_FETCH=1 -DTB_KEYS_ONLY -I"$HERE/stub" -I"$S" "$HERE/cfgsrc_test.c" "$S"/{cfgsrc_core,typebox}.c -o "$B/x" || { echo BUILD-BROKEN; exit 99; }
"$B/x"
