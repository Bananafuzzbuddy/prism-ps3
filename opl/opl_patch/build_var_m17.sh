#!/bin/bash
# 12-08 (night), A01 PADEMU hunt: one OPL test carrier for 0.92.4's test-build switch (app_m15, opl_core.h OPL_VARIANTS).
#   bash build_var.sh NAME PADEMU USBD [nohs]
#     NAME    e.g. m15a -> opl/out/m15a/OPL_PRISM.ELF, opl/carrier/out/PRISM_OPL_M15A.iso
#     PADEMU  2049 (modules/pademu = stock 513e9b3, as m14) | prism (Prism's PADEMU = since 12-10 the default with re-arm,
#             configure-if-unconfigured and the stall heal, = prismheal) | prismold (the 12-09 default: PRISM_PADEMU_NOFIX=1)
#             | prismcfg (Prism's PADEMU WITH stock's SET_CONFIGURATION, no watchdog: PRISM_PADEMU_SETCFG=1)
#     USBD    sdk (the installed ps2sdk usbd_mini, as m14) | <file> (embedded instead, PRISM_USBD_IRX)
#     nohs    build without prism_hs (PRISM_NO_HEADSET=1): needed with the 2023 usbd (prism_hs reads its export 18)
# Checks after the build: the PADEMU line, the USBD line, and the chosen usbd's bytes found verbatim in the ELF
# (the ELF is not packed). Refuses to overwrite an existing output.
set -euo pipefail
lr='/path/to/PS3 software/lr'
NAME="$1"; PADEMU="$2"; USBD="$3"; HS="${4:-hs}"
UP="$(echo "$NAME" | tr a-z A-Z)"
unset "${!PRISM_@}"
unset OPL_REVISION MAKEFLAGS MFLAGS
for p in '[m]ake' '[g]cc'; do rc=0; pgrep -af "$p" || rc=$?; test "$rc" -eq 1 || { echo "a build is running"; exit 10; }; done
test ! -e "$lr/opl/out/$NAME" || { echo "opl/out/$NAME exists"; exit 11; }
test ! -e "$lr/opl/carrier/out/PRISM_OPL_$UP.iso" || { echo "PRISM_OPL_$UP.iso exists"; exit 11; }
LOG="$lr/opl/carrier/build_${NAME}_opl.log"
ENVS=(PRISM_OUT="$lr/opl/out/$NAME")
case "$PADEMU" in
	2049) ENVS+=(PRISM_PADEMU_STOCK=1 PRISM_PADEMU_2049=1) ;;
	prism) ;;	# 12-10: the default = re-arm + CFGIF + heal (apply_prism.py), same sources as prismheal
	prismold) ENVS+=(PRISM_PADEMU_NOFIX=1) ;;	# 12-10: the old default (m13's PADEMU: close/reopen watchdog, SET skipped)
	prismcfg) ENVS+=(PRISM_PADEMU_SETCFG=1 PRISM_NO_RX_WATCHDOG=1) ;;
	prismra) ENVS+=(PRISM_RX_REARM=1 PRISM_PADEMU_NOCFGIF=1 PRISM_PADEMU_NOHEAL=1) ;;	# 12-09: the watchdog never closes a pipe, it re-arms; per-pad record counters
	prismracfg) ENVS+=(PRISM_RX_REARM=1 PRISM_PADEMU_CFGIF=1 PRISM_PADEMU_NOHEAL=1) ;;	# 12-09 night: prismra + SET_CONFIGURATION only to a pad that answers 0
	prismheal) ENVS+=(PRISM_RX_REARM=1 PRISM_PADEMU_CFGIF=1 PRISM_PADEMU_HEAL=1) ;;	# 12-10: prismracfg + the stall probe / re-SET
	*) echo "PADEMU must be 2049, prism, prismold, prismcfg, prismra, prismracfg or prismheal"; exit 12 ;;
esac
case "$HS" in
	hs) ;;
	nohs) ENVS+=(PRISM_NO_HEADSET=1) ;;
	*) echo "4th argument: nohs or nothing"; exit 12 ;;
esac
if [ "$USBD" = sdk ]; then
	IRX="$HOME/ps2dev/ps2sdk/iop/irx/usbd_mini.irx"
else
	IRX="$USBD"
	[ -f "$IRX" ] || { echo "no $IRX"; exit 12; }
	# a session review 12-08: a 2023 usbd (FreeUsbd, export table v1.1, 17 slots) has no exports 17/18, and prism_hs
	# hooks export 18 (its guard reads the word after the table, which is not 0): never with the headset module
	if grep -q "FreeUsbd" "$IRX" && [ "$HS" != nohs ]; then echo "a 2023 usbd needs nohs (prism_hs uses usbd export 18)"; exit 12; fi
	ENVS+=(PRISM_USBD_IRX="$IRX")
fi
env "${ENVS[@]}" nice -n 10 bash "$lr/opl/build_opl_prism.sh" > "$LOG" 2>&1
if [ "$PADEMU" = 2049 ]; then
	grep -q "PADEMU = 2049" "$LOG" || { echo "PADEMU 2049 NOT CONFIRMED"; exit 6; }
	if grep -q "prism_wd_thread" "$HOME/opl_prism/modules/pademu/ds34usb.c"; then echo "WATCHDOG PRESENT"; exit 6; fi
else
	DS="$HOME/opl_prism/modules/pademu/ds34usb.c"
	grep -q "PADEMU = 2049" "$LOG" && { echo "2049 PADEMU in a prism build"; exit 6; }
	grep -q "prism_ps3_hid" "$DS" || { echo "Prism PADEMU NOT PRESENT"; exit 6; }
	if [ "$PADEMU" = prism ] || [ "$PADEMU" = prismheal ]; then
		grep -q "static void prism_heal_probe(int pad)$" "$DS" || { echo "HEAL NOT PRESENT"; exit 6; }
	else
		grep -q "prism_heal" "$DS" && { echo "HEAL PRESENT in a $PADEMU build"; exit 6; }
	fi
	if [ "$PADEMU" = prism ] || [ "$PADEMU" = prismracfg ] || [ "$PADEMU" = prismheal ]; then
		grep -q "OPL for Prism (cfgif, E01 test)" "$DS" || { echo "CFGIF NOT PRESENT"; exit 6; }
		grep -q "^    usb_config_set(0, 0, (void \*)pad);$" "$DS" && { echo "UNCONDITIONAL SKIP STILL PRESENT"; exit 6; }
	else
		grep -q "cfgif" "$DS" && { echo "CFGIF PRESENT in a $PADEMU build"; exit 6; }
	fi
	if [ "$PADEMU" = prism ] || [ "$PADEMU" = prismra ] || [ "$PADEMU" = prismracfg ] || [ "$PADEMU" = prismheal ]; then
		grep -q "prism_rx_start(pad); // OPL for Prism (re-arm)" "$DS" || { echo "RE-ARM NOT PRESENT"; exit 6; }
		grep -q "prism_wd_try\[pad\] <= 3" "$DS" && { echo "CLOSE/REOPEN STILL PRESENT"; exit 6; }
		grep -q "prism_pd_pp" "$HOME/opl_prism/modules/pademu/pademu.c" || { echo "PER-PAD RECORD NOT PRESENT"; exit 6; }
	fi
	if [ "$PADEMU" != prismcfg ]; then
		grep -q "prism_wd_thread" "$DS" || { echo "Prism PADEMU watchdog NOT PRESENT"; exit 6; }
		[ "$PADEMU" = prism ] || [ "$PADEMU" = prismracfg ] || [ "$PADEMU" = prismheal ] || grep -q "OPL for Prism: no SET_CONFIGURATION" "$DS" || { echo "SET_CONFIGURATION skip NOT PRESENT"; exit 6; }
	else
		grep -q "prism_wd_thread" "$DS" && { echo "WATCHDOG PRESENT in prismcfg"; exit 6; }
		grep -q "OPL for Prism: no SET_CONFIGURATION" "$DS" && { echo "SET_CONFIGURATION still skipped"; exit 6; }
		grep -q "^    UsbSetDeviceConfiguration(ds34pad\[pad\].controlEndp, config->bConfigurationValue, usb_config_set" "$DS" \
			|| { echo "SET_CONFIGURATION NOT SENT"; exit 6; }
	fi
	echo "PADEMU = Prism ($PADEMU)"
fi
if [ "$HS" = nohs ]; then
	[ -e "$HOME/opl_prism/modules/prism_hs/prism_hs.irx" ] && { echo "prism_hs BUILT in a nohs build"; exit 6; }
	[ -e "$lr/opl/out/$NAME/prism_hs.irx" ] && { echo "prism_hs copied in a nohs build"; exit 6; }
	echo "no prism_hs"
fi
if [ "$USBD" != sdk ]; then
	grep -q "^USBD = $(sha256sum "$IRX" | cut -c1-64)" "$LOG" || { echo "USBD NOT CONFIRMED"; exit 6; }
fi
python3 - "$lr/opl/out/$NAME/OPL_PRISM.ELF" "$IRX" "$HOME/ps2dev/ps2sdk/iop/irx/usbd_mini.irx" <<'EOF'
import sys, hashlib
elf = open(sys.argv[1], 'rb').read(); irx = open(sys.argv[2], 'rb').read(); sdk = open(sys.argv[3], 'rb').read()
n = elf.count(irx)
print("usbd %s (%d bytes) found %d time(s) in the ELF" % (hashlib.sha256(irx).hexdigest()[:16], len(irx), n))
if irx != sdk:	# overridden: the installed usbd must be gone (a session review 12-08)
    m = elf.count(sdk)
    print("installed usbd %s found %d time(s) in the ELF" % (hashlib.sha256(sdk).hexdigest()[:16], m))
    n = n if m == 0 else 0
sys.exit(0 if n == 1 else 6)
EOF
sha1sum "$lr/opl/out/$NAME/"*
cd "$lr"
mkdir -p "opl/carrier/out/${NAME}_stage"
python3 -B opl/carrier/mk_prism_opl_iso.py "opl/out/$NAME/OPL_PRISM.ELF" "opl/carrier/out/${NAME}_stage"
mv "opl/carrier/out/${NAME}_stage/Prism OPL.iso" "opl/carrier/out/PRISM_OPL_$UP.iso"
rmdir "opl/carrier/out/${NAME}_stage"
sha256sum "opl/carrier/out/PRISM_OPL_$UP.iso"
echo "BUILD_${UP}_DONE"
