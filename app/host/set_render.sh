#!/bin/bash
# 0.98 test 1: the PC renderer (render.c) built for the Settings page: both columns, the network games addresses sheet.
# bash host/set_render.sh [out dir]   (PPM files; host/ppm2png.py converts)
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
S="${SET_SRC:-$HERE/../src}"
O="${1:-$HOME/prism_app_host/set_render}"
B="$HOME/prism_app_host/set_render_bin"
mkdir -p "$B" "$O"
gcc -O2 -Wall -Wno-unused-function -DSET_RENDER -I"$HERE/stub" -I"$HERE/stub_ne" -I"$S" "$HERE/render.c" "$S/ui.c" "$S/screens.c" \
	"$S/mcard.c" "$S/netcnf.c" "$S/art.c" "$S/vmc.c" "$S/vmcbank.c" "$S/vmcw.c" "$S/vmcnew.c" "$S/settings.c" "$S/help.c" "$S/icons.c" "$S/intro.c" \
	"$S/titles.c" "$S/played.c" "$S/ne_gate.c" "$S/netg_entry.c" "$S/set_layout.c" "$S/netgames_core.c" "$S/nsrc_core.c" \
	"$HERE/stub_v15.c" "$HERE/stub_v61.c" "$HERE/stub_v65.c" "$HERE/stub_v67.c" "$HERE/stub_ne_render.c" "$HERE/stub_set_render.c" \
	"$S/cardpop.c" "$S/dnspre.c" -lm -o "$B/render"
"$B/render" "$HERE/prism_art_console.dat" "$O" set
