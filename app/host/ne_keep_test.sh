#!/bin/bash
# The next update (Bananafuzzbuddy 12-24): the keys kept on the console (src/ne_keep.c) on a stand-in disk, with the sanitizers.
#   bash host/ne_keep_test.sh [SRC_DIR]        SRC_DIR (default ../src) lets a planted-mistake tree be tested
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="${1:-$HERE/../src}"
B="$HOME/prism_ne_keep_host"; mkdir -p "$B"
gcc -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra "-I$SRC" "-I$HERE/stub" "$HERE/ne_keep_test.c" "$SRC/ne_keep.c" -o "$B/ne_keep_test" || { echo "BROKEN ne_keep_test build"; exit 3; }
rc=0
# 1. everything, with the "power goes" runs: those jump out of the middle of a call, so the leak check is off here
ASAN_OPTIONS=detect_leaks=0 "$B/ne_keep_test" || rc=1
# 2. the same without those runs, leak check ON: no key buffer may be left behind on any path that returns
NE_KEEP_NOSTOP=1 "$B/ne_keep_test" || rc=1
exit $rc
