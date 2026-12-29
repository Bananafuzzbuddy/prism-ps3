#!/bin/bash
# 0.99: the patch apply path's host tests, one after the other. Exit code = how many of them failed.
HERE="$(cd "$(dirname "$0")" && pwd)"; bad=0
for t in cht_apply_test.sh cht_build_test.sh cht_launch_test.sh; do
    echo "== $t"; bash "$HERE/$t" 2>&1 | tail -4; [ "${PIPESTATUS[0]}" = 0 ] || bad=$((bad + 1))
done
echo "== cht_apply_vacuity.py"; python3 "$HERE/cht_apply_vacuity.py" 2>&1 | tail -3; [ "${PIPESTATUS[0]}" = 0 ] || bad=$((bad + 1))
echo "== cht_launch_vacuity.sh"; bash "$HERE/cht_launch_vacuity.sh" 2>&1 | tail -3; [ "${PIPESTATUS[0]}" = 0 ] || bad=$((bad + 1))
echo "cht_all: $bad of 5 failed"; exit $bad
