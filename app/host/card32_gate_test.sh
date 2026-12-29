#!/bin/bash
# src/card32.h (where a true 32 MB card is made and given to a game), both build ways. Exit code = failures.
#   CARD32_SRC=<dir> tests another src
HERE="$(cd "$(dirname "$0")" && pwd)"; S="${CARD32_SRC:-$HERE/../src}"; B="${CARD32_GB:-$HOME/prism_app_host/card32_gate}"; mkdir -p "$B"
fail=0
for way in "-DPRISM_NE_CARD32=1" "-UPRISM_NE_CARD32"; do
    echo "== $way"
    gcc -O1 -g -Wall -Wextra -fsanitize=address,undefined $way -I"$S" "$HERE/card32_gate_test.c" "$S/ne_gate.c" -o "$B/t" || { echo "BUILD-BROKEN"; exit 99; }
    "$B/t"; fail=$((fail + $?))
done
echo "$fail failure(s)"
exit $fail
