#!/bin/bash
# the pick screen compiled for the PS3 on top of the landing tree ($1, default app_099ui1): apply only, apply + fetch, fetch only, neither
HERE="$(cd "$(dirname "$0")/.." && pwd)"; L="$HERE/../${1:-app_099ui1}"; TREE="$HERE/../tree/ps2emu_stage2/prism"; TP="$HERE/../third_party"
export PS3DEV="$HOME/ps3dev/ps3dev"; export PSL1GHT="$PS3DEV"; export PATH="$PS3DEV/bin:$PS3DEV/ppu/bin:/usr/bin:/bin"
B="$HOME/prism_pick_ppu"; rm -rf "$B"; mkdir -p "$B"; cp -r "$L/src" "$B/src"
MINE="patchpick patchpick_core patchui patchimg pn_fetch_core cht_build cht_apply cht_launch pnach cht_core"
for f in $MINE; do cp "$HERE/src/$f".[ch] "$B/src/" 2>/dev/null; done
CF=(-O2 -Wall -Wextra -Werror -Wno-format-truncation -mcpu=cell -mhard-float -fmodulo-sched -ffunction-sections -fdata-sections -DPRISM_LR=5 -DPS2GXEMU -DLR_APP -DUI_RSX
 "-I$PSL1GHT/ppu/include" "-I$B/src" "-I$B/src/stub" "-I$TREE" "-I$TP/BearSSL/inc" "-I$TP/bearssl_ppu"); rc=0
for v in "-DPRISM_PATCH_APPLY=1" ""; do
  echo "== [$v]"; for f in $MINE; do ppu-gcc "${CF[@]}" $v -c "$B/src/$f.c" -o "$B/$f.o" || { rc=1; echo "FAILED $f"; }; done
  ppu-size "$B"/{patchpick,patchpick_core,patchui,patchimg}.o
done
echo "exit $rc"; exit $rc
