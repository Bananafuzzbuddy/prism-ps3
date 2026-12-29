#!/bin/bash
# 0.99: ne_prism_exact() on a stand-in disk (host/ne_exact_test.c). usage: ne_exact.sh <old.nepatch> <new.nepatch>; SRC=<other src folder>
set -o pipefail
H="$(cd "$(dirname "$0")" && pwd)"; SW="/path/to/PS3 software"; S="${SRC:-$H/../src}"; TP="$SW/lr/third_party"; NE="$SW/lr/netemu"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; K="$SW/ps3tools/ps3tools/tools/scetool/data"
gcc -std=gnu99 -O1 -g -fsanitize=address,undefined -DPRISM_NE_CARD32=1 -Wall -Wno-unused-parameter -Wno-deprecated-declarations -I"$S" -I"$H/stub_noship" -I"$H/stub_sysfs" -I"$H/stub" -I"$NE/selfkit_cr" -I"$TP/BearSSL/inc" -I"$TP/zlib" \
  "$H/ne_exact_test.c" "$S"/{ne_prism,ne_keep,ne_install,ne_gate,ne_cfg,ne_own,sk_crypto,sha256,vidset_core}.c "$NE/selfkit_cr/selfkit.c" "$TP"/zlib/{adler32,compress,crc32,deflate,inffast,inflate,inftrees,trees,zutil,uncompr}.c \
  "$TP/BearSSL/build_host/libbearssl.a" -o "$T/t" || { echo BROKEN build; exit 3; }
ASAN_OPTIONS=detect_leaks=0 "$T/t" "$1" "$2" "$NE/backup/flash_before_ne_192-168-40-17_20261202_233848.self" "$K/keys" "$K/ldr_curves" "$NE/out_ne19rel/ps2_netemu_ne.self"
