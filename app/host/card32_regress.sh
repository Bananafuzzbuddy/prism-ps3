#!/bin/bash
# The existing host tests that build the files the 32 MB card patch changes, run from THIS tree in scratch folders of
# their own (HOME is moved for them, so nothing is shared with another session running the same tests in lr/app).
#   card32_regress.sh        -> one line per test; exit code = tests that failed
HERE="$(cd "$(dirname "$0")" && pwd)"
REAL="$HOME"; H="$REAL/prism_app_host/card32_home"; rm -rf "$H"; mkdir -p "$H/prism_app_host"
WIN="/path/to/prism_card32_regress"; rm -rf "$WIN"; mkdir -p "$WIN"
bad=0
# some of the scripts have Windows line ends, which bash does not take: each runs as a copy without them, made beside
# the original (it finds its files from where it lies) and removed again; vmcnew_test.sh's fixed Windows folder is changed too
one() {
    local name="$1" script="$2" tmp="$HERE/_card32_tmp_$1.sh"; shift 2
    sed -e 's/\r$//' -e 's|^W="/path/to/prism_vmcnew_test"|W="'"$WIN"'/vmcnew"|' "$script" > "$tmp"
    HOME="$H" bash "$tmp" "$@" > "$H/$name.log" 2>&1; rc=$?
    rm -f "$tmp"
    echo "$(printf '%-24s' "$name") exit $rc   $(grep -E "failure|passed|PASS|FAIL|ok$|^[0-9]+ " "$H/$name.log" | tail -1 | cut -c1-110)"
    [ $rc -ne 0 ] && { bad=$((bad+1)); grep -E "FAIL|rror|BROKEN" "$H/$name.log" | head -8 | sed 's/^/      /'; }
    return 0
}
M="${CARD32_MYMC:-$HERE/../tools/mymcplus_venv/Scripts/mymcplus.exe}"   # mymcplus, the outside card tool
PY="$(dirname "$M")/python.exe"
CARDS="$HERE/../../launcher/mc_backup/2026-11-22"
[ -x "$M" ] || { echo "mymcplus.exe is not at $M (CARD32_MYMC=<path>): the tests judged by it cannot run"; exit 90; }
for t in vmcbank_test card32_off_test vmcw_regress netcopy_test dnspre_test dnspre_games_test t8_rows_test; do
    one $t "$HERE/$t.sh"
done
one vmc_test "$HERE/vmc_test.sh" "$CARDS" "$WIN/vmc" "$M" "$PY"
one psu_test "$HERE/psu_test.sh" "$M" "$WIN/psu"
[ -n "${CARD32_NETCARD:-}" ] && one netcnf_card_test "$HERE/netcnf_card_test.sh" "$CARD32_NETCARD" "$WIN/netcnf" "$M" || echo "netcnf_card_test         not run: it needs a card holding BWNETCNF (CARD32_NETCARD=<card>)"
one vmcnew_test "$HERE/vmcnew_test.sh" "$M"
grep -q "prism_card32_regress/vmcnew\|$WIN/vmcnew" "$H/vmcnew_test.log" || true
rm -rf "$WIN"
echo "$bad failed (logs: $H)"
exit $bad
