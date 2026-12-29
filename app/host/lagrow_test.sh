#!/bin/bash
# 0.99 test 8: the "Less input delay" row through the real src/screens.c on the PC, in the states and with the presses
# the page-picture tests do not make (their stand-in always says "ok, On" and forgets a save): the row when it can be
# used (X, Left, Right, Triangle, a save that fails), grey with an older netemu, with no netemu, when Prism cannot tell,
# and gone on a model without the netemu. A copy of host/ in a scratch folder gets a card2_shots.inc whose stand-in can
# change its state and remembers a save; card2_render.sh of that copy draws the pages. Nothing in the tree is written.
#   bash host/lagrow_test.sh [folder for the pictures]      exit code = failed checks (3 = could not run)
#   SRC=<another src folder>
exec 2>&1
H="$(cd "$(dirname "$0")" && pwd)"; S="${SRC:-$H/../src}"
W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT
mkdir -p "$W/home" "$W/out" && cp -r "$H" "$W/host" || { echo "BROKEN: no scratch copy of host"; exit 3; }
python3 -B - "$W/host/card2_shots.inc" <<'PY' || { echo "BROKEN: card2_shots.inc has changed shape, the row's presses were not put in"; exit 3; }
import sys
p = sys.argv[1]; s = open(p, encoding='utf-8', newline='').read().replace('\r\n', '\n')
old = ('int lag_state(void) { return VID_ST_OK; }\n'
       'int lag_game_off(const game_t *g) { (void)g; return 0; }\n'
       'int lag_game_set(const game_t *g, int off) { (void)g; (void)off; return 0; }\n')
new = ('static int lr_st = VID_ST_OK, lr_off, lr_sets, lr_fail;\n'
       'void ui_page_stale(void);\n'
       'int lag_state(void) { return lr_st; }\n'
       'int lag_game_off(const game_t *g) { (void)g; return lr_off; }\n'
       'int lag_game_set(const game_t *g, int off) { (void)g; lr_sets++; if (lr_fail) return -1; lr_off = off; return 0; }\n')
mark = '\t/* the row\'s list as card2_choose builds it: the cards, "The XMB\'s card", "No card" */\n'
if s.count(old) != 1 or s.count(mark) != 1:
    sys.exit(1)
mine = r'''	{	/* the Less input delay row. The cursor stands on "Card, slot 2" (row 2); the row is row 6 */
		int n0;
#define LR(WHAT) printf("lagrow %s: saves asked %d, file %s\n", WHAT, lr_sets - n0, lr_off ? "off" : "none")
		ui_pad(PAD_DOWN, 0); ui_pad(PAD_DOWN, 0); ui_pad(PAD_DOWN, 0); ui_pad(PAD_DOWN, 0);
		shot("lr_1_on", 400);	/* every picture at the same frame: the page moves with the frame count, so only then can two be compared */
		n0 = lr_sets; ui_pad(PAD_CROSS, 0); LR("X, was On"); shot("lr_2_off_after_x", 400);
		n0 = lr_sets; ui_pad(PAD_LEFT, 0); LR("Left, was Off");
		n0 = lr_sets; ui_pad(PAD_LEFT, 0); LR("Left, was On");
		n0 = lr_sets; ui_pad(PAD_RIGHT, 0); LR("Right, was Off");
		n0 = lr_sets; ui_pad(PAD_RIGHT, 0); LR("Right, was On");
		n0 = lr_sets; ui_pad(PAD_TRIANGLE, 0); LR("Triangle, was Off");
		n0 = lr_sets; ui_pad(PAD_TRIANGLE, 0); LR("Triangle, was On already");
		lr_st = VID_ST_OLD_NETEMU; ui_page_stale(); shot("lr_4_grey_older_netemu", 400);
		n0 = lr_sets; ui_pad(PAD_CROSS, 0); ui_pad(PAD_LEFT, 0); ui_pad(PAD_RIGHT, 0); ui_pad(PAD_TRIANGLE, 0); LR("grey (older netemu), X Left Right Triangle");
		lr_off = 1; ui_page_stale(); shot("lr_5_grey_older_file_says_off", 400);
		n0 = lr_sets; ui_pad(PAD_CROSS, 0); ui_pad(PAD_TRIANGLE, 0); LR("grey (older netemu), the file says off, X Triangle");
		lr_off = 0; lr_st = VID_ST_NO_NETEMU; ui_page_stale(); shot("lr_6_grey_no_netemu", 400);
		n0 = lr_sets; ui_pad(PAD_CROSS, 0); ui_pad(PAD_LEFT, 0); ui_pad(PAD_RIGHT, 0); ui_pad(PAD_TRIANGLE, 0); LR("grey (no netemu), X Left Right Triangle");
		lr_st = VID_ST_UNSURE; ui_page_stale(); shot("lr_7_grey_cannot_tell", 400);
		n0 = lr_sets; ui_pad(PAD_CROSS, 0); ui_pad(PAD_TRIANGLE, 0); LR("grey (cannot tell), X Triangle");
		lr_st = VID_ST_NO_MODEL; ui_page_stale(); shot("lr_8_other_model_no_row", 400);
		lr_st = VID_ST_OK; lr_off = 1; ui_page_stale(); shot("lr_9_ok_file_says_off", 400);
		lr_off = 0; ui_page_stale();
		lr_fail = 1; n0 = lr_sets; ui_pad(PAD_CROSS, 0); LR("X and the save fails, was On"); shot("lr_3_save_fails", 400); lr_fail = 0;
		ui_pad(PAD_UP, 0); ui_pad(PAD_UP, 0); ui_pad(PAD_UP, 0); ui_pad(PAD_UP, 0);
	}
'''
open(p, 'w', encoding='utf-8', newline='').write(s.replace(old, new).replace(mark, mine + mark))
PY
( cd "$W" && HOME="$W/home" SET_SRC="$S" PAGE_LAGFIX=1 bash "$W/host/card2_render.sh" "$W/out" ) > "$W/run.txt" 2>&1; rr=$?
[ $rr = 0 ] || { echo "BROKEN: card2_render.sh on the copy ended with $rr"; grep -a 'BROKEN\|error\|too wide' "$W/run.txt" | head -8; exit 3; }
fail=0; n=0
ok() { n=$((n + 1)); if [ "$2" = 1 ]; then :; else echo "FAIL  $1"; fail=$((fail + 1)); fi; }
grep -a '^lagrow ' "$W/run.txt" > "$W/got.txt"
cat > "$W/want.txt" <<'EOF'
lagrow X, was On: saves asked 1, file off
lagrow Left, was Off: saves asked 1, file none
lagrow Left, was On: saves asked 1, file off
lagrow Right, was Off: saves asked 1, file none
lagrow Right, was On: saves asked 1, file off
lagrow Triangle, was Off: saves asked 1, file none
lagrow Triangle, was On already: saves asked 0, file none
lagrow grey (older netemu), X Left Right Triangle: saves asked 0, file none
lagrow grey (older netemu), the file says off, X Triangle: saves asked 0, file off
lagrow grey (no netemu), X Left Right Triangle: saves asked 0, file none
lagrow grey (cannot tell), X Triangle: saves asked 0, file none
lagrow X and the save fails, was On: saves asked 1, file none
EOF
while IFS= read -r w; do
	if grep -qxF -- "$w" "$W/got.txt"; then r=1; else r=0; fi	# the answer is kept before the message below runs a command of its own
	ok "not as wanted: $w   (got: $(grep -aF -- "${w%%:*}:" "$W/got.txt" | head -1))" $r
done < "$W/want.txt"
ok "the run printed $(wc -l < "$W/got.txt") lines, 12 wanted" $([ "$(wc -l < "$W/got.txt")" = 12 ] && echo 1 || echo 0)
ok "the text of a page does not fit: $(grep -a 'too wide' "$W/run.txt" | head -1)" $(grep -aq ': 0 line(s) too wide' "$W/run.txt" && echo 1 || echo 0)
ok "the row was not in the pages drawn" $(grep -aq 'row IS in the pages drawn' "$W/run.txt" && echo 1 || echo 0)
for p in lr_1_on lr_2_off_after_x lr_3_save_fails lr_4_grey_older_netemu lr_5_grey_older_file_says_off lr_6_grey_no_netemu lr_7_grey_cannot_tell lr_8_other_model_no_row lr_9_ok_file_says_off; do
	ok "picture $p was not drawn" $([ -s "$W/out/$p.png" ] && echo 1 || echo 0)
done
# the pictures differ where the page differs, and are the same where it is the same
dif() { cmp -s "$W/out/$1.png" "$W/out/$2.png" && echo 0 || echo 1; }
same() { cmp -s "$W/out/$1.png" "$W/out/$2.png" && echo 1 || echo 0; }
ok "On and Off look the same" $(dif lr_1_on lr_2_off_after_x)
ok "grey (older netemu) looks like the row in use" $(dif lr_1_on lr_4_grey_older_netemu)
ok "grey (no netemu) looks like the row in use" $(dif lr_1_on lr_6_grey_no_netemu)
ok "grey (cannot tell) looks like the row in use" $(dif lr_1_on lr_7_grey_cannot_tell)
ok "the three grey reasons look the same" $([ "$(dif lr_4_grey_older_netemu lr_6_grey_no_netemu)$(dif lr_4_grey_older_netemu lr_7_grey_cannot_tell)$(dif lr_6_grey_no_netemu lr_7_grey_cannot_tell)" = 111 ] && echo 1 || echo 0)
ok "a model without the netemu still shows the row" $([ "$(dif lr_1_on lr_8_other_model_no_row)$(dif lr_4_grey_older_netemu lr_8_other_model_no_row)" = 11 ] && echo 1 || echo 0)
ok "a game whose file says off does not look like Off after X" $(same lr_2_off_after_x lr_9_ok_file_says_off)
ok "a save that fails leaves no trace on the page" $(dif lr_1_on lr_3_save_fails)
ok "a grey row shows the game file's value" $(same lr_4_grey_older_netemu lr_5_grey_older_file_says_off)
if [ -n "$1" ]; then mkdir -p "$1" && cp "$W/out"/lr_*.png "$1/" 2>/dev/null; echo "lagrow_test: pictures in $1"; fi
echo "lagrow_test: $n checks, $fail FAILED"
exit $fail
