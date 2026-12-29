#!/bin/bash
# 0.99: config apply's and the own-address fetch's host tests. Exit code = how many of them failed.
HERE="$(cd "$(dirname "$0")" && pwd)"; bad=0
for t in cfg_place_test.sh cfgsrc_test.sh cfgsrc_screen_test.sh; do echo "== $t"; bash "$HERE/$t" 2>&1 | tail -3; [ "${PIPESTATUS[0]}" = 0 ] || bad=$((bad + 1)); done
for t in cfg_vacuity.py cfgsrc_vacuity.py; do echo "== $t"; python3 "$HERE/$t" 2>&1 | tail -2; [ "${PIPESTATUS[0]}" = 0 ] || bad=$((bad + 1)); done
echo "cfg_all: $bad of 5 failed"; exit $bad
