#!/bin/bash
# 0.97 test 9: the Server row (src/dnspre.c) on real card files: bash host/dnspre_test.sh. Exit code = failures.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
S="${DP_SRC:-$HERE/../src}"
B="$HOME/prism_app_host/dnspre_test"
rm -rf "$B"; mkdir -p "$B/w"
gcc -O1 -g -Wall -Wno-unused-function -fsanitize=address,undefined -I"$HERE/stub" -I"$S" "$HERE/dnspre_test.c" "$S/dnspre.c" "$S/netcnf.c" "$S/vmc.c" "$S/vmcbank.c" "$S/vmcw.c" "$S/vmcnew.c" "$S/sha256.c" -lm -o "$B/t" || { echo "BUILD-BROKEN"; exit 99; }
"$B/t" "$B/w"
