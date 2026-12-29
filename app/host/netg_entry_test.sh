#!/bin/bash
# 0.98 test 1: the Settings page's network games entry (src/netg_entry.c) and list layout (src/set_layout.c), on the PC.
# Run from lr/app: bash host/netg_entry_test.sh
set -u -o pipefail
H="$(cd "$(dirname "$0")" && pwd)"; S="${NG_SRC:-$H/../src}"; B="$HOME/prism_app_host/netg_entry"; mkdir -p "$B"
gcc -O1 -g -Wall -Wextra -fsanitize=address,undefined -I"$S" "$H/netg_entry_test.c" "$S/netg_entry.c" "$S/set_layout.c" "$S/netgames_core.c" "$S/nsrc_core.c" "$S/netcnf.c" -o "$B/netg_entry_test" || exit 1
"$B/netg_entry_test" | tail -8
exit "${PIPESTATUS[0]}"
