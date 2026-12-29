#!/bin/bash
# 0.99, the game page's slot 2 row: the width of every new line of text, measured with the app's own font on the PC,
# and pictures of the page and of the row's list.
#   bash host/card2_render.sh [out dir]      exit 0 = every line fits its place and is the line the source shows
# The measured lines are cut out of the source (cardpick.c, screens.c, main.c), so a changed line is measured as changed.
# render.c is not changed: a copy gets host/card2_shots.inc and one more word for its third argument (as vid_render.sh).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
S="${SET_SRC:-$HERE/../src}"
O="${1:-$HOME/prism_app_host/card2_render}"
B="$HOME/prism_app_host/card2_render_bin"
mkdir -p "$B" "$O"
python3 - "$S" "$B/card2_say.h" <<'PY'
import re, sys
S, out = sys.argv[1], sys.argv[2]
def src(n): return open(S + '/' + n, encoding='utf-8', errors='replace').read()
cp, sc, mn = src('cardpick.c'), src('screens.c'), src('main.c')
def one(name, text, pat):
    m = re.findall(pat, text)
    if len(m) != 1:
        sys.exit('BROKEN: %s: the line is not in the source once (%d)' % (name, len(m)))
    return '#define %s "%s"\n' % (name, m[0])
h  = one('C2_SAY_SAME', cp, r'why == C2_SAME \? "(Slot 2[^"]*)"')
h += one('C2_SAY_GONE', cp, r': why == C2_GONE \? "(Slot 2[^"]*)"')
h += one('C2_SAY_BIG', cp, r'\n\t\t: "(Slot 2[^"]*)", nm\);')
h += one('C2_SAY_GREY', cp, r'why == C2_SAME \? "([^"]*)" : why == C2_BIG \? card32_why')
h += one('C2_SAY_HINT', sc, r't == PR_CARD2 \? "([^"]*)"')
h += one('C2_ROW1', sc, r'pg_add\(PR_CARD, "MEMORY CARD", "([^"]*)", v, gs_game_get')
h += one('C2_ROW2', sc, r'pg_add\(PR_CARD2, "MEMORY CARD", "([^"]*)", v, own')
h += one('C2_SAY_ASKED', cp, r'snprintf\(out, \(size_t\)n, "(Asked at the first start)"\);')
h += one('C2_SAY_ASK', cp, r'snprintf\(out, \(size_t\)n, "(Ask at start)"\);')
h += one('C2_SAY_NOCARD', mn, r'"(No PS2 memory card on the hard disk: slot 2[^"]*)"')
h += one('C2_SAY_DEF', mn, r'gs_game_set\(g, "card2", NULL\) \? "Could not save the choice\." : "([^"]*)"')
open(out, 'w', encoding='utf-8').write(h)
PY
awk -v inc="$HERE/card2_shots.inc" -v say="$B/card2_say.h" '
	/^#ifdef SET_RENDER/ && !a { print "#include \"ne_install.h\""; print "#include \"" say "\""; print "#include \"" inc "\""; a = 1 }
	/^#ifdef SET_RENDER/ && a == 2 { print "\tif (argc > 3 && !strcmp(argv[3], \"c2\"))"; print "\t\treturn c2_shots();"; a = 3 }
	{ print }
	/^#ifdef SET_RENDER/ && a == 1 { a = 2 }
' "$HERE/render.c" > "$B/render_c2.c"
grep -q 'return c2_shots();' "$B/render_c2.c" || { echo "BROKEN: render.c has changed shape, the measurement was not put in"; exit 3; }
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
gcc -O2 -Wall -Wno-unused-function -Wno-format-security -DSET_RENDER -DPRISM_HOME_BAR=1 -DPRISM_NE_VIDEO=1 $LAGDEF -DPRISM_PATCH_APPLY=1 -DPRISM_CONFIG_APPLY=1 -DPRISM_CONFIG_FETCH=1 -DPRISM_FILE_FETCH=1 -DUI_SERVER_TEXT -I"$HERE" -I"$HERE/stub" -I"$HERE/stub_ne" -I"$S" "$B/render_c2.c" "$S/ui.c" "$S/screens.c" \
	"$S/mcard.c" "$S/netcnf.c" "$S/art.c" "$S/vmc.c" "$S/vmcbank.c" "$S/vmcw.c" "$S/vmcnew.c" "$S/settings.c" "$S/help.c" "$S/icons.c" "$S/intro.c" \
	"$S/titles.c" "$S/played.c" "$S/ne_gate.c" "$S/netg_entry.c" "$S/set_layout.c" "$S/netgames_core.c" "$S/nsrc_core.c" "$S/ne_keep.c" "$S/vidset_core.c" "$S/lagfix_core.c" \
	"$HERE/stub_v15.c" "$HERE/stub_v61.c" "$HERE/stub_v65.c" "$HERE/stub_v67.c" "$HERE/stub_ne_render.c" "$HERE/stub_set_render.c" \
	"$S/cardpop.c" "$S/dnspre.c" "$S/dnsfind.c" "$S/dnsfind_core.c" -lm -o "$B/render" 2>&1 | grep -v 'warning\|^ \|^In file\|^In function\|In function\|^\.\.\.\|note:' | head -30
"$B/render" "$HERE/prism_art_console.dat" "$O" c2
python3 "$HERE/ppm2png.py" "$O" > /dev/null
echo "card2_render: $(ls "$O" | grep -c '^c2_.*\.png$') pictures in $O"
