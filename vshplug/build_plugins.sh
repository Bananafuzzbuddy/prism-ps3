#!/bin/bash
# Build Prism's three small XMB plugins from this repository's source. The published copy of this file is
# vshplug/build_plugins.sh (tools/export_repo.py puts it there). mod39 (the Prism face) has its own: build_mod39.sh.
#   vmcreg  puts the memory cards Prism makes on the XMB's Memory Card Utility list
#   btfix   wakes up a Bluetooth DS4 that connects at the XMB but gives no input (until the next restart)
#   ctlfix  removes the false controller records behind that, only after the user chose the repair in Prism
# Run on Linux / WSL with PSL1GHT's ppu toolchain in $HOME/ps3dev/ps3dev (as app/build_app.sh) and python3:
#   bash vshplug/build_plugins.sh [name ...]     -> vshplug/build/<name>/<name>.prx (checked; its sha256 printed)
#   SCETOOL=/path/to/scetool bash vshplug/build_plugins.sh   ... and the signed <name>.sprx
# Signing needs scetool and its key files, which are not part of this repository (see build_mod39.sh).
set -e -o pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
cd "$HERE"
PY="${PYTHON:-python3}"
[ $# -gt 0 ] || set -- vmcreg btfix ctlfix
for N in "$@"; do
	mkdir -p "build/$N"
	"$PY" stubgen.py "src/$N.imports" "build/$N/imports.S"
	bash build.sh "$N" "src/$N.c" src/halo.S "build/$N/imports.S"
	"$PY" prxgen.py "build/$N/$N.elf" "build/$N/$N.prx"
	"$PY" prxcheck.py "build/$N/$N.prx" --own --elf "build/$N/$N.elf" --quiet
	"$PY" relink_check.py "build/$N/$N.prx" "build/$N/alt1.elf" "build/$N/alt2.elf" --quiet
	"$PY" stubcheck.py "build/$N/$N.prx" --own --elf "build/$N/$N.elf" --spec "src/$N.imports" --quiet
	sha256sum "build/$N/$N.prx"
	if [ -n "$SCETOOL" ]; then
		(cd "$(dirname "$SCETOOL")" && "$SCETOOL" -0 SELF -1 TRUE -s FALSE -2 0A -3 1070000052000001 -4 01000002 -5 APP \
			-6 0003004000000000 -A 0001000000000000 -e "$HERE/build/$N/$N.prx" "$HERE/build/$N/$N.sprx")
		sha256sum "build/$N/$N.sprx"
	fi
done
