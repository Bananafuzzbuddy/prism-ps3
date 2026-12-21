#!/bin/bash
# 0.97 test 12: planted mistakes in a copy of src/disc_have.c; each must fail a real check (rc 1), not the build (rc 3)
H=$(cd "$(dirname "$0")" && pwd); k=0; t=0
m() { t=$((t+1)); D=$(mktemp -d); cp "$H/../src/disc_have.c" "$H/../src/disc_have.h" "$D/"
  python3 -c "import sys;p=sys.argv[1];s=open(p).read();assert s.count(sys.argv[2])==1,sys.argv[2];open(p,'w').write(s.replace(sys.argv[2],sys.argv[3]))" "$D/disc_have.c" "$1" "$2" || { echo "PATTERN? $3"; rm -rf "$D"; return; }
  DH_SRC=$D bash "$H/disc_have_test.sh" >"$D/o" 2>&1; r=$?
  if [ $r = 1 ] && grep -q "^FAIL" "$D/o"; then k=$((k+1)); echo "caught | $3 | $(grep -m1 ^FAIL "$D/o")"; else echo "MISSED | $3 | rc $r"; fi; rm -rf "$D"; }
m "(*s >= 'a' && *s <= 'z')" "(0)" "lowercase dropped"
m "o[k++] = (char)(*s - 'a' + 'A');" "o[k++] = *s;" "case kept"
m "for (i = 0; x[i] || y[i]; i++)" "for (i = 0; x[i] && y[i]; i++)" "prefix match"
m "if (!norm(a, x, sizeof x) || !norm(b, y, sizeof y))" "if (!norm(a, x, sizeof x) + !norm(b, y, sizeof y) > 2)" "empty matches"
m "if ((*s >= '0' && *s <= '9') || (*s >= 'A' && *s <= 'Z'))" "if ((*s >= '0' && *s <= '9') || (*s >= 'A' && *s <= 'Z') || *s == '_')" "underscore kept"
m "if (kind > 3)" "if (kind > 5)" "OPL allowed"
m "if (kind > 3)" "if (kind > 4)" "disc kind allowed"
m "if (where >= 3 && where <= 10)" "if (where >= 3 && where <= 11)" "drive counted as USB"
m "if (where == 14)" "if (where >= 12)" "card slots allowed"
m "		return 0;
	if (where >= 3" "		return 1;
	if (where >= 3" "hdd not first"
m "		return 2;" "		return 0;" "server ties hdd"
echo "disc_have_mut: $t planted, $k caught"; [ "$k" = "$t" ] || exit 1
