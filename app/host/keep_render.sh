#!/bin/bash
# The next update (Bananafuzzbuddy 12-24): pictures of the netemu Install / Update / Remove box with its line about the keys.
#   bash host/keep_render.sh [out dir]   (PPM files; host/ppm2png.py converts)
# render.c is not changed: a copy gets host/keep_shots.inc and one more word for its third argument.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
S="${SET_SRC:-$HERE/../src}"
O="${1:-$HOME/prism_app_host/keep_render}"
B="$HOME/prism_app_host/keep_render_bin"
mkdir -p "$B" "$O"
awk -v inc="$HERE/keep_shots.inc" '
	/^#ifdef SET_RENDER/ && !a { print "#include \"ne_install.h\""; print "#include \"" inc "\""; a = 1 }
	/^#ifdef SET_RENDER/ && a == 2 { print "\tif (argc > 3 && !strcmp(argv[3], \"keep\"))"; print "\t\treturn keep_shots();"; a = 3 }
	{ print }
	/^#ifdef SET_RENDER/ && a == 1 { a = 2 }
' "$HERE/render.c" > "$B/render_keep.c"
grep -q 'return keep_shots();' "$B/render_keep.c" || { echo "BROKEN: render.c has changed shape, the keep shots were not put in"; exit 3; }
gcc -O2 -Wall -Wno-unused-function -DSET_RENDER -I"$HERE" -I"$HERE/stub" -I"$HERE/stub_ne" -I"$S" "$B/render_keep.c" "$S/ui.c" "$S/screens.c" \
	"$S/mcard.c" "$S/netcnf.c" "$S/art.c" "$S/vmc.c" "$S/vmcbank.c" "$S/vmcw.c" "$S/vmcnew.c" "$S/settings.c" "$S/help.c" "$S/icons.c" "$S/intro.c" \
	"$S/titles.c" "$S/played.c" "$S/ne_gate.c" "$S/netg_entry.c" "$S/set_layout.c" "$S/netgames_core.c" "$S/nsrc_core.c" "$S/ne_keep.c" \
	"$HERE/stub_v15.c" "$HERE/stub_v61.c" "$HERE/stub_v65.c" "$HERE/stub_v67.c" "$HERE/stub_ne_render.c" "$HERE/stub_set_render.c" \
	"$S/cardpop.c" "$S/dnspre.c" -lm -o "$B/render"
"$B/render" "$HERE/prism_art_console.dat" "$O" keep
ls "$O" | grep -c '^keep_.*\.ppm$'
