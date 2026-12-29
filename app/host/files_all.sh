#!/bin/bash
# 0.99 test 9: the patch / cheat address fetch's host tests, one after the other. Exit code = how many of them failed.
HERE="$(cd "$(dirname "$0")" && pwd)"; bad=0
for t in filesrc_test.sh filesrc_screen_test.sh pick_rows_test.sh; do echo "== $t"; bash "$HERE/$t" 2>&1 | tail -3; [ "${PIPESTATUS[0]}" = 0 ] || bad=$((bad + 1)); done
echo "== filesrc_wiring_test.py"; python3 "$HERE/filesrc_wiring_test.py" 2>&1 | tail -2; [ "${PIPESTATUS[0]}" = 0 ] || bad=$((bad + 1))
echo "== filesrc_wiring_test.py --plants"; python3 "$HERE/filesrc_wiring_test.py" --plants 2>&1 | tail -2; [ "${PIPESTATUS[0]}" = 0 ] || bad=$((bad + 1))
echo "== filesrc_vacuity.py"; python3 "$HERE/filesrc_vacuity.py" 2>&1 | tail -2; [ "${PIPESTATUS[0]}" = 0 ] || bad=$((bad + 1))
echo "== pick_rows_mut.py"; python3 "$HERE/pick_rows_mut.py" 2>&1 | tail -2; [ "${PIPESTATUS[0]}" = 0 ] || bad=$((bad + 1))
echo "files_all: $bad of 7 failed"; exit $bad
