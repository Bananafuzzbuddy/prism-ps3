#!/bin/bash
# The network settings page's card path on a COPY of a card holding BWNETCNF (12-08), judged by mymcplus.
#   netcnf_card_test.sh <card.VM2> <work dir> <mymcplus.exe>        (run in WSL)
set -u -o pipefail
CARD="$1"; W="$2"; M="$3"
HERE="$(cd "$(dirname "$0")" && pwd)"
S="$HERE/../src"
B="$HOME/prism_app_host/netcnf_card"
mkdir -p "$B"
gcc -O1 -g -Wall -Wno-unused-function -fsanitize=address,undefined -I"$HERE/stub" -I"$S" "$HERE/netcnf_card_test.c" "$S/netcnf.c" "$S/vmc.c" "$S/vmcbank.c" "$S/vmcw.c" "$S/vmcnew.c" -lm -o "$B/t" || exit 2
rm -rf "$W"; mkdir -p "$W/bak"
cp "$CARD" "$W/INT.VM2"; cp "$CARD" "$W/ORIG.VM2"
C="$W/INT.VM2"; fail=0
win() { wslpath -w "$1"; }
MP="$(dirname "$M")/python.exe"
t() { echo "-- $*"; "$B/t" "$W/bak" "$C" "$@" | sed 's/^/   /'; [ "${PIPESTATUS[0]}" -eq 0 ] || { echo "   ^^^ FAILED"; fail=$((fail+1)); }; }
chk() { out=$("$MP" "$(win "$HERE/netcnf_card_check.py")" "$(win "$C")" "$@" 2>&1 | tr -d '\r'); rc=$?; echo "$out" | sed 's/^/   /'; [ $rc -eq 0 ] || fail=$((fail+1)); }
# the card's own check as it was before any change is the bar (the slim's card already reports "1 lost cluster", 3044)
BASE=""
mcheck() { [ -n "$BASE" ] || BASE=$("$M" "$(win "$W/ORIG.VM2")" check 2>&1 | tr -d '\r'); out=$("$M" "$(win "$C")" check 2>&1 | tr -d '\r'); echo "   mymcplus check: $(echo $out)"; [ "$out" = "$BASE" ] || { echo "   FAIL check (before: $(echo $BASE))"; fail=$((fail+1)); }; }
others() { o=$("$MP" "$(win "$HERE/mc_compare.py")" same "$(win "$W/ORIG.VM2")" "$(win "$C")" $(ls_saves) 2>&1 | tr -d '\r'); rc=$?; echo "$o" | grep -v "corrected" | sed 's/^/   /'; [ $rc -eq 0 ] || fail=$((fail+1)); }
# ("corrected": mymcplus fixing the ECC of pages of the UNTOUCHED saves as they were on the slim's card, the same count
#  on the card before and after; every page this writer writes reads ECC mismatch 0 in vmc_inspect.py below)
ls_saves() { "$M" "$(win "$W/ORIG.VM2")" ls 2>/dev/null | tr -d '\r' | awk '{print $NF}' | grep -v '^\.\.\?$' | grep -v '^BWNETCNF$'; }
H='# <Sony Computer Entertainment Inc.>\n\n'

t show
t noop
cmp -s "$C" "$W/ORIG.VM2" && echo "   ok: noop left the card byte for byte" || { echo "   FAIL noop wrote"; fail=$((fail+1)); }
ls "$W/bak" | grep -q . && { echo "   FAIL noop kept a backup"; fail=$((fail+1)); }

t dns Combination1 193.70.35.100
mcheck; others
chk expect ifc000.dat "${H}type nic\ndhcp\nnameserver add 193.70.35.100\n"
chk expect dev000.dat "${H}type nic\nvendor \"SCE\"\nproduct \"Ethernet (Network Adaptor)\"\nphy_config auto\n"
cmp -s "$W/bak/INT.VM2.orig" "$W/ORIG.VM2" && echo "   ok: backup .orig = the card before" || { echo "   FAIL backup"; fail=$((fail+1)); }

t add Combination2 "CoD3 NetworkMemories" 193.70.35.100
mcheck; others
chk expect ifc002.dat "${H}type nic\ndhcp\nnameserver add 193.70.35.100\n"
chk expect net002.cnf "${H}interface \"ifc002.dat + dev000.dat\" \"ifc002.dat\" \"dev000.dat\"\n"
chk expect BWNETCNF "1,1,ifc000.dat,Setting 1\n2,1,dev000.dat,SCE/Ethernet (Network Adaptor)\n0,1,net001.cnf,Combination2\n1,1,ifc001.dat,Setting 2\n0,1,net000.cnf,Combination1\n1,1,ifc002.dat,CoD3 NetworkMemories\n0,1,net002.cnf,Combination3\n"
t show

t del Combination3
mcheck; others
chk absent ifc002.dat net002.cnf
t show

t fill 4
echo "-- fill 1 more (a 7th: refused)"; "$B/t" "$W/bak" "$C" fill 1 | sed 's/^/   /'; [ "${PIPESTATUS[0]}" -eq 3 ] || { echo "   ^^^ FAILED: not refused"; fail=$((fail+1)); }
mcheck; others
t show

echo "== ECC of every page"
"$MP" "$(win "$HERE/vmc_inspect.py")" "$(win "$C")" 2>&1 | tr -d '\r' | grep "pages," | sed 's/^/   /'
"$MP" "$(win "$HERE/vmc_inspect.py")" "$(win "$C")" 2>&1 | tr -d '\r' | grep "pages," | grep -v "mismatch 0$" && { echo "   FAIL ECC"; fail=$((fail+1)); }
echo "== $fail failure(s)"
exit $((fail > 0))
