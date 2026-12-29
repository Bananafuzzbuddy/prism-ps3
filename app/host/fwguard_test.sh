#!/bin/bash
# 0.98: bash host/fwguard_test.sh [src dir]   (WSL). src/fwguard.h, the XMB modules' reader of fw_row.bin, against the app's
# writer, under ASan + UBSan. Exit 0 only if the build worked AND the test printed "0 failed"; a build break is BROKEN
# (exit 3), a failed check exit 1.
set -o pipefail
H="$(cd "$(dirname "$0")" && pwd)"; S="${1:-$H/../src}"; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover -I"$S" "$H/fwguard_test.c" "$S/fwrow_core.c" -o "$T/t" || { echo BROKEN; exit 3; }
"$T/t" > "$T/out" 2>&1; rc=$?
cat "$T/out"
[ $rc -eq 0 ] && grep -q ", 0 failed$" "$T/out" || { [ $rc -eq 0 ] && echo "no result line"; exit 1; }
exit 0
