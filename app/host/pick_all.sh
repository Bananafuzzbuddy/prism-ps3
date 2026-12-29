#!/bin/bash
# 0.99: the pick screen's and the apply path's host tests, one after the other. Exit code = how many of them failed.
HERE="$(cd "$(dirname "$0")" && pwd)"; bad=0
for t in patchpick_test.sh pick_screen_test.sh cht_apply_test.sh cht_build_test.sh cht_launch_test.sh; do
    echo "== $t"; bash "$HERE/$t" 2>&1 | tail -3; [ "${PIPESTATUS[0]}" = 0 ] || bad=$((bad + 1))
done
for t in pick_vacuity.py cht_apply_vacuity.py; do echo "== $t"; python3 "$HERE/$t" 2>&1 | tail -2; [ "${PIPESTATUS[0]}" = 0 ] || bad=$((bad + 1)); done
echo "== cht_launch_vacuity.sh"; bash "$HERE/cht_launch_vacuity.sh" 2>&1 | tail -2; [ "${PIPESTATUS[0]}" = 0 ] || bad=$((bad + 1))
echo "pick_all: $bad of 9 failed"; exit $bad
