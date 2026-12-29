#!/bin/bash
# cfg_place.c with the PS3 compiler over the landing tree's headers; switch on, then off (must leave no code)
HERE="$(cd "$(dirname "$0")/.." && pwd)"; export PS3DEV="$HOME/ps3dev/ps3dev"; export PSL1GHT="$PS3DEV"; export PATH="$PS3DEV/bin:$PS3DEV/ppu/bin:/usr/bin:/bin"
B="$HOME/prism_cfg_ppu"; rm -rf "$B"; mkdir -p "$B"; cp "$HERE"/../app_099ui1/src/*.h "$B/"; MINE="cfg_place cfgsrc cfgsrc_core typebox patchui patchimg patchpick cht_build cht_launch"; rc=0
for f in $MINE; do cp "$HERE/src/$f".[ch] "$B/"; done
for v in "-DPRISM_CONFIG_APPLY=1 -DPRISM_CONFIG_FETCH=1 -DPRISM_PATCH_APPLY=1" "-DPRISM_CONFIG_APPLY=1" ""; do echo "== [$v]"
for f in $MINE; do ppu-gcc -O2 -Wall -Wextra -Werror -Wno-format-truncation -mcpu=cell -mhard-float -DPRISM_LR=5 -DPS2GXEMU -DLR_APP -DUI_RSX "-I$PSL1GHT/ppu/include" "-I$B" "-I$HERE/../tree/ps2emu_stage2/prism" $v -c "$B/$f.c" -o "$B/$f.o" || { rc=1; echo "FAILED $f"; }; done
ppu-size "$B"/{cfg_place,cfgsrc,cfgsrc_core,typebox}.o; done
echo "exit $rc"; exit $rc
