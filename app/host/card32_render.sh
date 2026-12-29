#!/bin/bash
# The true 32 MB card on the Memory Card screen, drawn on the PC (render.c, PRISM_CARD32_SHOT). Nothing is written.
#   card32_render.sh <out dir> <an 8 MB card> <a 32 MB card>
# Five sets of pictures: ok/ (Prism's netemu installed), older/ (an older one), stock/ (none), unsure/ (installed, but
# not exactly this package's), bc/ (PS2 hardware),
# built as a release with the card (-DPRISM_NO_CARD32=1 -DPRISM_NE_CARD32=1); off/ = a release without it.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
S="${CARD32_SRC:-$HERE/../src}"
B="$HOME/prism_app_host/card32_render_bin"
mkdir -p "$B"
build() {
    out="$1"; shift
    gcc -O2 -w -DSET_RENDER "$@" -I"$HERE/stub" -I"$HERE/stub_ne" -I"$S" "$HERE/render.c" "$S/ui.c" "$S/screens.c" \
        "$S/mcard.c" "$S/netcnf.c" "$S/art.c" "$S/vmc.c" "$S/vmcbank.c" "$S/vmcw.c" "$S/vmcnew.c" "$S/settings.c" "$S/help.c" "$S/icons.c" "$S/intro.c" \
        "$S/titles.c" "$S/played.c" "$S/ne_gate.c" "$S/netg_entry.c" "$S/set_layout.c" "$S/netgames_core.c" "$S/nsrc_core.c" \
        "$HERE/stub_v15.c" "$HERE/stub_v61.c" "$HERE/stub_v65.c" "$HERE/stub_v67.c" "$HERE/stub_ne_render.c" "$HERE/stub_set_render.c" \
        "$S/cardpop.c" "$S/dnspre.c" -lm -o "$out"    # set_render.sh's list (the newest of the render scripts)
}
build "$B/render32" -DPRISM_NO_CARD32=1 -DPRISM_NE_CARD32=1
build "$B/render_off" -DPRISM_NO_CARD32=1
a=$(sha256sum "$2" "$3" | cut -c1-64 | tr '\n' ' ')
for w in ok:1 older:2 stock:0 unsure:1u bc:bc; do
    mkdir -p "$1/${w%%:*}"
    PRISM_CARD32_SHOT="${w##*:}" "$B/render32" "$HERE/prism_art_console.dat" "$1/${w%%:*}" "$2" "$3" | grep -E "^card |c32_" || true
done
mkdir -p "$1/off"
PRISM_CARD32_SHOT=1 "$B/render_off" "$HERE/prism_art_console.dat" "$1/off" "$2" "$3" | grep -E "c32_" || true
[ "$a" = "$(sha256sum "$2" "$3" | cut -c1-64 | tr '\n' ' ')" ] && echo "the two card files were not written" || { echo "FAIL: a card file changed"; exit 1; }
