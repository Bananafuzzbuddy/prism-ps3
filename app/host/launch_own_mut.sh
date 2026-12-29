#!/bin/bash
# 0.98 final5: planted mistakes in launch.c's launch_own() against the launch test's matrix (ne_launch_test.c own()).
#   MSYS_NO_PATHCONV=1 wsl -d PSBBN -- bash "<tree>/host/launch_own_mut.sh"
# Each plant is made in a private copy of src; a plant is killed when ne_launch_test.sh fails on it with a "FAIL own:" line
# and WITHOUT a broken build.
H="$(cd "$(dirname "$0")" && pwd)"; S="$H/../src"; W="$HOME/prism_own_mut"; rm -rf "$W"; mkdir -p "$W"
n=0; bad=0
HOME="$W/h0" bash "$H/ne_launch_test.sh" "$S" > "$W/clean.txt" 2>&1 || { echo "ABORT: the clean tree does not pass"; tail -5 "$W/clean.txt"; exit 2; }
grep -q "^FAIL\|BROKEN" "$W/clean.txt" && { echo "ABORT: the clean tree prints FAIL or BROKEN"; exit 2; }
# a run of the launch test takes minutes (its stand-in console waits as the real one does): the plants run side by side,
# each with its own copy of src and its own HOME (ne_launch_test.sh builds in $HOME), and are judged in order afterwards
plant() {	# name, old text, new text (C escapes; old must be found once)
  n=$((n + 1)); local d="$W/m$n"; mkdir "$d"; cp "$S"/*.c "$S"/*.h "$d"/; echo "$1" > "$W/m$n.name"
  python3 - "$d/launch.c" "$2" "$3" <<'PY' || { echo "BAD PLANT" > "$W/m$n.txt"; return; }
import sys
p, old, new = sys.argv[1], sys.argv[2].encode().decode("unicode_escape"), sys.argv[3].encode().decode("unicode_escape")
s = open(p, newline="", encoding="utf-8", errors="surrogateescape").read()
crlf = "\r\n" in s
s = s.replace("\r\n", "\n")
sys.exit(1) if s.count(old) != 1 else None
s = s.replace(old, new)
open(p, "w", newline="", encoding="utf-8", errors="surrogateescape").write(s.replace("\n", "\r\n") if crlf else s)
PY
  ( HOME="$W/h$n" bash "$H/ne_launch_test.sh" "$d" > "$W/m$n.txt" 2>&1; echo $? > "$W/m$n.rc" ) &
}
OWN1='\tif (plat != P_PS2 && plat != P_PS1)\n\t\treturn 0;\n\tif (plat == P_PS2 && chk.nonbc && ne_route'
plant "a PSP or PS3 start is called Prism's own" "$OWN1" '\tif (plat == P_PS2 && chk.nonbc && ne_route'
plant "only a PS2 start can be Prism's own (a PS1 start loses its cancel)" "$OWN1" '\tif (plat != P_PS2)\n\t\treturn 0;\n\tif (plat == P_PS2 && chk.nonbc && ne_route'
plant "a PSP start is asked like a PS1 start" "$OWN1" '\tif (plat != P_PS2 && plat != P_PS1 && plat != P_PSP)\n\t\treturn 0;\n\tif (plat == P_PS2 && chk.nonbc && ne_route'
plant "a PS2 start through the XMB is called Prism's own" '\t\treturn ne_direct_ready();\n' '\t\treturn 1;\n'
plant "a direct PS2 start is never Prism's own (the slim loses its cancel)" '\t\treturn ne_direct_ready();\n' '\t\treturn 0;\n'
plant "the direct start's answer is turned round" '\t\treturn ne_direct_ready();\n' '\t\treturn !ne_direct_ready();\n'
plant "the netemu route is asked on a BC console too" 'NE_ROUTE_NE)\n\t\treturn ne_direct_ready();' 'NE_ROUTE_NE || plat == P_PS2)\n\t\treturn ne_direct_ready();'
plant "the netemu route is not asked for whether netemu is installed" 'chk.ne == NE_INSTALLED, g->kind, g->where, NULL) == NE_ROUTE_NE)\n\t\treturn ne_direct_ready();' '1, g->kind, g->where, NULL) == NE_ROUTE_NE)\n\t\treturn ne_direct_ready();'
plant "a disc the XMB starts is called Prism's own" '\t\treturn plat == P_PS2 ? chk.ps2_ok != 0 : sysFsStat(PS1EMU, &st) == 0;\n' '\t\treturn 1;\n'
plant "no disc start is Prism's own" '\t\treturn plat == P_PS2 ? chk.ps2_ok != 0 : sysFsStat(PS1EMU, &st) == 0;\n' '\t\treturn 0;\n'
plant "a PS2 disc is asked the PS1 question" '\t\treturn plat == P_PS2 ? chk.ps2_ok != 0 : sysFsStat(PS1EMU, &st) == 0;\n' '\t\treturn sysFsStat(PS1EMU, &st) == 0;\n'
plant "a PS1 disc is asked the PS2 question" '\t\treturn plat == P_PS2 ? chk.ps2_ok != 0 : sysFsStat(PS1EMU, &st) == 0;\n' '\t\treturn chk.ps2_ok != 0;\n'
plant "a PS1 disc with no PS1 emulator is called Prism's own" 'chk.ps2_ok != 0 : sysFsStat(PS1EMU, &st) == 0;\n' 'chk.ps2_ok != 0 : 1;\n'
plant "the disc question is asked of every game" '\tif (g->kind == 4)\n\t\treturn plat == P_PS2 ?' '\tif (g->kind == 4 || g->kind == 0)\n\t\treturn plat == P_PS2 ?'
plant "an image file is never Prism's own" 'sysFsStat(PS1EMU, &st) == 0;\n\treturn 1;\n}' 'sysFsStat(PS1EMU, &st) == 0;\n\treturn 0;\n}'
wait
for i in $(seq 1 $n); do
  name="$(cat "$W/m$i.name")"; rc="$(cat "$W/m$i.rc" 2>/dev/null || echo none)"
  if grep -q "BAD PLANT" "$W/m$i.txt"; then echo "BAD PLANT  $name"; bad=$((bad + 1))
  elif grep -q "BROKEN" "$W/m$i.txt"; then echo "BROKEN  $name"; bad=$((bad + 1))
  elif [ "$rc" != 0 ] && [ "$rc" != none ] && grep -q "^FAIL own:" "$W/m$i.txt"; then echo "killed  $name | $(grep -c '^FAIL own:' "$W/m$i.txt") FAIL lines, first: $(grep -m1 '^FAIL own:' "$W/m$i.txt" | cut -c1-120)"
  else echo "MISSED  $name"; bad=$((bad + 1)); fi
done
echo "launch_own planted mistakes: $n, not killed: $bad"
exit $((bad ? 1 : 0))
