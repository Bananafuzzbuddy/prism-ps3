#!/bin/bash
# 0.97 test: the 32 MB card, the card list, new / delete card, slot 1's card (host/vmcbank_test.c). Exit code = failures.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
S="$HERE/../src"
B="$HOME/prism_app_host/vmcbank_test"
rm -rf "$B"; mkdir -p "$B/w"
gcc -O1 -g -Wall -Wno-unused-function -fsanitize=address,undefined -I"$HERE/stub" -I"$S" "$HERE/vmcbank_test.c" "$S/vmc.c" "$S/vmcbank.c" "$S/vmcw.c" "$S/vmcnew.c" "$S/ps2cap_core.c" "$S/sha256.c" -lm -o "$B/t" || { echo "BUILD-BROKEN"; exit 99; }
"$B/t" "$B/w"
