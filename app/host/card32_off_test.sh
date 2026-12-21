#!/bin/bash
# 0.97 release prep: the 32 MB card is off in the app build (build_app.sh -DPRISM_NO_CARD32). Exit code = failures.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
S="$HERE/../src"
B="$HOME/prism_app_host/card32_off_test"
rm -rf "$B"; mkdir -p "$B"
gcc -O1 -g -Wall -Wextra -Wno-unused-function -fsanitize=address,undefined -DPRISM_NO_CARD32=1 -I"$HERE/stub" -I"$S" "$HERE/card32_off_test.c" "$S/vmcbank.c" -o "$B/t" || { echo "BUILD-BROKEN"; exit 99; }
"$B/t"
