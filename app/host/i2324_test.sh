#!/bin/bash
# 0.98 items 23 and 24: the host tests of the staged changes. Exit code = failures.
#   MSYS_NO_PATHCONV=1 wsl -d PSBBN -- bash "<tree>/host/i2324_test.sh" [SRC_DIR]     (SRC_DIR lets a planted tree be tested)
set -u
H="$(cd "$(dirname "$0")" && pwd)"; S="${1:-$H/../src}"; B="$HOME/prism_i23_host/t"; mkdir -p "$B"
rc=0
FL=(-O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=undefined)
one() {	# name, then the sources
  local n="$1"; shift
  gcc "${FL[@]}" -I"$S" "$@" -o "$B/$n" 2> "$B/$n.err" || { cat "$B/$n.err" | head -20; echo "BROKEN $n build"; rc=3; return; }
  "$B/$n" || rc=1
}
one cancel_win "$H/cancel_win_test.c"
one home_quit "$H/home_quit_test.c"
one cardpend "$H/cardpend_test.c"
gcc -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -I"$H/stub" -I"$S" "$H/cardpop_test.c" "$S/cardpop.c" -o "$B/cardpop" 2> "$B/cardpop.err" \
  || { head -20 "$B/cardpop.err"; echo "BROKEN cardpop build"; rc=3; }
[ -x "$B/cardpop" ] && { "$B/cardpop" || rc=1; }
python3 "$H/i2324_text.py" "$S" || rc=1
echo "i2324_test exit $rc"
exit $rc
