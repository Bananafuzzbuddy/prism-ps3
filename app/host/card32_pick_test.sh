#!/bin/bash
# src/cardpick.c's list building (cp_scan) RUN on the PC with src/check.c's own model table (host/model_cut.py) and the
# real ne_gate.c, both build ways: which card rows can be chosen for which start. Exit code = failures, 99 = no build.
#   CARD32_SRC=<dir> tests another src
exec 2>&1
HERE="$(cd "$(dirname "$0")" && pwd)"; S="${CARD32_SRC:-$HERE/../src}"; B="${CARD32_PB:-$HOME/prism_app_host/card32_pick}"; mkdir -p "$B"
python3 "$HERE/model_cut.py" "$S/check.c" "$B/model_cut.c" || { echo "BUILD-BROKEN (model_cut.py)"; exit 99; }
fail=0
for way in "-DPRISM_NE_CARD32=1" "-UPRISM_NE_CARD32"; do
    echo "== $way"
    gcc -O1 -g -w -fsanitize=address,undefined -DPRISM_NO_CARD32=1 $way -I"$HERE/stub_pick" -I"$HERE/stub" -I"$HERE/stub_ne" -I"$S" \
        "$HERE/card32_pick_test.c" "$HERE/card32_pick_stub.c" "$B/model_cut.c" "$S/ne_gate.c" -o "$B/t" || { echo "BUILD-BROKEN"; exit 99; }
    "$B/t"; fail=$((fail + $?))
done
echo "$fail failure(s)"
[ $fail -gt 98 ] && fail=98
exit $fail
