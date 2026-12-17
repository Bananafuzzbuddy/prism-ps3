#!/bin/bash
# NEPATCH2 tests. usage: MSYS_NO_PATHCONV=1 wsl -d PSBBN -- bash ne_own_patch2.sh [dir of ne_own.c] [full]
# "full" = also ne_own_prepare on the real stock file with the user's own keys (read, never printed or copied)
set -o pipefail
H="$(cd "$(dirname "$0")" && pwd)"; SW="/path/to/PS3 software"; A="$SW/lr/app"; TP="$SW/lr/third_party"; NE="$SW/lr/netemu"; W="$SW/lr/netemu_rel_wifi"
export ASAN_OPTIONS=detect_leaks=0	# the test itself frees nothing at its end
D="${1:-$H}"; T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
gcc -std=gnu99 -O1 -g ${SAN--fsanitize=address,undefined -fno-sanitize-recover=undefined} -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations -I"$D" -I"$A/src" -I"$NE/selfkit_cr" -I"$TP/BearSSL/inc" -I"$TP/zlib" \
  "$H/ne_own_patch2_test.c" "$A/src/sk_crypto.c" "$NE/selfkit_cr/selfkit.c" "$TP"/zlib/{adler32,compress,crc32,deflate,inffast,inflate,inftrees,trees,zutil,uncompr}.c \
  "$TP/BearSSL/build_host/libbearssl.a" -o "$T/t" || { echo BROKEN build; exit 3; }
K="$SW/ps3tools/ps3tools/tools/scetool/data"
set -- "$SW/re/work/ps2_netemu.elf" "$W/../netemu_rel_wifi_dns/rel_ne64dns/ne64dns_v2.nepatch" $([ "$2" = full ] && echo x)
if [ "$3" = x ]; then "$T/t" "$1" "$2" "$K/keys" "$K/ldr_curves" "$NE/backup/flash_before_ne_192-168-40-17_20261202_233848.self" "$W/out/ps2_netemu_ne.self"; else "$T/t" "$1" "$2"; fi
