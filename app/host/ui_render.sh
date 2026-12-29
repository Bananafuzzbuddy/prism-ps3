#!/bin/bash
# 0.99 (Bananafuzzbuddy 12-25): pictures of the HOME screen's icon row and the pages behind it.
#   bash host/ui_render.sh [out dir]   (PPM files; host/ppm2png.py converts)
# render.c is not changed: a copy gets host/ui_shots.inc and one more word for its third argument (as keep_render.sh).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
S="${SET_SRC:-$HERE/../src}"
O="${1:-$HOME/prism_app_host/ui_render}"
B="$HOME/prism_app_host/ui_render_bin"
mkdir -p "$B" "$O"
awk -v inc="$HERE/ui_shots.inc" '
	/^#ifdef SET_RENDER/ && !a { print "#include \"ne_install.h\""; print "#include \"" inc "\""; a = 1 }
	/^#ifdef SET_RENDER/ && a == 2 { print "\tif (argc > 3 && !strcmp(argv[3], \"ui\"))"; print "\t\treturn ui_shots();"; a = 3 }
	{ print }
	/^#ifdef SET_RENDER/ && a == 1 { a = 2 }
' "$HERE/render.c" > "$B/render_ui.c"
grep -q 'return ui_shots();' "$B/render_ui.c" || { echo "BROKEN: render.c has changed shape, the shots were not put in"; exit 3; }
# 0.99 test 8: the "Less input delay" row is drawn only when the package has it. The tree's own *_build.sh that runs
# build_app.sh says so (PAGE_LAGFIX=0 or 1 overrides, for a look at the other kind of page).
LAGDEF=; lagnb=0
for f in "$HERE/.."/*_build.sh; do
	[ -e "$f" ] && grep -q 'build_app\.sh' "$f" || continue
	lagnb=$((lagnb + 1))
	if grep -Eq '(^|[^A-Z_])PRISM_NE_LAGFIX=1' "$f"; then LAGDEF=-DPRISM_NE_LAGFIX=1; fi
done
if [ "$lagnb" = 0 ]; then LAGDEF=-DPRISM_NE_LAGFIX=1; fi	# a copy of host and src alone: the row is drawn, as before test 8
if [ "${PAGE_LAGFIX:-}" = 1 ]; then LAGDEF=-DPRISM_NE_LAGFIX=1; fi
if [ "${PAGE_LAGFIX:-}" = 0 ]; then LAGDEF=; fi
if [ -n "$LAGDEF" ]; then echo "page render: the Less input delay row IS in the pages drawn"; else echo "page render: the Less input delay row is NOT in the pages drawn"; fi
gcc -O2 -Wall -Wno-unused-function -DSET_RENDER -DPRISM_HOME_BAR=1 -DPRISM_NE_VIDEO=1 $LAGDEF -DPRISM_PATCH_APPLY=1 -DPRISM_CONFIG_APPLY=1 -DPRISM_CONFIG_FETCH=1 -DPRISM_FILE_FETCH=1 -DUI_SERVER_TEXT -I"$HERE" -I"$HERE/stub" -I"$HERE/stub_ne" -I"$S" "$B/render_ui.c" "$S/ui.c" "$S/screens.c" \
	"$S/mcard.c" "$S/netcnf.c" "$S/art.c" "$S/vmc.c" "$S/vmcbank.c" "$S/vmcw.c" "$S/vmcnew.c" "$S/settings.c" "$S/help.c" "$S/icons.c" "$S/intro.c" \
	"$S/titles.c" "$S/played.c" "$S/ne_gate.c" "$S/netg_entry.c" "$S/set_layout.c" "$S/netgames_core.c" "$S/nsrc_core.c" "$S/ne_keep.c" "$S/vidset_core.c" "$S/lagfix_core.c" \
	"$HERE/stub_v15.c" "$HERE/stub_v61.c" "$HERE/stub_v65.c" "$HERE/stub_v67.c" "$HERE/stub_ne_render.c" "$HERE/stub_set_render.c" \
	"$S/cardpop.c" "$S/dnspre.c" "$S/dnsfind.c" "$S/dnsfind_core.c" -lm -o "$B/render" 2>&1 | grep -v 'warning\|^ \|^In file\|^In function\|In function\|^\.\.\.\|note:' | head -30
"$B/render" "$HERE/prism_art_console.dat" "$O" ui
python3 "$HERE/ppm2png.py" "$O" > /dev/null
ls "$O" | grep -c '^ui_.*\.png$'
