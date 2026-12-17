#!/bin/bash
# Release check (Bananafuzzbuddy, 12-16): the package still carries the CECHA / CECHB Bluetooth helper, off by default.
#   bash app/tools/check_a01bt.sh <package>      (from lr/, Git Bash; changes nothing)
# A newer helper build: change WANT here together with app/src/opl_core.c and app/build_app.sh.
WANT=48a5b1d65ce245b0f23fb503eb1da9266a250c54ad638355b528656c47e05570
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; bad=0
python ../pkg_review/pkg_extract.py "$(cygpath -m "$(realpath "$1")")" "$(cygpath -m "$T/x")" >/dev/null || { echo "A01 BT FAIL: cannot open $1"; exit 1; }
F="$(find "$T/x" -path '*setup/prism_opl_hw_bt.bin')"
[ -n "$F" ] && [ "$(sha256sum "$F" | cut -d' ' -f1)" = "$WANT" ] || { echo "A01 BT FAIL: setup/prism_opl_hw_bt.bin missing or not ${WANT:0:8}"; bad=1; }
[ -z "$(find "$T/x" -name bt_ds4_on.txt)" ] || { echo "A01 BT FAIL: bt_ds4_on.txt is in the package (Bluetooth would be on by default)"; bad=1; }
grep -q "\"$WANT\"" app/src/opl_core.c || { echo "A01 BT FAIL: opl_core.c does not pin ${WANT:0:8}"; bad=1; }
[ $bad = 0 ] && echo "A01 BT OK: helper ${WANT:0:8} in the package, off by default, pinned in the app source"; exit $bad
