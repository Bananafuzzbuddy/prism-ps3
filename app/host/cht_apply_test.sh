#!/bin/bash
# The pure gather core (host/cht_apply_test.c + src/cht_apply.c, links pnach.c + cht_core.c). Exit code = failures.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
S="${CA_SRC:-$HERE/../src}"
B="$HOME/prism_app_host/cht_apply_test"
rm -rf "$B"; mkdir -p "$B"
gcc -O1 -g -Wall -Wextra -Wno-unused-function -Werror -fsanitize=address,undefined -I"$S" \
	"$HERE/cht_apply_test.c" "$S/cht_apply.c" "$S/pnach.c" "$S/cht_core.c" -o "$B/t" || { echo "BUILD-BROKEN"; exit 99; }
"$B/t"
