#!/bin/bash
# 0.99, the picture size rows: the width of every new line of text, measured with the app's own font on the PC.
#   bash host/vid_render.sh      exit 0 = every line fits its place
# render.c is not changed: a copy gets host/vid_shots.inc and one more word for its third argument (as keep_render.sh).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
S="${SET_SRC:-$HERE/../src}"
B="$HOME/prism_app_host/vid_render_bin"
mkdir -p "$B"
awk -v inc="$HERE/vid_shots.inc" '
	/^#ifdef SET_RENDER/ && !a { print "#include \"" inc "\""; a = 1 }
	/^#ifdef SET_RENDER/ && a == 2 { print "\tif (argc > 3 && !strcmp(argv[3], \"vid\"))"; print "\t\treturn vid_shots();"; a = 3 }
	{ print }
	/^#ifdef SET_RENDER/ && a == 1 { a = 2 }
' "$HERE/render.c" > "$B/render_vid.c"
grep -q 'return vid_shots();' "$B/render_vid.c" || { echo "BROKEN: render.c has changed shape, the measurement was not put in"; exit 3; }
gcc -O2 -Wall -Wno-unused-function -DSET_RENDER -I"$HERE" -I"$HERE/stub" -I"$HERE/stub_ne" -I"$S" "$B/render_vid.c" "$S/ui.c" "$S/screens.c" \
	"$S/mcard.c" "$S/netcnf.c" "$S/art.c" "$S/vmc.c" "$S/vmcbank.c" "$S/vmcw.c" "$S/vmcnew.c" "$S/settings.c" "$S/help.c" "$S/icons.c" "$S/intro.c" \
	"$S/titles.c" "$S/played.c" "$S/ne_gate.c" "$S/netg_entry.c" "$S/set_layout.c" "$S/netgames_core.c" "$S/nsrc_core.c" "$S/ne_keep.c" "$S/vidset_core.c" "$S/lagfix_core.c" \
	"$HERE/stub_v15.c" "$HERE/stub_v61.c" "$HERE/stub_v65.c" "$HERE/stub_v67.c" "$HERE/stub_ne_render.c" "$HERE/stub_set_render.c" \
	"$S/cardpop.c" "$S/dnspre.c" -lm -o "$B/render" 2>&1 | grep -v 'warning\|^ \|^In file\|note:' | head -20
"$B/render" "$HERE/prism_art_console.dat" "$HOME/prism_app_host" vid
