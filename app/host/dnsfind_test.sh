#!/bin/bash
# PC test of src/dnsfind_core.c. usage: bash host/dnsfind_test.sh   (SET_SRC = another src folder, for planted faults)
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
S="${SET_SRC:-$HERE/../src}"
B="${DNSFIND_W:-$HOME/prism_app_host/dnsfind_test}"
mkdir -p "$B"
gcc -O2 -Wall -Wextra -Werror -I"$S" "$HERE/dnsfind_test.c" "$S/dnsfind_core.c" -o "$B/dnsfind_test"
"$B/dnsfind_test"
