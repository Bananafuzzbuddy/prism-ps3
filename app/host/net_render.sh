#!/bin/bash
# 12-08: the Memory Cards page's network settings sheets on the PC (render.c, PRISM_NET_SHOT).
#   net_render.sh <COPY of a card holding BWNETCNF> <out dir>     (the last shot WRITES to the card given)
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
S="$HERE/../src"
B="$HOME/prism_app_host/net_render_bin"
mkdir -p "$B" "$2"
gcc -O2 -Wall -Wno-unused-function -DNE_RENDER -I"$HERE/stub" -I"$HERE/stub_ne" -I"$S" "$HERE/render.c" "$S/ui.c" "$S/screens.c" \
	"$S/mcard.c" "$S/netcnf.c" "$S/art.c" "$S/vmc.c" "$S/vmcbank.c" "$S/vmcw.c" "$S/vmcnew.c" "$S/settings.c" "$S/help.c" "$S/icons.c" "$S/intro.c" \
	"$S/titles.c" "$S/played.c" "$S/ne_gate.c" "$S/xmb_face.c" "$S/sha256.c" "$HERE/stub_xmb_render.c" "$HERE/stub_v15.c" "$HERE/stub_v61.c" "$HERE/stub_v65.c" "$HERE/stub_v67.c" \
	"$HERE/stub_ne_render.c" "$HERE/stub_net_render.c" -lm -o "$B/render" 2>&1 | grep -v "warning\|note:\|^ \|In function\|^\S*: In" || true
PRISM_NET_SHOT=1 "$B/render" "$HERE/prism_art_console.dat" "$2" "$1"
