#!/bin/bash
# Host tests of the picture size setting: vidset_core.c, and ne_cfg.c's line (the app's own ne_cfg_test with the new cases).
# SRC=<folder with vidset_core.c and ne_cfg.c> to test another copy (vidset_mut.py). OUT=<folder> keeps the cfg files.
exec 2>&1
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="${SRC:-$HERE/../src}"
W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT
FL=(-O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -I"$SRC" -I"$HERE/../src")
rc=0
gcc "${FL[@]}" "$HERE/vidset_test.c" "$SRC/vidset_core.c" "$SRC/ne_cfg.c" "$HERE/../src/ne_gate.c" -o "$W/v" || { echo "BROKEN: vidset_test does not build"; exit 2; }
if [ -n "$OUT" ]; then mkdir -p "$OUT"; "$W/v" "$OUT" || rc=1; else "$W/v" || rc=1; fi
gcc "${FL[@]}" -Wno-missing-field-initializers "$HERE/ne_cfg_test.c" "$SRC/ne_cfg.c" -o "$W/c" || { echo "BROKEN: ne_cfg_test does not build"; exit 2; }
"$W/c" > "$W/c.txt"; [ $? = 0 ] || rc=1
grep -v '^PASS' "$W/c.txt" | tail -12
exit $rc
