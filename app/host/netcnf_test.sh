#!/bin/bash
# src/netcnf.c on the PC (12-08):  bash host/netcnf_test.sh
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
B="$HOME/prism_app_host/netcnf"
mkdir -p "$B"
gcc -O1 -Wall -Wextra -fsanitize=address,undefined -I"$HERE/../src" "$HERE/netcnf_test.c" "$HERE/../src/netcnf.c" -o "$B/netcnf_test" || exit 2
"$B/netcnf_test"
