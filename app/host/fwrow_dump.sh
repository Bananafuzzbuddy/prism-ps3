#!/bin/bash
# 0.98: bash host/fwrow_dump.sh <folder>   (WSL). Every row's fw_row.bin from the app's own writer, for the modules' stand-ins.
set -e -o pipefail
H="$(cd "$(dirname "$0")" && pwd)"; S="$H/../src"; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
[ -n "$1" ] || { echo "usage: fwrow_dump.sh <folder>"; exit 2; }
mkdir -p "$1"
gcc -std=gnu99 -O1 -Wall -Wextra -Werror -I"$S" "$H/fwrow_dump.c" "$S/fwrow_core.c" -o "$T/d"
"$T/d" "$1"
