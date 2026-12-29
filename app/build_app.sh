#!/bin/bash
# Build the Prism PS3 app (PSL1GHT, WSL distro PSBBN) into out/prism_app.pkg.
#   bash build_app.sh            (from WSL; called from Windows as wsl -d PSBBN -- bash <this file>)
# The card reader is lr/tree/ps2emu_stage2/prism/lr_fs.c compiled UNCHANGED (one source for the
# stage2 and the app). Do not build while emu/mutate5.py is running: it plants bugs in that file.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
TREE="$HERE/../tree/ps2emu_stage2/prism"
export PS3DEV="$HOME/ps3dev/ps3dev"
export PSL1GHT="$PS3DEV"
export PATH="$PS3DEV/bin:$PS3DEV/ppu/bin:/usr/bin:/bin"
TITLE="Prism Launcher"
APPID="PRSM00001"
CONTENTID="UP0001-${APPID}_00-0000000000000000"
# 12-04: PRISM_APP_BUILD / PRISM_APP_OUT put the build and the package elsewhere (a trial build that must not replace out/)
B="${PRISM_APP_BUILD:-$HERE/build}"
OUT="${PRISM_APP_OUT:-$HERE/out}"
rm -rf "$B"; mkdir -p "$B/pkg/USRDIR" "$OUT"

# an array: the project path holds a space ("PS3 software")
# v0.57: BearSSL (third_party/build_bearssl.sh) for the Game covers page's HTTPS (src/net.c)
TP="$HERE/../third_party"
[ -f "$TP/bearssl_ppu/libbearssl.a" ] && [ -f "$TP/bearssl_ppu/ta_mozilla.c" ] || { echo "BearSSL is not built: bash third_party/build_bearssl.sh"; exit 1; }
# v0.60: -DLR_APP adds lr_fs.c's lr_fs_run (the open file's sector runs) to the app's copy only
# v0.67: -DUI_RSX = the RSX draws the screens (src/gfx.c, the gx_ half of src/ui.c); the CPU drawing stays in as the fallback
CFLAGS=(-O2 -Wall -mcpu=cell -mhard-float -fmodulo-sched -ffunction-sections -fdata-sections -DPRISM_LR=5 -DPS2GXEMU -DLR_APP -DUI_RSX
 "-I$PSL1GHT/ppu/include" "-I$HERE/src" "-I$HERE/src/stub" "-I$TREE" "-I$TP/BearSSL/inc" "-I$TP/bearssl_ppu"
 "-I$HERE/../netemu/selfkit_cr" "-I$TP/zlib")
# 0.93 (12-10): OPL_HW_M17=1 = the second package: the A01 gets the M17 carrier too (src/opl_core.c HW_ISO_*), version "0.93 M17-both"
OPL_HW_M17="${OPL_HW_M17:-0}"
if [ "$OPL_HW_M17" = 1 ]; then CFLAGS+=(-DOPL_HW_CARRIER_M17=1); fi
# 0.97 release prep (Bananafuzzbuddy/manager 12-19): the four-part 32 MB card is OUT of the app unless PRISM_CARD32=1 (test only)
PRISM_CARD32="${PRISM_CARD32:-0}"
if [ "$PRISM_CARD32" != 1 ]; then CFLAGS+=(-DPRISM_NO_CARD32=1); else echo "PRISM_CARD32=1: TEST package (32 MB card), not for release"; fi
# The TRUE 32 MB card (one file with a mark, src/card32.h; Bananafuzzbuddy 12-24: "creating a memory card in prism lets you choose
# between 8mb and 32mb"). PRISM_NE_CARD32=1 says: the netemu patch this package carries reads such a card (ne76mc or
# later). Checked below against the .nepatch that is packed, by the target ELF it names. Default 0: no choice, no such card.
PRISM_NE_CARD32="${PRISM_NE_CARD32:-0}"
# ne76mc_v2 (lr/netemu_mc76/rel_ne76mc/PATCH.md), then ne77vo_v2 (lr/netemu_vid77/rel_ne77vo: ne76mc + the picture choice, same
# card code). A later patch is added here, with a space. ne75mc (f84d3adf) was a test build and is not in the list.
# 0.99 test 6: + ne80vo_v2 (lr/netemu_vid80/rel_ne80vo: ne77vo + the PS menu at its right size at 1080, same card code).
# 0.99 test 7: + ne81fix_v2 (lr/netemu_lat81/rel_ne81fix: ne80vo + less input delay). Its card code is ne80vo's with ONE change
# (src/ne_card.c marked(): a disk error at the mark of a 32 MB card leaves the slot empty for that start; before, the card
# was shown as 8 MB). Which files count as 32 MB cards is the same.
# 0.99 test 8: + ne82fix_v2 (lr/netemu_lat82/rel_ne82fix: ne81fix + one word for a DS3 on its cable). Same card code as ne81fix.
NE_CARD32_TARGETS="248327b79418a6fc3086c22787dee2c11052a3ee 2a2843709d87da2000f1b761d0d96af08cbb22d2 997267a1fe1176ecebdcf1a993bc95a8f7f93c03 c31c1ab2c158e1115a36d442b3888cd328b7034f 10fa8e36a6fbbe16c7b6b78d5ee1730f589350c9"
if [ "$PRISM_NE_CARD32" = 1 ]; then
    [ "${NE_OWN:-0}" = 1 ] || { echo "PRISM_NE_CARD32=1 needs NE_OWN=1 (the package must carry the netemu patch for it): refused"; exit 1; }
    CFLAGS+=(-DPRISM_NE_CARD32=1); echo "PRISM_NE_CARD32=1: the 8 MB / 32 MB card choice is in this package"
fi
# 0.99: the picture size setting (src/vidset.h; Bananafuzzbuddy 12-25: per game, with a default in SETTINGS). PRISM_NE_VIDEO=1 says:
# the netemu patch this package carries reads the "video=" line of a start. The rows are then in the package; whether
# they can be used on a console is asked there (ne_prism_exact). Checked against the packed patch's target below.
PRISM_NE_VIDEO="${PRISM_NE_VIDEO:-0}"
NE_VIDEO_TARGETS="2a2843709d87da2000f1b761d0d96af08cbb22d2 997267a1fe1176ecebdcf1a993bc95a8f7f93c03 c31c1ab2c158e1115a36d442b3888cd328b7034f 10fa8e36a6fbbe16c7b6b78d5ee1730f589350c9"	# ne77vo_v2 (lr/netemu_vid77/rel_ne77vo/PATCH.md), ne80vo_v2 (lr/netemu_vid80/rel_ne80vo/PATCH.md), ne81fix_v2 (lr/netemu_lat81/README.md), ne82fix_v2 (lr/netemu_lat82); a later patch is added here, with a space
if [ "$PRISM_NE_VIDEO" = 1 ]; then
    [ "${NE_OWN:-0}" = 1 ] || { echo "PRISM_NE_VIDEO=1 needs NE_OWN=1 (the package must carry the netemu patch for it): refused"; exit 1; }
    CFLAGS+=(-DPRISM_NE_VIDEO=1); echo "PRISM_NE_VIDEO=1: the PS2 picture size setting is in this package"
fi
# 0.99 test 7: less input delay (src/lagfix.h; Bananafuzzbuddy 12-27: in 0.99, on by default, with an off switch per game).
# PRISM_NE_LAGFIX=1 says: the netemu patch this package carries reads the "fix=" line of a start AND is in the list below. The
# game page's row is then in the package; whether it can be used on a console is asked there (ne_prism_exact). Checked
# against the packed patch's target below. The row sits with the Picture size row and the Reset texts name both and
# the patches, so the switch needs those two.
PRISM_NE_LAGFIX="${PRISM_NE_LAGFIX:-0}"
# 0.99 test 8 (12-28): ne81fix (c31c1ab2) reads the line too and is NOT in this list any more. With the fix on it stopped the
# whole emulator on the slim (12-27/28) when the PS button was pressed with a DS3 on its cable: no package may carry the
# row with it. ne82fix is ne81fix with that repaired.
NE_LAGFIX_TARGETS="10fa8e36a6fbbe16c7b6b78d5ee1730f589350c9"	# ne82fix_v2 (lr/netemu_lat82); a later patch is added here, with a space
if [ "$PRISM_NE_LAGFIX" = 1 ]; then
    [ "${NE_OWN:-0}" = 1 ] || { echo "PRISM_NE_LAGFIX=1 needs NE_OWN=1 (the package must carry the netemu patch for it): refused"; exit 1; }
    [ "$PRISM_NE_VIDEO" = 1 ] && [ "${PRISM_PATCH_APPLY:-0}" = 1 ] || { echo "PRISM_NE_LAGFIX=1 needs PRISM_NE_VIDEO=1 and PRISM_PATCH_APPLY=1 (the game page's texts name all three): refused"; exit 1; }
    CFLAGS+=(-DPRISM_NE_LAGFIX=1); echo "PRISM_NE_LAGFIX=1: the PS2 'Less input delay' row is in this package"
fi
# 0.99 (Bananafuzzbuddy 12-25): the HOME screen's icon row (network, controllers, memory cards, settings; src/screens.c bar_*).
PRISM_HOME_BAR="${PRISM_HOME_BAR:-0}"
if [ "$PRISM_HOME_BAR" = 1 ]; then CFLAGS+=(-DPRISM_HOME_BAR=1); echo "PRISM_HOME_BAR=1: the HOME screen has the icon row"; fi
# 0.99: the patch apply path (src/cht_build.c: a game's picked cheat or patch file -> /dev_hdd0/tmp/prism_cheats.cht at a PS2
# start under netemu; launch.c). Reads the console's own USRDIR only; downloads nothing.
PRISM_PATCH_APPLY="${PRISM_PATCH_APPLY:-0}"
if [ "$PRISM_PATCH_APPLY" = 1 ]; then
    [ "${NE_OWN:-0}" = 1 ] || { echo "PRISM_PATCH_APPLY=1 needs NE_OWN=1 (the cheat engine is in the package's own netemu patch): refused"; exit 1; }
    CFLAGS+=(-DPRISM_PATCH_APPLY=1); echo "PRISM_PATCH_APPLY=1: a picked cheat or patch file is applied at a PS2 start"
fi
# 0.99: config apply (src/cfg_place.c: a game's config from the player's own installed PS2 config pack, put beside the image
# at a PS2 start under netemu; launch.c). Nothing is downloaded or shipped; Settings has its on / off row (src/cfgset.c).
PRISM_CONFIG_APPLY="${PRISM_CONFIG_APPLY:-0}"
if [ "$PRISM_CONFIG_APPLY" = 1 ]; then CFLAGS+=(-DPRISM_CONFIG_APPLY=1); echo "PRISM_CONFIG_APPLY=1: a game's config from the installed PS2 config pack is used at a PS2 start"; fi
# 0.99 (Bananafuzzbuddy 12-25, "option C"): configs from an https address the player types (src/cfgsrc.c). Prism names no site; one game
# per press; the certificate must be good (net.c).
PRISM_CONFIG_FETCH="${PRISM_CONFIG_FETCH:-0}"
if [ "$PRISM_CONFIG_FETCH" = 1 ]; then
    [ "${PRISM_CONFIG_APPLY:-0}" = 1 ] || { echo "PRISM_CONFIG_FETCH=1 needs PRISM_CONFIG_APPLY=1 (a fetched config is used through config apply): refused"; exit 1; }
    CFLAGS+=(-DPRISM_CONFIG_FETCH=1); echo "PRISM_CONFIG_FETCH=1: a config can be fetched from an https address the player types"
fi
# 0.99 test 9 (Bananafuzzbuddy 12-28: "a single typed address ... that covers configs, .pnach patches, cheats"): patch files (.pnach) and
# cheat files (.cht) from https addresses the player types, as configs above (src/filesrc.c). Prism names no site and has none built
# in.
PRISM_FILE_FETCH="${PRISM_FILE_FETCH:-0}"
if [ "$PRISM_FILE_FETCH" = 1 ]; then
    [ "$PRISM_CONFIG_FETCH" = 1 ] && [ "${PRISM_PATCH_APPLY:-0}" = 1 ] || { echo "PRISM_FILE_FETCH=1 needs PRISM_CONFIG_FETCH=1 and PRISM_PATCH_APPLY=1 (the same address box; the files go into the pick screen's list): refused"; exit 1; }
    CFLAGS+=(-DPRISM_FILE_FETCH=1); echo "PRISM_FILE_FETCH=1: a patch or cheat file can be fetched from an https address the player types"
fi
# a session, 12-24: with the bench pins a bench netemu in flash (ne66ns, ne70uhs, ne72hs, ne64ct) counts as installed
# (src/ne_prism.c), and none of those reads a 32 MB card: the two switches never go together
# 12-05: option A's SELF library (the clean-room GPL-3.0 selfkit_cr; never lr/netemu/selfkit) and zlib for src/sk_crypto.c
for f in "$HERE"/src/*.c "$TREE/lr_fs.c" "$HERE/../netemu/selfkit_cr/selfkit.c" \
         "$TP"/zlib/{adler32,compress,crc32,deflate,inffast,inflate,inftrees,trees,zutil,uncompr}.c; do
    ppu-gcc "${CFLAGS[@]}" -c "$f" -o "$B/$(basename "${f%.c}").o"
done
# v0.67: the two RSX programs (src/shaders), compiled by cgcomp and linked in as data the way PSL1GHT's
# ppu_rules / data_rules do (bin2s names the symbols prism_v_vpo and prism_f_fpo). cgcomp loads NVIDIA's
# Cg library at run time: third_party/get_cg.sh puts libCg.so in ~/cg
CGLIB="$HOME/cg/usr/lib64"
[ -f "$CGLIB/libCg.so" ] || { echo "the Cg library is missing: bash third_party/get_cg.sh"; exit 1; }
LD_LIBRARY_PATH="$CGLIB" cgcomp -v "$HERE/src/shaders/prism_v.vcg" "$B/prism_v.vpo" > /dev/null
LD_LIBRARY_PATH="$CGLIB" cgcomp -f "$HERE/src/shaders/prism_f.fcg" "$B/prism_f.fpo" > /dev/null
# the names and slots src/gfx.c looks up must be in the compiled programs, or the RSX path stays off everywhere
python3 "$HERE/host/shader_check.py" "$B/prism_v.vpo" "$B/prism_f.fpo" | tail -1 | grep -q "shader check: ok" || { echo "the compiled RSX programs are not what gfx.c expects"; exit 1; }
(cd "$B" && bin2s -a 64 prism_v.vpo | ppu-as -o prism_v_vpo.o && bin2s -a 64 prism_f.fpo | ppu-as -o prism_f_fpo.o)
# v0.26: import stub for cellGameExec (sprx/gameexec), built the way PSL1GHT builds its own stubs
GX="$HERE/sprx/gameexec"
ppu-gcc -mhard-float -fmodulo-sched -ffunction-sections -fdata-sections -mregnames -mcpu=cell -D__ASSEMBLY__ \
    -Wa,-mcell -iquote "$GX" "-I$PSL1GHT/ppu/include" -c "$GX/exports.S" -o "$B/gx_exports.o"
ppu-gcc -S -m32 -iquote "$GX" "-I$PSL1GHT/ppu/include" "$GX/libexport.c" -o "$B/gx_libexport.S"
ppu-gcc -c "$B/gx_libexport.S" -o "$B/gx_libexport.o"
ppu-ld -r "$B/gx_exports.o" "$B/gx_libexport.o" -o "$B/gx_sprx.o"
rm -f "$B/gx_exports.o" "$B/gx_libexport.o" "$B/gx_libexport.S"
ppu-gcc -mhard-float -Wl,--gc-sections -Wl,-Map,"$B/prism_app.map" "$B"/*.o "$TP/bearssl_ppu/libbearssl.a" -L"$PSL1GHT/ppu/lib" \
    -lrsx -lgcm_sys -lio -ljpgdec -lpngdec -lnet -lnetctl -lsysutil -lsysmodule -lsysfs -laudio -lrt -llv2 -lm -o "$B/prism_app.elf"
ppu-strip "$B/prism_app.elf" -o "$B/prism_app_s.elf"
sprxlinker "$B/prism_app_s.elf"
make_self_npdrm "$B/prism_app_s.elf" "$B/pkg/USRDIR/EBOOT.BIN" "$CONTENTID" > /dev/null
cp "$HERE/../launcher/art/prism_launcher_icon.png" "$B/pkg/ICON0.PNG"
# v0.36: the start-up feature's boot disc and autostart.bat are no longer built (removed; boot/ keeps
# their sources). BD still holds the helper tools below.
BD="$B/bootdisc"
mkdir -p "$BD"
# v0.32: the intro's sound, rendered here by the same code (src/intro_synth.c): the console took
# 1.2 s to compute it before the intro could start (intro_sound.c loads this file instead)
gcc -O2 -I"$HERE/src" "$HERE/host/introwav.c" "$HERE/src/intro_synth.c" -lm -o "$BD/introwav"
"$BD/introwav" "$B/pkg/USRDIR/intro.wav" > /dev/null
# v0.15: the files the in-app PS2 setup installs (setup.c). The helper must be the stage2 build the
# scenario suite last passed (lr/out/lr_g5.tested holds its sha256): refuse to package anything else.
mkdir -p "$B/pkg/USRDIR/setup"
WANT="$(cat "$HERE/../out/lr_g5.tested")"
HAVE="$(sha256sum "$HERE/../out/lr_g5.bin" | cut -c1-64)"
if [ "$WANT" != "$HAVE" ]; then echo "lr_g5.bin is not the tested build ($HAVE vs $WANT)"; exit 1; fi
cp "$HERE/../out/lr_g5.bin" "$B/pkg/USRDIR/setup/prism_stage2.bin"
# v0.54: the A01 helper (CECHA / CECHB, ps2_emu): only the build the A01 scenario suite passed.
# v0.82: lr_hw5a (2026-11-27-a01a, from a CECHA01 tester's 0.81 logs: a USB device answering at address 127;
# lr/re_notes/a01_first_log_2026-11-27.md; A01 suite 88 scenarios, 0 failed) in place of lr_hw5k11
# 0.86.1: lr_hw5c (2026-11-29-a01c, the OPL owner's ship set lr/opl/carrier/out/release_087_a01, SHIPSET_087_A01.md):
# at stage2 entry it waits up to 3 s for ps2_emu's Bluetooth to be addressed before it resets the reader's port (the
# 0.86 A01 field log: the BT at address 0 was moved by our SET_ADDRESS). A01 suite 98 scenarios, 0 failed. 0.86's
# lr_hw5a (04150d18) is refused: it has that hazard, and today's tree cannot rebuild it.
WANT_A="$(cat "$HERE/../out/lr_hw5c.tested")"
HAVE_A="$(sha256sum "$HERE/../out/lr_hw5c.bin" | cut -c1-64)"
if [ "$WANT_A" != "$HAVE_A" ]; then echo "lr_hw5c.bin is not the tested build ($HAVE_A vs $WANT_A)"; exit 1; fi
if [ "$HAVE_A" = "04150d1834ba4352ad6141812f22790c2d4f6a1ac56f6bdd0a017ac6a7bab0f3" ]; then echo "lr_hw5c.bin is 0.86's lr_hw5a: a superseded build: refused"; exit 1; fi
cp "$HERE/../out/lr_hw5c.bin" "$B/pkg/USRDIR/setup/prism_stage2_a01.bin"
# 0.86: OPL for Prism (src/opl.c), from the OPL owner's ship set: the two OPL helpers pinned like lr_g5.bin, and the
# carrier "Prism OPL.iso" by its sha256. The 11-28 opl3c pair is refused: its in-game driver hangs GTA SA with streams.
# src/opl_core.c / opl_core.h pin the same hashes (checked at every OPL start on the console): they must agree with
# the pins here.
# 0.86.1: the CECHA / CECHB helper was opl3f from release_087_a01.
# 0.87 (G12, lr/opl/HANDOFF_G12_TO_54.md): the OPL owner's ship set release_087 (SHIPSET_087.md). ONE helper per
# emulator serves every ready card: gx lr_opl_4n_g5 (no GSM; E01 console run 3, 12-01), hw lr_opl_4_hw (PC-gated; it keeps
# opl3f's two A01 fixes), each pinned by its lr/out/*.tested (written only by the owner's gate) AND by the ship set's own
# SHA256SUMS; the carrier "Prism OPL.iso" (the G12 carrier) by its sha256. Every superseded helper is refused: the
# 11-28 opl3c pair (lr_opl_g5 / lr_opl_hw), 0.86's opl3e pair, 0.86.1's opl3f A01 build.
# 0.90 (12-04): PADEMU (EXPERIMENTAL) carrier, lr/opl/carrier/out/release_090 (SHIPSET_090.md, a session); the helpers unchanged =
# 0.87 pins (lr_opl_4n_g5 37af2057, lr_opl_4_hw dd6e20b1). The carrier is checked below by sha256 against OPL_ISO_SHA, the ship
# set's SHA256SUMS, and src/opl_core.h (OPL_ISO_SHA / OPL_ISO_SIZE), as for release_087.
# 0.93 (Bananafuzzbuddy 12-10): the carrier BY CONSOLE FAMILY, release_093 (SHIPSET_093.md). E01 (gx): helper lr_opl_m17pb_g5 f284b3b0 (gated
# lr/out/lr_opl_m17pb_g5.tested) + carrier "Prism OPL.iso" = M17 d1384256 -> setup/opl.iso. A01 (hw): helper lr_opl_5hf_hw d0b3941d
# (lr/out/lr_opl_5hf_hw.tested) + carrier "Prism OPL A01.iso" = build A (m15b) 2069cf65 -> setup/opl_hw.iso. OPL_HW_M17=1: the A01
# takes the M17 carrier (setup/opl.iso; opl_hw.iso is not packaged). Every carrier is checked THREE ways as before: sha256 against
# the pin here, the ship set's SHA256SUMS, and src/opl_core.h (sha256 and size). Superseded: 0.87's lr_opl_4n_g5 (37af2057) and
# lr_opl_4_hw (dd6e20b1) and everything refused since 0.87 (opl3c, opl3e, opl3f), and the 0.90 carrier c9e3bcd3.
# 0.95 (Bananafuzzbuddy 12-13): the E01's helper is the BT session's BT13+hold (lr_opl_bt13h_g5 b0c5cdbd = BT13 0dc9444c + LR_GXHOLD, the USB plug-in freeze fix: Bluetooth DS4 + the PS-button
# menu in one; no key file = no Bluetooth at all), ship set release_095 (= release_093's carriers and A01 helper + bt13).
# m17pb (0.93-0.94) is superseded for gx; so is the 0.95 test builds' separate BT10 slot (prism_opl_gx_bt.bin).
# 0.95.2: release_0952 = release_096rc + lr_opl_bt13a_rc2_hw (Bluetooth for the CECHA / CECHB, setup/prism_opl_hw_bt.bin): taken only by a start
# with Bluetooth on; every other A01 start keeps lr_opl_5hf_hw.
OPL_SHIP="${OPL_SHIP:-$HERE/../opl/carrier/out/release_0952}"
OPL_ISO_SHA="d1384256f2b73c0b11a786a3cc575e4428eccc43da3a46065a1044f8a734242c"
OPL_ISO_HWA_SHA="2069cf65c6c5a9561001b5bd8e2fad0049be7767cea781a2150cb4da8a0131d2"
for k in "g5:gx:bt15b" "hw:hw:5hf" "hw:hw_bt:bt13a_rc2"; do
    T="${k%%:*}"; r="${k#*:}"; D="${r%%:*}"; V="${r#*:}"
    if [ "$V" = bt13a_rc2 ] && [ ! -f "$HERE/../out/lr_opl_${V}_$T.tested" ]; then
        # (12-16: Bananafuzzbuddy's decision to ship it as "limited testing": the PC gate passed, and an A01 tester ran the earlier build bt11a_t1 on a
        # CECHA. Its .tested was written on that decision, not after a console run of these bytes.) Without it: a test package only
        [ "${A01_CANDIDATE:-0}" = 1 ] || { echo "lr_opl_${V}_$T has no .tested (no console run yet): A01_CANDIDATE=1 builds a test package"; exit 1; }
        echo "TEST PACKAGE: lr_opl_${V}_$T is PC-gated only, not run on a console"
        WANT_O=48a5b1d65ce245b0f23fb503eb1da9266a250c54ad638355b528656c47e05570
    else
        WANT_O="$(cat "$HERE/../out/lr_opl_${V}_$T.tested")"
    fi
    HAVE_O="$(sha256sum "$OPL_SHIP/lr_opl_${V}_$T.bin" | cut -c1-64)"
    [ "${#WANT_O}" = 64 ] || { echo "lr_opl_${V}_$T.tested is not 64 hex digits"; exit 1; }
    SUPERS="lr_opl_$T lr_opl_3e_$T"
    [ "$T" = hw ] && SUPERS="$SUPERS lr_opl_3f_hw lr_opl_4_hw lr_opl_bt11a_t1_hw"
    [ "$T" = g5 ] && SUPERS="$SUPERS lr_opl_4n_g5 lr_opl_m17pb_g5 lr_opl_bt10_g5 lr_opl_bt13_g5 lr_opl_bt13h_g5 lr_opl_bt14_g5"
    for s in $SUPERS; do
        X="$(cat "$HERE/../out/$s.tested")"
        [ "${#X}" = 64 ] || { echo "$s.tested (a superseded pin) is not 64 hex digits"; exit 1; }
        if [ "$WANT_O" = "$X" ] || [ "$HAVE_O" = "$X" ]; then echo "lr_opl_${V}_$T: that is a superseded build ($s): refused"; exit 1; fi
        grep -q "\"$X\"" "$HERE/src/opl_core.c" && { echo "src/opl_core.c pins a superseded $T build ($s)"; exit 1; }
    done
    if [ "$WANT_O" != "$HAVE_O" ]; then echo "lr_opl_${V}_$T.bin is not the tested build ($HAVE_O vs $WANT_O)"; exit 1; fi
    grep -q "^$HAVE_O .*lr_opl_${V}_$T.bin" "$OPL_SHIP/SHA256SUMS" || { echo "the ship set's SHA256SUMS does not list lr_opl_${V}_$T.bin as $HAVE_O"; exit 1; }
    grep -q "\"$WANT_O\"" "$HERE/src/opl_core.c" || { echo "src/opl_core.c does not pin lr_opl_${V}_$T's tested sha256"; exit 1; }
    cp "$OPL_SHIP/lr_opl_${V}_$T.bin" "$B/pkg/USRDIR/setup/prism_opl_$D.bin"
done
# a carrier: <file in the ship set> <pin here> <macro prefix in src/opl_core.h: OPL_ISO or OPL_ISO_HWA>
check_iso() {
    local F="$1" PIN="$2" M="$3" H
    H="$(sha256sum "$OPL_SHIP/$F" | cut -c1-64)"
    if [ "$H" != "$PIN" ]; then echo "$F is not the ship set's carrier ($H)"; exit 1; fi
    grep -q "^$H .*$F\$" "$OPL_SHIP/SHA256SUMS" || { echo "the ship set's SHA256SUMS does not list $F as $H"; exit 1; }
    grep -q "#define ${M}_SHA\s*\"$PIN\"" "$HERE/src/opl_core.h" || { echo "src/opl_core.h does not pin $F's sha256"; exit 1; }
    [ "$(stat -c %s "$OPL_SHIP/$F")" = "$(sed -n "s/^#define ${M}_SIZE\s*\([0-9]*\)ULL.*/\1/p" "$HERE/src/opl_core.h")" ] \
        || { echo "src/opl_core.h ${M}_SIZE is not $F's size"; exit 1; }
}
check_iso "Prism OPL.iso" "$OPL_ISO_SHA" OPL_ISO
cp "$OPL_SHIP/Prism OPL.iso" "$B/pkg/USRDIR/setup/opl.iso"
if [ "$OPL_HW_M17" = 1 ]; then
    echo "OPL_HW_M17=1: the A01 uses the M17 carrier (setup/opl.iso); no opl_hw.iso"
else
    check_iso "Prism OPL A01.iso" "$OPL_ISO_HWA_SHA" OPL_ISO_HWA
    cp "$OPL_SHIP/Prism OPL A01.iso" "$B/pkg/USRDIR/setup/opl_hw.iso"
fi
# v0.55: the two webMAN shortcut templates (setup.c wm_shortcuts_add) = bench/lr_title.py build_template
python3 "$HERE/../app_a01/tools/mk_templates.py" "$B/pkg/USRDIR/setup"
for t in tpl_dvd.iso tpl_cd.iso; do
    [ "$(dd if="$B/pkg/USRDIR/setup/$t" bs=1 skip=$((0x7800)) count=8 2>/dev/null)" = "PRISMLR1" ] || { echo "template $t has no marker"; exit 1; }
done
cp "$HERE/setup/carrier.iso" "$HERE/setup/carrier.png" "$HERE/setup/tinytees.iso" "$B/pkg/USRDIR/setup/"
# 12-12: vmcreg.sprx puts the cards the app makes on the XMB's list (src/vmcxmb.c loads it through webMAN). Only the
# PC-gated build (lr/vshplug gate_vmcreg.sh; 0f08c049 passed on the E01 12-12 23:24; a26ed22e = request read after the XMB
# wait, passed on the E01 12-12/13; 85e942e8 (12-13) = also waits up to 2 min for the XMB's media database after Prism
# quits, and reads the request only once it is open: 0.94's step 6 on the slim found it not up yet). Never the boot list.
VMCREG="$HERE/../vshplug/build/vmcreg/vmcreg_gated.sprx"
VMCREG_SHA="85e942e8c57be124eb0b6d49da930bf913d88c19d8c72744e61e0181d4c5d36a"
[ "$(sha256sum "$VMCREG" | cut -d' ' -f1)" = "$VMCREG_SHA" ] || { echo "vmcreg.sprx is not the gated build $VMCREG_SHA"; exit 1; }
cp "$VMCREG" "$B/pkg/USRDIR/vmcreg.sprx"
# 12-15: btfix.sprx repairs a Bluetooth DS4 that is dead at the XMB (src/setup.c: loaded by Prism's onxmb.bat lines). Only the
# PC-gated build (re/work/bt_fixb_fe/rel: 572/0, planted mistakes 30/30). Its one-slot test form btfixb c7677bcc passed on
# the E01 12-15; this every-slot form has its own console run owed (lr/resume/bt_ds4.md).
# 0.98 test 1b (NEXT_UPDATE_LIST 10): the build that reads USRDIR/fw_row.bin and checks every guard word in the running XMB
# before it does anything else (re/work/bt_fixb_fe/rel_fw; src/fwguard.h is the same file in both trees, checked below).
# PC gate 12-21: 3622/0, GATE PASSED, planted mistakes in bt_fixb_fe/mutants_fw_run.txt. NOT yet run on a console.
# The 0.97 build was pin/btfix_gated.sprx 72e494865e36354d0a38d4b8116a79a1dc8de68b88b658e1882e8ea963790865 (kept).
BTFIX="$HERE/../../re/work/bt_fixb_fe/pin/btfix_fw_gated.sprx"
BTFIX_SHA="ecec082ac85acc65549fa85c33bf4a204ac439e5e0b78d5b8bed03803b14206f"
cmp -s "$HERE/src/fwguard.h" "$HERE/../../re/work/bt_fixb_fe/rel_fw/src/fwguard.h" || { echo "src/fwguard.h is not the file btfix.sprx was built from"; exit 1; }
[ "$(sha256sum "$BTFIX" | cut -d' ' -f1)" = "$BTFIX_SHA" ] || { echo "btfix.sprx is not the gated build $BTFIX_SHA"; exit 1; }
cp "$BTFIX" "$B/pkg/USRDIR/btfix.sprx"
# 12-15: ctlfix.sprx removes the XMB's false DS3 records of a paired DS4 (src/ctlfix.c loads it, only after the user's yes in
# SETTINGS). Only the PC-gated build (re/work/ctlclean_d8/release/HANDOFF.md). Never in the boot list.
CTLFIX="$HERE/../../re/work/ctlclean_d8/release/pin/ctlfix_gated.sprx"
CTLFIX_SHA="0e679c0aac2cf516d036699ddf0060e65c916bb4cdf36189da55511ed3f6db7f"
[ "$(sha256sum "$CTLFIX" | cut -d' ' -f1)" = "$CTLFIX_SHA" ] || { echo "ctlfix.sprx is not the gated build $CTLFIX_SHA"; exit 1; }
cp "$CTLFIX" "$B/pkg/USRDIR/ctlfix.sprx"
# 0.90 (Bananafuzzbuddy 12-04: "i don't want to convert anyone's netemu's into mine"): NO NE netemu and no patches file in the package
# unless NE_SHIP=1 (a later release may turn it back on). The pins below are checked only then; the app offers Install /
# Update only when it finds the SELF in USRDIR/setup (ne_gate.c ne_row), and still offers Remove to a console that has one.
NE_SHIP="${NE_SHIP:-0}"
if [ "$NE_SHIP" = 1 ]; then
    # Prism on non-BC consoles (lr/netemu/PRISM_SLIM_DESIGN.md): the NE netemu (the ne19 release build) and its patches file.
    # The SELF must be the one the NE suite passed (lr/out/ne19.tested) AND the one src/ne_pins.h installs (NE_PIN_CURRENT).
    NE_REL="$HERE/../netemu/out_ne19rel/ps2_netemu_ne.self"
    WANT_NE="$(cat "$HERE/../out/ne19.tested")"
    [ "${#WANT_NE}" = 64 ] || { echo "ne19.tested is not 64 hex digits"; exit 1; }
    HAVE_NE="$(sha256sum "$NE_REL" | cut -c1-64)"
    [ "$HAVE_NE" = "$WANT_NE" ] || { echo "the NE netemu is not the tested build ($HAVE_NE vs $WANT_NE)"; exit 1; }
    grep -q "#define NE_PIN_CURRENT\s*\"$WANT_NE\"" "$HERE/src/ne_pins.h" || { echo "src/ne_pins.h does not pin the tested NE netemu"; exit 1; }
    cp "$NE_REL" "$B/pkg/USRDIR/setup/ps2_netemu_ne.self"
    cp "$HERE/../netemu/cheats/prism_ne.cht" "$B/pkg/USRDIR/setup/prism_ne.cht"
fi
# 12-05 option A (src/ne_own.c): NE_OWN=1 ships the .nepatch (our bytes only, base e92af025 -> target db787370) and the
# patches file; Prism patches the console's own netemu with the user's keys from a USB stick. Never a SELF, never a key.
NE_OWN="${NE_OWN:-0}"
if [ "$NE_OWN" = 1 ]; then
    [ "$NE_SHIP" = 1 ] && { echo "NE_OWN and NE_SHIP together: refused"; exit 1; }
    # 0.91 (Bananafuzzbuddy 12-08): ne20c release, target ELF 38fcf3aa (was ne19rel df7ed10d -> db787370). Made by
    # lr/netemu/tools/mk_nepatch.py, which reproduces ne19rel.nepatch byte for byte.
    # 0.94 (12-13): ne50 release, base e92af025 -> target ELF a34bdfb7 (netemu: 130/130 on that ELF). Full sha256 pinned.
    # 0.95 (12-13): ne56rel = ne50 + no start beep + the clean-room rewrite of the Cobra-derived parts + the bench log IP
    # default 192.168.0.2; base e92af025 -> target ELF 49a06da8 (netemu: 131/131). An ne50 slim's record names a34bdfb7, so it sees Update (own_stale).
    # 12-16: ne62wifi_v2 = ne56rel + Wi-Fi (a session), format NEPATCH2 (src/ne_own.c): carries no byte of Sony's, target ELF aca00501, SELF 344a56ae on the slim; gate 4 PASS (GATE4_RESULT.txt)
    # 12-16 later: ne63pad_v2 = ne62wifi + PS button and button force for DS4 / DualSense (Bananafuzzbuddy: into 0.96), target ELF 1c745d5c; an aca00501 slim sees Update (host/ne_update.sh)
    # 12-16 night: ne64dns_v2 = ne63pad + an unanswered DNS question over Wi-Fi is asked again (Bananafuzzbuddy: into 0.96 if the gate passes), target ELF b3b6ee8c
    # 0.97 (12-20, manager): ne72hs_v2 = the merged module (ne66ns network games + ne65bt pads + ne70/71uhs USB 2.0) + the
    # headset-pause fix (a session, lr/netemu_rel_hs72, gate PASS, slim run PASS 12-20); base e92af025 -> target ELF 88b6a509.
    # A b3b6ee8c (0.96) slim sees Update: PRISM_KEYS needed again.
    # 0.99 (12-25): ne76mc_v2 = ne72hs + cheats and PCSX2 patches (ne73cht) + two true 32 MB PS2 cards (ne75mc), merged
    # (lr/netemu_mc76, PC gate PASS 12-25 01:30: GATE_RESULT.txt); base e92af025 -> target ELF 248327b7.
    # An 88b6a509 (0.97 / 0.98) slim sees Update: PRISM_KEYS needed again, or the keys kept on the console (ne_keep.c).
    # 0.99 test 2 (12-25): ne77vo_v2 = ne76mc + the picture size per game ("video=" line; lr/netemu_vid77, PC gate PASS
    # 12-25: GATE_RESULT.txt); base e92af025 -> target ELF 2a284370. Without the line it is ne76mc in every picture and
    # HDMI message. The way back is ne76mc_v2 (lr/netemu_mc76/rel_ne76mc, sha256 90fccc8f..., target 248327b7).
    # 0.99 test 6 (12-27, Bananafuzzbuddy: "A get the fix"): ne80vo_v2 = ne77vo + the PS menu at its right size at 1080i and 1080p and
    # the right mode number in the log line (lr/netemu_vid80, PC gate PASS 12-26 18:18: GATE_RESULT.txt); base e92af025 ->
    # target ELF 997267a1. Without a size choice, and with one below 1080, every picture is ne77vo's. The way back is
    # ne77vo_v2 (lr/netemu_vid77/rel_ne77vo, sha256 6bc2e040..., target 2a284370). A 2a284370 (test 5) slim sees Update.
    # 0.99 test 7 (12-27, Bananafuzzbuddy: the delay fix into 0.99, on by default, an off switch per game): ne81fix_v2 = ne80vo +
    # less input delay when the start file says "fix=3" (lr/netemu_lat81; ran on the slim 12-27 09:00, about 10.6 ms less
    # in Area 51; the PC suites with the line in every start file: 283 tests, 0 failed, 12-27 12:05, run_with_fix/); base
    # e92af025 -> target ELF c31c1ab2. Without the line a start is ne80vo's but for two things that are always on: a
    # microphone without a speaker is taken as the game's headset (lr/netemu_miconly), and the 32 MB card open above.
    # The way back is ne80vo_v2
    # (lr/netemu_vid80/rel_ne80vo, sha256 7fabb784..., target 997267a1). A 2a284370 (test 5) or 997267a1 slim sees Update.
    # 0.99 test 8 (12-28): ne82fix_v2 = ne81fix + ONE word that is always on (lr/netemu_lat82; 9 bytes of the emulator
    # differ: gate/diff_to_ne81fix.txt): the empty report slot of a DS3 on its cable answers "nothing there" (0x64400
    # 3BE00031 -> 3BE00000), as the Bluetooth slot does. With "fix=3" ne81fix looked 1,000 times a second, found the slot
    # empty at most looks and took what was left on the stack as a report; the PS menu then read a battery value it does
    # not know and called the emulator's own stop (picture, sound and HDMI link gone; the slim, 12-27/28). base e92af025
    # -> target ELF 10fa8e36. The fix= line is as before. ne81fix_v2 (sha256 084afe23..., target c31c1ab2) is no way back
    # for a package with the row; ne80vo_v2 is. A 2a284370, 997267a1 or c31c1ab2 (test 7) slim sees Update.
    NP="$HERE/../netemu_lat82/rel_ne82fix/ne82fix_v2.nepatch"
    NP_SHA=dd792bb5028c0c45e57caae6e3117e8d97f49d503346e09e733e1a5b65269759
    [ "$(sha256sum "$NP" | cut -c1-64)" = "$NP_SHA" ] || { echo "ne82fix.nepatch is not the built one ($NP_SHA)"; exit 1; }
    cp "$NP" "$B/pkg/USRDIR/setup/ne82fix.nepatch"
    if [ "$PRISM_NE_LAGFIX" = 1 ]; then
        case " $NE_LAGFIX_TARGETS " in
            *" $(od -An -tx1 -j28 -N20 "$NP" | tr -d ' \n') "*) echo "PRISM_NE_LAGFIX: the packed netemu patch reads the fix= line" ;;
            *) echo "PRISM_NE_LAGFIX=1, but the packed netemu patch is not one the delay row may go out with (NE_LAGFIX_TARGETS): refused"; exit 1 ;;
        esac
    fi
    if [ "$PRISM_NE_VIDEO" = 1 ]; then
        case " $NE_VIDEO_TARGETS " in
            *" $(od -An -tx1 -j28 -N20 "$NP" | tr -d ' \n') "*) echo "PRISM_NE_VIDEO: the packed netemu patch reads the picture size line" ;;
            *) echo "PRISM_NE_VIDEO=1, but the packed netemu patch does not read the picture size line: refused"; exit 1 ;;
        esac
    fi
    if [ "$PRISM_NE_CARD32" = 1 ]; then
        # a .nepatch names its target ELF's sha1 at byte 28, 20 bytes (ne72hs: 88b6a509..., ne76mc: 248327b7..., ne77vo: 2a284370..., ne80vo: 997267a1..., ne81fix: c31c1ab2..., ne82fix: 10fa8e36...)
        NP_T="$(od -An -tx1 -j28 -N20 "$NP" | tr -d ' \n')"
        case " $NE_CARD32_TARGETS " in
            *" $NP_T "*) echo "PRISM_NE_CARD32: the packed netemu patch's target $NP_T reads a 32 MB card" ;;
            *) echo "PRISM_NE_CARD32=1, but the packed netemu patch (target $NP_T) does not read a 32 MB card: refused"; exit 1 ;;
        esac
    fi
    # 0.95.1 (12-15): the patch file is PINNED (0.95's). It came from the live lr/netemu/cheats folder before, and a bench change
    # there (Area 51, 12-14, never in any notes) got into RC1 and RC2. A new patch = a new pinned copy here, with its credit.
    # 0.95.2: + Area 51 (USA) Online, SLUS_205.95, by Adm Cristian (PS2 Online list; credited in NOTICE.md and THANKS.md)
    CHT="$HERE/pins/prism_ne_0952.cht"
    CHT_SHA=3affc4dc2e3a9dcb7f9e9c443b0881ac8fa6f9caba4eabe9e0db1b37bd1edf69
    [ "$(sha256sum "$CHT" | cut -c1-64)" = "$CHT_SHA" ] || { echo "prism_ne_0952.cht is not the pinned one ($CHT_SHA)"; exit 1; }
    cp "$CHT" "$B/pkg/USRDIR/setup/prism_ne.cht"
fi
if find "$B/pkg" -iname '*.self' -path '*netemu*' -o -iname 'keys' -o -iname 'ldr_curves' | grep -q . && [ "$NE_SHIP" != 1 ]; then echo "a netemu SELF or a key file is in the package: refused"; exit 1; fi
# 12-04: Prism's face over the XMB (lr/vshplug mod39; src/xmb_face.c installs it from SETTINGS, Off by default): the module
# and its font atlas, each the build its lr/out/*.tested names (mod39: the PC gate, vshplug console_logs/2026-12-04_mod39_gate_2.txt,
# seen on the E01 12-04) AND the one src/xmb_pins.h pins, sha256 and size (the app checks the pins again before it copies them).
VP="$HERE/../vshplug"
for k in "MODULE:xmb_mod39:build/mod39/mod39.sprx:prism_xmb.sprx" "FONT:xmb_font:build/face/font_cov.bin:prism_xmb_font.bin"; do
    IFS=: read -r P T SRCF DST <<< "$k"
    WANT_X="$(cat "$HERE/../out/$T.tested")"
    [ "${#WANT_X}" = 64 ] || { echo "$T.tested is not 64 hex digits"; exit 1; }
    HAVE_X="$(sha256sum "$VP/$SRCF" | cut -c1-64)"
    [ "$HAVE_X" = "$WANT_X" ] || { echo "vshplug/$SRCF is not the tested build ($HAVE_X vs $WANT_X)"; exit 1; }
    grep -q "#define XMB_PIN_$P\s*\"$WANT_X\"" "$HERE/src/xmb_pins.h" || { echo "src/xmb_pins.h does not pin the tested $T"; exit 1; }
    [ "$(stat -c %s "$VP/$SRCF")" = "$(sed -n "s/^#define XMB_PIN_${P}_SIZE\s*\([0-9]*\)ULL.*/\1/p" "$HERE/src/xmb_pins.h")" ] \
        || { echo "src/xmb_pins.h XMB_PIN_${P}_SIZE is not the size of vshplug/$SRCF"; exit 1; }
    cp "$VP/$SRCF" "$B/pkg/USRDIR/setup/$DST"
done
# v0.57: where the Game covers page looks (src/covers.c); no cover images are packaged, ever
cp "$HERE/setup/cover_sources.txt" "$B/pkg/USRDIR/cover_sources.txt"
# v0.59: the one exception: Tiny Tees' own cover, original art (tools/mk_tinytees_cover.py). setup.c names
# its serial (TT_SERIAL): the shipped disc must name the same, or the cover lands on no game
python3 - "$HERE/setup/tinytees.iso" "$HERE/src/setup.c" <<'PYEOF' || exit 1
import re, struct, sys
d = open(sys.argv[1], "rb").read()
pvd = d[16 * 2048:17 * 2048]
lba, ln = struct.unpack_from("<I", pvd, 158)[0], struct.unpack_from("<I", pvd, 166)[0]
r, i, cnf = d[lba * 2048:lba * 2048 + ln], 0, ""
while i < len(r) and r[i]:
    if r[i + 33:i + 33 + r[i + 32]].upper().startswith(b"SYSTEM.CNF"):
        a, n = struct.unpack_from("<I", r, i + 2)[0], struct.unpack_from("<I", r, i + 10)[0]
        cnf = d[a * 2048:a * 2048 + n].decode("ascii", "replace")
    i += r[i]
disc = re.search(r"cdrom0:\\([A-Z]{4}_\d{3}\.\d{2})", cnf)
want = re.search(r'#define TT_SERIAL\s+"([^"]+)"', open(sys.argv[2]).read())
if not disc or not want or disc.group(1) != want.group(1):
    print("Tiny Tees' serial: the disc says %s, setup.c TT_SERIAL says %s" % (disc and disc.group(1), want and want.group(1)))
    sys.exit(1)
print("Tiny Tees' serial %s: the disc and setup.c agree" % disc.group(1))
PYEOF
[ "$(stat -c %s "$HERE/setup/tinytees_cover.rgba")" = 65536 ] || { echo "tinytees_cover.rgba is not 128 x 128 x 4"; exit 1; }
cp "$HERE/setup/tinytees_cover.png" "$HERE/setup/tinytees_cover.rgba" "$B/pkg/USRDIR/setup/"
if find "$B/pkg" -iname '*_COV.JPG' -o -ipath '*covers*' -iname '*.jpg' | grep -q .; then echo "a cover image is in the package: refused"; exit 1; fi
# 0.90: with NE_SHIP off, no netemu SELF and no patches file may be in the package, whatever put them there
if [ "$NE_SHIP" != 1 ] && [ "$NE_OWN" != 1 ] && find "$B/pkg" -iname '*netemu*' -o -iname '*.cht' | grep -q .; then echo "NE_SHIP is off and a netemu / .cht file is in the package: refused"; exit 1; fi
# v0.43: game titles by title ID, for discs and copies without a cover entry (src/titles.c)
python3 "$HERE/tools/mk_titles.py" "$HERE/db" "$B/pkg/USRDIR/titles.txt"
sfo --title "$TITLE" --appid "$APPID" -f "$PS3DEV/bin/sfo.xml" "$B/pkg/PARAM.SFO"
pkg --contentid "$CONTENTID" "$B/pkg/" "$OUT/prism_app.pkg" > /dev/null
ls -l "$B/prism_app.elf" "$B/pkg/USRDIR/EBOOT.BIN" "$OUT/prism_app.pkg"
sha256sum "$OUT/prism_app.pkg" | cut -c1-16
