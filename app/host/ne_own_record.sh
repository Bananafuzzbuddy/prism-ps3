#!/bin/bash
# 0.94: the own-patch record's target line (host/ne_own_record_test.c) on the PC; no keys, no console.
#   MSYS_NO_PATHCONV=1 wsl -d PSBBN -- bash "/path/to/PS3 software/lr/app/host/ne_own_record.sh"
set -o pipefail
SW="/path/to/PS3 software"; A="$SW/lr/app"; TP="$SW/lr/third_party"; NE="$SW/lr/netemu"
S=/tmp/ne_own_record; rm -rf $S; mkdir -p $S
gcc -std=gnu99 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations -I"$A/src" -I"$NE/selfkit_cr" -I"$TP/BearSSL/inc" -I"$TP/zlib" \
  "$A/host/ne_own_record_test.c" "$A/src/ne_own.c" "$A/src/sk_crypto.c" "$NE/selfkit_cr/selfkit.c" \
  "$TP"/zlib/{adler32,compress,crc32,deflate,inffast,inflate,inftrees,trees,zutil,uncompr}.c \
  "$TP/BearSSL/build_host/libbearssl.a" -o $S/t || { echo BROKEN build; exit 3; }
$S/t "$NE/../netemu_rel_wifi_dns/rel_ne64dns/ne64dns_v2.nepatch"
