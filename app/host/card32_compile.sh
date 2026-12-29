#!/bin/bash
# The 32 MB card patch: every changed source file compiled with build_app.sh's own flags (ppu-gcc), in the three
# ways a package is built. Judged against the tree it was made from (BASE, default ../app): each file must compile,
# and must show no warning the base file does not show (line numbers taken out before comparing).
#   release as it is     -DPRISM_NO_CARD32=1                        (no 32 MB card of any kind)
#   release with it      -DPRISM_NO_CARD32=1 -DPRISM_NE_CARD32=1    (the true 32 MB card)
#   test package         -DPRISM_NE_CARD32=1                        (also the four-part card)
#   MSYS_NO_PATHCONV=1 wsl -d PSBBN -- bash "/path/to/PS3 software/lr/app_1e_card32/host/card32_compile.sh"
# Exit code = files that did not compile + files with a new warning.
HERE="$(cd "$(dirname "$0")/.." && pwd)"
BASE="${CARD32_BASE:-$HERE/../app}"
TREE="$HERE/../tree/ps2emu_stage2/prism"
export PS3DEV="${PS3DEV:-$HOME/ps3dev/ps3dev}"	# under a private HOME: give PS3DEV, or the real HOME (a session, 12-25)
export PSL1GHT="$PS3DEV"
export PATH="$PS3DEV/bin:$PS3DEV/ppu/bin:/usr/bin:/bin"
TP="$HERE/../third_party"
command -v ppu-gcc > /dev/null || { echo "FAIL  no ppu-gcc under $PS3DEV (HOME is $HOME): nothing was compiled. Set PS3DEV or run with the real HOME"; exit 99; }
[ -d "$BASE/src" ] || { echo "FAIL  no base tree at $BASE: nothing was compiled"; exit 99; }
B="$HOME/prism_app_host/card32_compile"
rm -rf "$B"; mkdir -p "$B"
bad=0
# the warnings of one file of one tree, without places: "function / warning text" lines, sorted
warn() {
    local tree="$1" f="$2" o="$3"; shift 3
    ppu-gcc -O2 -Wall -mcpu=cell -mhard-float -fmodulo-sched -ffunction-sections -fdata-sections -DPRISM_LR=5 -DPS2GXEMU -DLR_APP -DUI_RSX \
        "-I$PSL1GHT/ppu/include" "-I$tree/src" "-I$tree/src/stub" "-I$TREE" "-I$TP/BearSSL/inc" "-I$TP/bearssl_ppu" \
        "-I$HERE/../netemu/selfkit_cr" "-I$TP/zlib" "$@" -c "$tree/src/$f" -o "$o" 2>&1 \
        | grep -E "warning:|error:" | sed -E 's/^.*:[0-9]+:[0-9]+: (warning|error): /\1: /' | sort
}
way() {
    local tag="$1"; shift
    for f in vmc.c vmcw.c vmcnew.c vmcbank.c mcard.c cardpick.c help.c savefiles.c; do
        mine=$(warn "$HERE" "$f" "$B/$tag.${f%.c}.o" "$@")
        # the base knows no PRISM_NE_CARD32: its warnings are those of the same package without the new card
        base=$(warn "$BASE" "$f" "$B/base.$tag.${f%.c}.o" "$@")
        new=$(comm -23 <(echo "$mine") <(echo "$base"))
        if [ ! -f "$B/$tag.${f%.c}.o" ]; then echo "FAILED  $tag $f"; echo "$mine" | head -10; bad=$((bad+1));
        elif [ -n "$new" ]; then echo "NEW WARNING $tag $f"; echo "$new" | head -10; bad=$((bad+1));
        else echo "   ok   $tag $f   ($(echo "$mine" | grep -c warning) warnings, all in the base too)"; fi
    done
}
way release -DPRISM_NO_CARD32=1
way release32 -DPRISM_NO_CARD32=1 -DPRISM_NE_CARD32=1
way test -DPRISM_NE_CARD32=1
echo "$bad bad"
exit $bad
