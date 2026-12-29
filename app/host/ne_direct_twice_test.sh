#!/bin/bash
# 0.98 final5: launch_own() asks ne_direct_ready() BEFORE the mount step, ne_launch() asks it again AFTER ne_direct_prepare():
# the two answers must be the same for every state of the module's copy (ne_direct_twice_test.c, a session's test and
# script of 2026-12-24, taken into host/ by a session; only the paths and the always-on plants differ from the original).
#   MSYS_NO_PATHCONV=1 wsl -d PSBBN -- bash "<tree>/host/ne_direct_twice_test.sh"
# The real ne_direct.c and the real ps2cap_check; only the console calls are stood in for. Then three planted mistakes
# in a private copy of ne_direct.c prove the test can fail. Reads the tree, writes in $HOME/prism_ne_host/twice only.
ME="$(cd "$(dirname "$0")" && pwd)"
SRC="$ME/../src"; HERE="$ME"; B="$HOME/prism_ne_host/twice"
rm -rf "$B"; mkdir -p "$B"
FL=(-O1 -Wall -Wextra -Wno-format-truncation -Wno-unused-parameter -Wno-unused-function -Wno-unused-variable "-I$SRC" "-I$HERE/stub" "-I$HERE/stub_sysfs" "-I$HERE")
REN="-Dps2cap_live_read=b5_live_read -Dps2cap_sys_time=t_sys_time -Dps2cap_sys_shutdown=t_sys_shutdown -Dusleep=t_usleep"
one() {	# $1 name, $2 the ne_direct.c to use
  gcc "${FL[@]}" "-DNE_DIRECT_LOG=\"$B/$1.log\"" $REN -c "$2" -o "$B/$1.o" &&
  gcc "${FL[@]}" "-DNE_DIRECT_LOG=\"$B/$1.log\"" "$ME/ne_direct_twice_test.c" "$B/$1.o" "$SRC/ne_direct_core.c" "$SRC/ps2cap_core.c" "$SRC/sha256.c" -o "$B/$1" || { echo "BROKEN build $1"; return 3; }
  "$B/$1"
}
sha256sum "$SRC/ne_direct.c" "$SRC/ps2cap_core.c" "$SRC/ne_direct_core.c" | cut -c1-16,65-
one clean "$SRC/ne_direct.c"; rc=$?
echo "clean rc $rc"
if true; then
  n=0; bad=0
  plant() {	# name, sed script on a copy of ne_direct.c
    n=$((n + 1)); cp "$SRC/ne_direct.c" "$B/p$n.c"; sed -i "$2" "$B/p$n.c"
    if cmp -s "$SRC/ne_direct.c" "$B/p$n.c"; then echo "BAD PLANT  $1"; bad=$((bad + 1)); return; fi
    cp "$SRC"/*.h "$B"/ 2>/dev/null
    if one "p$n" "$B/p$n.c" > "$B/p$n.txt" 2>&1; then echo "MISSED  $1"; bad=$((bad + 1))
    elif grep -q BROKEN "$B/p$n.txt"; then echo "BROKEN  $1"; bad=$((bad + 1))
    else echo "killed  $1 | $(grep -c '^FAIL' "$B/p$n.txt") FAIL lines, first: $(grep -m1 '^FAIL' "$B/p$n.txt" | cut -c1-110)"; fi
  }
  plant "prepare wipes a copy of the right size (the module's copy is lost: yes before, no after)" 's/^\tif (sysFsStat(NE_BOOTCOPY, \&st) == 0 \&\& st.st_size == NE_BOOTPARAM_SZ)\(\r\?\)$/\tif (0)\1/'
  plant "the check passes whatever the card folder holds" 's/^\treturn sysFsStat(p, \&st) == 0 \&\& (st.st_mode \& 0170000) != 0040000;\(\r\?\)$/\treturn 1;\1/'
  plant "ready says yes to a block that failed its checks" 's/^\treturn bad == 0;\(\r\?\)$/\treturn 1;\1/'
  echo "planted: $n, not killed: $bad"
  [ "$bad" = 0 ] || rc=1
fi
echo "ne_direct_twice_test exit $rc"
exit $rc
