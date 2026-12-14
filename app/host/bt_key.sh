#!/bin/bash
# src/bt_key.c on the PC (host/bt_key_test.c). The real registry copies (lr/opl/btds4/bootparam, LOCAL ONLY) are run
# through the PC script into a temp folder that is deleted afterwards; verdicts only, no key or address printed.
#   MSYS_NO_PATHCONV=1 wsl -d PSBBN -- bash "/path/to/PS3 software/lr/app/host/bt_key.sh"
set -o pipefail
A="/path/to/PS3 software/lr/app"; BP="/path/to/PS3 software/lr/opl/btds4/bootparam"
S=$(mktemp -d); trap 'rm -rf "$S"' EXIT
gcc -std=gnu99 -O2 -Wall -Wextra -I"$A/src" "$A/host/bt_key_test.c" "$A/src/bt_key.c" -o "$S/t" || { echo BROKEN build; exit 3; }
args=()
for r in "$BP"/xRegistry_*.sys; do
  [ -f "$r" ] || continue
  k="$S/$(basename "$r" .sys).key"
  python3 "$A/../opl/btds4/make_bt_key.py" "$r" "$k" > /dev/null || { echo "make_bt_key.py failed on $(basename "$r")"; exit 3; }
  args+=("$r" "$k")
done
"$S/t" "${args[@]}"
