#!/bin/bash
# 0.94: the own-patch record's target line (host/ne_own_record_test.c) on the PC; no keys, no console.
#   MSYS_NO_PATHCONV=1 wsl -d PSBBN -- bash "/path/to/PS3 software/lr/app/host/ne_own_record.sh"
set -o pipefail
SW="/path/to/PS3 software"; A="$(cd "$(dirname "$0")/.." && pwd)"; TP="$SW/lr/third_party"; NE="$SW/lr/netemu"
S="$(mktemp -d)"; trap 'rm -rf "$S"' EXIT
gcc -std=gnu99 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations -I"$A/src" -I"$NE/selfkit_cr" -I"$TP/BearSSL/inc" -I"$TP/zlib" \
  "$A/host/ne_own_record_test.c" "$A/src/ne_own.c" "$A/src/sk_crypto.c" "$NE/selfkit_cr/selfkit.c" \
  "$TP"/zlib/{adler32,compress,crc32,deflate,inffast,inflate,inftrees,trees,zutil,uncompr}.c \
  "$TP/BearSSL/build_host/libbearssl.a" -o "$S/t" || { echo BROKEN build; exit 3; }
"$S/t" "$NE/../netemu_lat82/rel_ne82fix/ne82fix_v2.nepatch"
