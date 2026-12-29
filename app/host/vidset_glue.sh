#!/bin/bash
# 0.99: src/vidset.c on the PC (host/vidset_glue_test.c), with the build switch and without. SRC=<other src folder>
exec 2>&1
H="$(cd "$(dirname "$0")" && pwd)"; S="${SRC:-$H/../src}"
W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT
python3 "$H/model_cut.py" "$H/../src/check.c" "$W/model_real.c" || exit 2
rc=0
for m in 1 0; do
	d=; [ $m = 1 ] && d=-DPRISM_NE_VIDEO=1
	gcc -std=gnu99 -O1 -g -fsanitize=address,undefined -Wall -Wno-unused-parameter -Wno-deprecated-declarations $d -I"$S" -I"$H/stub_sysfs" -I"$H/stub_ne" -I"$H/stub" -I"$H/../src" \
		"$H/vidset_glue_test.c" "$H/vidset_glue_pc.c" "$S/vidset_core.c" "$H/../src/ne_gate.c" "$H/../src/gameset.c" "$H/../src/ne_cfg.c" "$W/model_real.c" -o "$W/v$m" > "$W/b$m.txt" 2>&1 \
		|| { echo "BROKEN: vidset_glue_test does not build (switch $m)"; grep -m 8 error "$W/b$m.txt"; exit 2; }
	mkdir "$W/w$m"; "$W/v$m" "$W/w$m" > "$W/o$m.txt"; [ $? = 0 ] || rc=1
	grep -v '^PASS\|^ok ' "$W/o$m.txt" | tail -6
done
exit $rc
