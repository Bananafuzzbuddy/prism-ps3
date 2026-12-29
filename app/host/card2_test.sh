#!/bin/bash
# 0.99, the PS2's second card slot (src/card2.h). Two programs:
#   card2_test.c       the rules, slot 2's name in the start block (src/ps2cap_core.c), and src/ps2cap.c's own
#                      ps2cap_card_apply, cut out of the source here and run
#   card2_pick_test.c  src/cardpick.c's start and popup, compiled in, both build ways (32 MB cards on and off)
# Exit code = failures, 99 = no build.   CARD2_SRC=<dir> tests another src
exec 2>&1
HERE="$(cd "$(dirname "$0")" && pwd)"; S="${CARD2_SRC:-$HERE/../src}"; B="${CARD2_PB:-$HOME/prism_app_host/card2}"; mkdir -p "$B"
fail=0
# the apply as it stands in ps2cap.c: from the line that holds slot 1's choice to the end of ps2cap_card_apply
tr -d '\r' < "$S/ps2cap.c" | awk '/^static char card1\[0x80\];/{on=1} /^int ps2cap_xmb_slots\(/{exit} on' > "$B/card2_apply_src.h"
grep -q '^int ps2cap_card_apply(' "$B/card2_apply_src.h" && grep -q '^void ps2cap_card2_set(' "$B/card2_apply_src.h" \
    || { echo "BUILD-BROKEN (the apply was not found in ps2cap.c)"; exit 99; }
gcc -O1 -g -Wall -Wno-unused-function -fsanitize=address,undefined -I"$B" -I"$HERE/stub" -I"$S" "$HERE/card2_test.c" "$S/ps2cap_core.c" \
    "$S/sha256.c" -o "$B/t1" || { echo "BUILD-BROKEN (card2_test)"; exit 99; }
"$B/t1"; fail=$((fail + $?))
python3 "$HERE/model_cut.py" "$S/check.c" "$B/model_cut.c" || { echo "BUILD-BROKEN (model_cut.py)"; exit 99; }
for way in "-DPRISM_NE_CARD32=1" "-UPRISM_NE_CARD32"; do
    echo "== $way"
    gcc -O1 -g -w -fsanitize=address,undefined -DPRISM_NO_CARD32=1 $way -I"$HERE/stub_pick" -I"$HERE/stub" -I"$HERE/stub_ne" -I"$S" \
        "$HERE/card2_pick_test.c" "$B/model_cut.c" "$S/ne_gate.c" -o "$B/t2" || { echo "BUILD-BROKEN (card2_pick_test $way)"; exit 99; }
    "$B/t2"; fail=$((fail + $?))
done
echo "card2: $fail failure(s)"
[ $fail -gt 98 ] && fail=98
exit $fail
