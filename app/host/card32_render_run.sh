#!/bin/bash
# WSL: card32_render.sh with a blank 32 MB card and the owner's 8 MB backup card, pictures to ~/prism_app_host/card32_render
HERE="$(cd "$(dirname "$0")" && pwd)"; O="$HOME/prism_app_host/card32_render"; rm -rf "$O"; mkdir -p "$O"
python3 "$HERE/../../netemu_card32/mk32mb.py" make32 "$O/Prism 32MB Card 1.VM2" > /dev/null
cp "${CARD32_CARD8:-$HERE/../../launcher/mc_backup/2026-11-22/OPL.VM2}" "$O/OPL.VM2"   # CARD32_CARD8=<a card with network settings>: the longest menu
bash "$HERE/card32_render.sh" "$O" "$O/OPL.VM2" "$O/Prism 32MB Card 1.VM2"; rc=$?
echo "exit $rc"; ls "$O"/*/c32_*.ppm 2>/dev/null | wc -l
exit $rc
