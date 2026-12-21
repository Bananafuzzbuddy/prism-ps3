#!/bin/bash
# 12-19: bash host/fwrow_test.sh [src dir]   (WSL). The firmware row lookup / compiled-in test / fw_row.bin, under ASan + UBSan.
# Exit 0 only if the build worked AND the test printed "0 failed"; a build break is BROKEN (exit 3), a failed check exit 1.
set -o pipefail
H="$(cd "$(dirname "$0")" && pwd)"; S="${1:-$H/../src}"; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover -I"$S" "$H/fwrow_test.c" "$S/fwrow_core.c" -o "$T/t" || { echo BROKEN; exit 3; }
"$T/t" > "$T/out" 2>&1; rc=$?
cat "$T/out"
[ $rc -eq 0 ] && grep -q ", 0 failed$" "$T/out" || { [ $rc -eq 0 ] && echo "no result line"; exit 1; }
exit 0
