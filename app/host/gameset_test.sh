#!/bin/bash
# 0.97 test 4: the per-game settings file (host/gameset_test.c). Exit code = failures.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
S="${GS_SRC:-$HERE/../src}"
B="$HOME/prism_app_host/gameset_test"
rm -rf "$B"; mkdir -p "$B/w"
gcc -O1 -g -Wall -Wextra -Wno-unused-function -fsanitize=address,undefined -I"$S" "$HERE/gameset_test.c" "$S/gameset.c" -o "$B/t" || { echo "BUILD-BROKEN"; exit 99; }
"$B/t" "$B/w"
