#!/bin/bash
# 0.97 test 3: the network settings copy onto a card part at start (host/netcopy_test.c). Exit code = failures.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
S="$HERE/../src"
B="$HOME/prism_app_host/netcopy_test"
rm -rf "$B"; mkdir -p "$B/w"
gcc -O1 -g -Wall -Wno-unused-function -fsanitize=address,undefined -I"$HERE/stub" -I"$S" "$HERE/netcopy_test.c" "$S/netcopy.c" "$S/vmc.c" "$S/vmcbank.c" "$S/vmcw.c" "$S/vmcnew.c" "$S/sha256.c" -lm -o "$B/t" || { echo "BUILD-BROKEN"; exit 99; }
"$B/t" "$B/w"
