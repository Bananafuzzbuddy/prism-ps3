#!/bin/bash
# 0.98: the Circle window before a start (src/cancel_win.h) and its planted mistakes, on the PC. Run from lr/app: bash host/cancel_win_test.sh
set -u -o pipefail
H="$(cd "$(dirname "$0")" && pwd)"; S="$H/../src"; B="$HOME/prism_app_host/cancel_win"; mkdir -p "$B/m"
gcc -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -I"$S" "$H/cancel_win_test.c" -o "$B/t" || exit 1
"$B/t" || exit 1
grep -q 'cancel_win_step(was, now, PAD_CIRCLE)' "$S/main.c" && grep -q 'for (t = 0; t < cancel_win_steps(); t++)' "$S/main.c" \
	&& ! grep -q 'define LAUNCH_CANCEL_MS' "$S/main.c" || { echo "FAIL main.c does not use cancel_win.h for the window"; exit 1; }
# planted mistakes: each must be caught by a FAIL line (a mistake that does not compile is BROKEN, never a kill)
n=0; bad=0
plant() {	# what, sed expression
	n=$((n + 1)); sed "$2" "$S/cancel_win.h" > "$B/m/cancel_win.h"
	if cmp -s "$S/cancel_win.h" "$B/m/cancel_win.h"; then echo "BROKEN  $1 (nothing changed)"; bad=$((bad + 1)); return; fi
	if ! gcc -O1 -Wall -Wextra -Werror -I"$B/m" "$H/cancel_win_test.c" -o "$B/m/t" 2> "$B/m/err.txt"; then echo "BROKEN  $1 (does not build)"; bad=$((bad + 1)); return; fi
	"$B/m/t" > "$B/m/out.txt" 2>&1	# (not piped: with pipefail the test's own exit 1 would read as "no FAIL line")
	if grep -q '^FAIL' "$B/m/out.txt"; then echo "killed  $1 | $(grep -m1 '^FAIL' "$B/m/out.txt")"; else echo "SURVIVED  $1"; bad=$((bad + 1)); fi
}
plant "a held Circle cancels" 's/((now & ~\*was) & mask) != 0/((now | (*was \& 0)) \& mask) != 0/'
plant "any new button cancels" 's/((now & ~\*was) & mask) != 0/((now \& ~*was) | (mask \& 0)) != 0/'
plant "the look before is never remembered" 's/^\t\*was = now;$/\t*was = *was | (now \& 0);/'
plant "the look before is forgotten" 's/^\t\*was = now;$/\t*was = now \& 0;/'
plant "never cancels" 's/^\treturn hit;$/\treturn hit \& 0;/'
plant "a release cancels" 's/((now & ~\*was) & mask) != 0/((~now \& *was) \& mask) != 0/'
plant "the window is 5 seconds" 's/LAUNCH_CANCEL_MS\t2500/LAUNCH_CANCEL_MS\t5000/'
plant "the window is a quarter second" 's/LAUNCH_CANCEL_MS\t2500/LAUNCH_CANCEL_MS\t250/'
plant "the window is 1.5 seconds again (0.98 final made it 2.5)" 's/LAUNCH_CANCEL_MS\t2500/LAUNCH_CANCEL_MS\t1500/'
plant "one look fewer" 's|return LAUNCH_CANCEL_MS / LAUNCH_CANCEL_STEP_MS;|return LAUNCH_CANCEL_MS / LAUNCH_CANCEL_STEP_MS - 1;|'
# 0.98 final: the mount's watch and the window on the clock
plant "the watch counts a release" 's/^\t\*seen |= now & ~\*was;$/\t*seen |= ~now \& *was;/'
plant "the watch keeps only the last look's presses" 's/^\t\*seen |= now & ~\*was;$/\t*seen = now \& ~*was;/'
plant "the watch counts a button that is held" 's/^\t\*seen |= now & ~\*was;$/\t*seen |= now | (*was \& 0);/'
plant "any button seen in the mount cancels" 's/^\treturn (seen & mask) != 0;$/\treturn (seen | (mask \& 0)) != 0;/'
plant "a press in the mount never cancels" 's/^\treturn (seen & mask) != 0;$/\treturn (seen \& mask \& 0) != 0;/'
plant "the sleep is a whole step again (3.3 s)" 's/^\t\treturn 0;$/\t\treturn (unsigned)step;/; s/(unsigned)(due - elapsed_us);/(unsigned)step;/'
plant "no sleep at all" 's/(unsigned)(due - elapsed_us);/0u;/'
plant "the window opens after a hand-over" 's/^\treturn ask && (ps2 || self);$/\treturn ask \&\& (ps2 || self || 1);/'
plant "the window opens where Circle was not offered" 's/^\treturn ask && (ps2 || self);$/\treturn (ps2 || self) || (ask \& 0);/'
plant "no window for a PS1 start" 's/^\treturn ask && (ps2 || self);$/\treturn ask \&\& (ps2 || (self \& 0));/'
plant "no window for a PS2 start" 's/^\treturn ask && (ps2 || self);$/\treturn ask \&\& ((ps2 \& 0) || self);/'
echo "cancel_win planted mistakes: $n, not killed: $bad"
exit $bad
