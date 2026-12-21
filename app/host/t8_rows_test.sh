#!/bin/bash
# 0.97 test 8: host/t8_rows_test.c against src/mcard.c (opt_row) and src/cardpop.c (cardpop_top)
HERE="$(cd "$(dirname "$0")" && pwd)"; S="${T8_SRC:-$HERE/../src}"; B="$HOME/prism_app_host/t8rows"; mkdir -p "$B"
{ tr -d '\r' < "$S/mcard.c" | grep -m1 '^enum { OR_NET'; tr -d '\r' < "$S/mcard.c" | awk '/^static int opt_row/,/^}/'; tr -d '\r' < "$S/cardpop.c" | awk '/^int cardpop_top/,/^}/'; } > "$B/t8_rows_src.h"
grep -q opt_row "$B/t8_rows_src.h" && grep -q cardpop_top "$B/t8_rows_src.h" || { echo "t8_rows: functions not found"; exit 1; }
gcc -Wall -Wextra -fsanitize=address,undefined -I"$B" -o "$B/t" "$HERE/t8_rows_test.c" && "$B/t"
