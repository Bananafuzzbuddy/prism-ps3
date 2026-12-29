#!/bin/bash
# 0.99 test 7: "Less input delay" on the PC: src/lagfix.c and lagfix_core.c (host/lagfix_test.c), built as the package
# (both switches), with the delay switch alone, and without it; then src/ne_cfg.c's own test with the fix= cases.
#   SRC=<folder with lagfix*.c/.h and ne_cfg.c/.h>  tests another copy (host/lagfix_mut.py)
#   OUT=<folder>  keeps the start files of the package build for lr/netemu_lat82/console/start_file_check.py
exec 2>&1
H="$(cd "$(dirname "$0")" && pwd)"; S="${SRC:-$H/../src}"
W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT
python3 "$H/model_cut.py" "$H/../src/check.c" "$W/model_real.c" || exit 2
rc=0
for m in both lag vid; do
	d=; [ $m = both ] && d="-DPRISM_NE_LAGFIX=1 -DPRISM_NE_VIDEO=1"; [ $m = lag ] && d="-DPRISM_NE_LAGFIX=1"; [ $m = vid ] && d="-DPRISM_NE_VIDEO=1"
	gcc -std=gnu99 -O1 -g -fsanitize=address,undefined -Wall -Wno-unused-parameter -Wno-deprecated-declarations $d -I"$S" -I"$H/stub_sysfs" -I"$H/stub_ne" -I"$H/stub" -I"$H/../src" \
		"$H/lagfix_test.c" "$S/lagfix.c" "$S/lagfix_core.c" "$H/vidset_glue_pc.c" "$H/../src/vidset_core.c" "$H/../src/ne_gate.c" "$H/../src/gameset.c" "$S/ne_cfg.c" "$W/model_real.c" -o "$W/v$m" > "$W/b$m.txt" 2>&1 \
		|| { echo "BROKEN: lagfix_test does not build ($m)"; grep -m 8 error "$W/b$m.txt"; exit 2; }
	grep -q 'warning' "$W/b$m.txt" && { echo "FAIL the build ($m) has warnings:"; grep -m 6 -A2 'warning' "$W/b$m.txt"; rc=1; }
	mkdir "$W/w$m"
	o=; [ $m = both ] && [ -n "$OUT" ] && { rm -rf "$OUT"; mkdir -p "$OUT"; o="$OUT"; }
	"$W/v$m" "$W/w$m" "$o" > "$W/o$m.txt"; [ $? = 0 ] || rc=1
	grep -v '^PASS\|^ok ' "$W/o$m.txt" | tail -8
	grep -q "^lagfix_test: [0-9]* checks, 0 FAILED$" "$W/o$m.txt" || rc=1
done
# the start file's own test (the fix= cases are in it), against the same ne_cfg.c
gcc -O1 -Wall -I"$S" -I"$H/../src" "$H/ne_cfg_test.c" "$S/ne_cfg.c" -o "$W/c" > "$W/bc.txt" 2>&1 || { echo "BROKEN: ne_cfg_test does not build"; grep -m 8 error "$W/bc.txt"; exit 2; }
"$W/c" > "$W/oc.txt"; [ $? = 0 ] || rc=1
grep '^FAIL' "$W/oc.txt" | head -8; tail -1 "$W/oc.txt"
grep -q "^ne_cfg: [0-9]* checks, 0 failed$" "$W/oc.txt" || rc=1
# the texts the row shows are the texts whose width host/vid_render.sh measures
python3 - "$H/../src/screens.c" "$H/vid_shots.inc" <<'PY' || rc=1
import re, sys
sc = open(sys.argv[1], encoding="utf-8").read(); sh = open(sys.argv[2], encoding="utf-8").read()
want = re.findall(r't == PR_LAG \? "([^"]*)"', sc) + re.findall(r'defined\(PRISM_NE_LAGFIX\)[^\n]*\n\t\t(?:: t == PR_RESET \? |text_centre\(F_SMALL, 320, 228, 0, DIM, )"([^"]*)"', sc)
bad = [w for w in want if '"%s"' % w not in sh]
print("lagfix texts: %d in screens.c, %d not measured by vid_render%s" % (len(want), len(bad), "".join("\n  " + b for b in bad)))
sys.exit(1 if bad or len(want) != 3 else 0)
PY
exit $rc
