#!/bin/bash
# Compile-only check of src/sk_crypto.c and the vendored zlib for the PS3 PPU (WSL PSBBN, from lr/app).
cd "$(dirname "$0")/.." || exit 9
export PS3DEV="$HOME/ps3dev/ps3dev" PSL1GHT="$HOME/ps3dev/ps3dev"
export PATH="$PS3DEV/bin:$PS3DEV/ppu/bin:/usr/bin:/bin"
TP=../third_party
O=/tmp/skc_ppu; rm -rf "$O"; mkdir -p "$O"
rc=0
for f in src/sk_crypto.c "$TP"/zlib/{adler32,compress,crc32,deflate,inffast,inflate,inftrees,trees,zutil,uncompr}.c; do
  ppu-gcc -std=gnu99 -O2 -mhard-float -Wall -Wno-unused-parameter -I"$PSL1GHT/ppu/include" -Isrc -I../netemu/selfkit_cr \
    -I"$TP/BearSSL/inc" -I"$TP/zlib" -c "$f" -o "$O/$(basename "${f%.c}").o" 2>"$O/err.txt" || { echo "FAILED $f"; cat "$O/err.txt" | head -5; rc=1; }
  grep -q "warning" "$O/err.txt" && [ "$f" = src/sk_crypto.c ] && { echo "warnings in $f:"; grep warning "$O/err.txt" | head -5; }
done
[ $rc = 0 ] && echo "ppu compile OK ($(ls "$O"/*.o | wc -l) objects)"
exit $rc
