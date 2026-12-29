#!/bin/bash
# Vacuity check: plant two mistakes in cht_launch.c; each MUST be killed (the test prints FAIL). Exit 0 only if both die.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; S="$HERE/../src"; W="$HOME/prism_cl_mut"
rm -rf "$W"; mkdir -p "$W"
dead=0; total=0
run() { # name  perl-edit
  total=$((total+1)); local d="$W/$1"; mkdir -p "$d/src" "$d/w"; cp "$S/cht_launch.h" "$d/src/"
  perl -0pe "$2" "$S/cht_launch.c" > "$d/src/cht_launch.c"
  if ! diff -q "$S/cht_launch.c" "$d/src/cht_launch.c" >/dev/null; then :; else echo "PLANT-NOOP $1"; return; fi
  gcc -O1 -Wall -Wextra -Wno-unused-function -fsanitize=address,undefined -I"$d/src" \
    "$HERE/cht_launch_test.c" "$d/src/cht_launch.c" -o "$d/t" 2>"$d/build.txt" || { echo "BUILD-BROKEN $1"; return; }
  if "$d/t" "$d/w" 2>&1 | grep -q "^FAIL"; then echo "KILLED $1"; dead=$((dead+1)); else echo "SURVIVED $1 (test is vacuous here)"; fi
}
# 1: neuter the read-back guard (pretend the file always matches)
run readback 's/if \(got != len \|\| memcmp\(back, body, \(size_t\)len\)\)/if (0)/'
# 2: drop the ALWAYS-remove-first block
run remove_first 's/\tif \(o->unlink\(path\)\)\n\t\treturn CL_E_RM;\n//'
echo "killed $dead of $total"
[ "$dead" = "$total" ]
