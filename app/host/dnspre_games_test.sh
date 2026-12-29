#!/bin/bash
# 0.98 L3: the DNS table game lines (src/dnspre.c): bash host/dnspre_games_test.sh. Exit code = failures.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
S="${DP_SRC:-$HERE/../src}"
B="$HOME/prism_app_host/dnspre_games_test"
rm -rf "$B"; mkdir -p "$B/w"
gcc -O1 -g -Wall -Wno-unused-function -fsanitize=address,undefined -I"$HERE/stub" -I"$S" "$HERE/dnspre_games_test.c" "$S/dnspre.c" "$S/netcnf.c" "$S/vmc.c" "$S/vmcbank.c" "$S/vmcw.c" "$S/vmcnew.c" "$S/sha256.c" -lm -o "$B/t" || { echo "BUILD-BROKEN"; exit 99; }
"$B/t" "$B/w"
