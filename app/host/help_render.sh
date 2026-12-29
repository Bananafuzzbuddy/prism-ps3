#!/bin/bash
# The HELP pages: does every topic fit its page? Each is drawn with the app's own code on the PC and the picture's
# rows under the text are compared (host/help_shots.inc says how).
#   bash host/help_render.sh [out dir]      exit 0 = no page's text reaches the legend
# help.c's topics change with PRISM_NE_CARD32 and PRISM_NO_CARD32: both are on here, as in the package (the cut's own
# *_build.sh and build_app.sh), so the pages drawn are the package's pages.
# render.c is not changed: a copy gets host/help_shots.inc and one more word for its third argument (as card2_render.sh).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
S="${SET_SRC:-$HERE/../src}"
O="${1:-$HOME/prism_app_host/help_render}"
B="$HOME/prism_app_host/help_render_bin"
mkdir -p "$B" "$O"
# the package's switches are read from the tree's own build scripts, whatever the cut calls its script: build_app.sh
# and every *_build.sh beside it that runs it. None there (a copy of src and host alone): HELP_NO_BUILD_CHECK=1 says so.
if [ "${HELP_NO_BUILD_CHECK:-0}" != 1 ]; then
	T="$HERE/.."
	grep -q -- '-DPRISM_NO_CARD32=1' "$T/build_app.sh" 2>/dev/null || { echo "BROKEN: $T/build_app.sh is not there or no longer has -DPRISM_NO_CARD32=1: the package's help is not the help drawn here"; exit 3; }
	nb=0
	for f in "$T"/*_build.sh; do
		[ -e "$f" ] && grep -q 'build_app\.sh' "$f" || continue
		nb=$((nb + 1))
		grep -q 'PRISM_NE_CARD32=1' "$f" || { echo "BROKEN: $f does not set PRISM_NE_CARD32=1: the package's help is not the help drawn here"; exit 3; }
		# PRISM_CARD32=1 (the test switch) takes -DPRISM_NO_CARD32=1 away in build_app.sh: such a package has other help pages
		grep -Eq '(^|[^A-Z_])PRISM_CARD32=1' "$f" && { echo "BROKEN: $f sets PRISM_CARD32=1 (a test package): the package's help is not the help drawn here"; exit 3; }
	done
	[ "$nb" -gt 0 ] || { echo "BROKEN: no *_build.sh beside build_app.sh runs it: which switches the package has is not known"; exit 3; }
else
	echo "help_render: HELP_NO_BUILD_CHECK=1, the package's switches were NOT compared with the pages drawn here"
fi
awk -v inc="$HERE/help_shots.inc" '
	/^#ifdef SET_RENDER/ && !a { print "#include \"ne_install.h\""; print "#include \"" inc "\""; a = 1 }
	/^#ifdef SET_RENDER/ && a == 2 { print "\tif (argc > 3 && !strcmp(argv[3], \"help\"))"; print "\t\treturn help_shots();"; a = 3 }
	{ print }
	/^#ifdef SET_RENDER/ && a == 1 { a = 2 }
' "$HERE/render.c" > "$B/render_help.c"
grep -q 'return help_shots();' "$B/render_help.c" || { echo "BROKEN: render.c has changed shape, the check was not put in"; exit 3; }
rm -f "$B/render" "$O"/help_*.ppm "$O"/help_*.png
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
gcc -O2 -Wall -Wno-unused-function -Wno-format-security -DSET_RENDER -DPRISM_NE_CARD32=1 -DPRISM_NO_CARD32=1 -DPRISM_HOME_BAR=1 -DPRISM_NE_VIDEO=1 $LAGDEF -DPRISM_PATCH_APPLY=1 -DPRISM_CONFIG_APPLY=1 -DPRISM_CONFIG_FETCH=1 -DPRISM_FILE_FETCH=1 -DUI_SERVER_TEXT -I"$HERE" -I"$HERE/stub" -I"$HERE/stub_ne" -I"$S" "$B/render_help.c" "$S/ui.c" "$S/screens.c" \
	"$S/mcard.c" "$S/netcnf.c" "$S/art.c" "$S/vmc.c" "$S/vmcbank.c" "$S/vmcw.c" "$S/vmcnew.c" "$S/settings.c" "$S/help.c" "$S/icons.c" "$S/intro.c" \
	"$S/titles.c" "$S/played.c" "$S/ne_gate.c" "$S/netg_entry.c" "$S/set_layout.c" "$S/netgames_core.c" "$S/nsrc_core.c" "$S/ne_keep.c" "$S/vidset_core.c" "$S/lagfix_core.c" \
	"$HERE/stub_v15.c" "$HERE/stub_v61.c" "$HERE/stub_v65.c" "$HERE/stub_v67.c" "$HERE/stub_ne_render.c" "$HERE/stub_set_render.c" \
	"$S/cardpop.c" "$S/dnspre.c" "$S/dnsfind.c" "$S/dnsfind_core.c" -lm -o "$B/render" 2>&1 | grep -v 'warning\|^ \|^In file\|^In function\|In function\|^\.\.\.\|note:' | head -30
rc=0
"$B/render" "$HERE/prism_art_console.dat" "$O" help || rc=$?
python3 "$HERE/ppm2png.py" "$O" > /dev/null
echo "help_render: $(ls "$O" | grep -c '^help_.*\.png$') pictures in $O"
exit $rc
