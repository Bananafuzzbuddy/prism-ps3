#!/bin/bash
# Build and run host/skc_test.c (sk_crypto against OpenSSL). Run in WSL PSBBN from lr/app:  bash host/skc_test.sh
set -o pipefail
cd "$(dirname "$0")/.." || exit 9
TP=../third_party
OUT="${SKC_OUT:-/tmp/skc_test}"
EXTRA="-O2"
[ -n "$SKC_ASAN" ] && EXTRA="-g -O0 -fsanitize=address"
gcc -std=c99 $EXTRA -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations \
    -Isrc -I../netemu/selfkit_cr -I"$TP/BearSSL/inc" -I"$TP/zlib" \
    src/sk_crypto.c host/skc_test.c "$TP"/zlib/{adler32,compress,crc32,deflate,inffast,inflate,inftrees,trees,zutil,uncompr}.c \
    "$TP/BearSSL/build_host/libbearssl.a" -lcrypto -o "$OUT" || { echo "BROKEN skc_test build"; exit 3; }
"$OUT"
