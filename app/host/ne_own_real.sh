#!/bin/bash
set -o pipefail
SW="/path/to/PS3 software"; A="$SW/lr/app"; TP="$SW/lr/third_party"; NE="$SW/lr/netemu"
S=/tmp/ne_own_real; rm -rf $S; mkdir -p $S
gcc -std=gnu99 -O2 -Wall -Wno-unused-parameter -Wno-deprecated-declarations -I"$A/src" -I"$NE/selfkit_cr" -I"$TP/BearSSL/inc" -I"$TP/zlib" \
  "$A/host/ne_own_real.c" "$A/src/ne_own.c" "$A/src/sk_crypto.c" "$NE/selfkit_cr/selfkit.c" \
  "$TP"/zlib/{adler32,compress,crc32,deflate,inffast,inflate,inftrees,trees,zutil,uncompr}.c \
  "$TP/BearSSL/build_host/libbearssl.a" -o $S/t || { echo BROKEN build; exit 3; }
K="$SW/ps3tools/ps3tools/tools/scetool/data"
$S/t "$K/keys" "$K/ldr_curves" "$NE/backup/flash_before_ne_192-168-40-17_20261202_233848.self" "$NE/pc_kit/${NEPATCH:-ne20crel.nepatch}" $S/cand.self || exit 1
cd "$NE/pc_kit" && python3 -c "
import sys; sys.argv=['x']; import selfdec, hashlib
" 2>/dev/null; ls -l $S/cand.self
