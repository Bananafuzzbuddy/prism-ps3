#!/bin/bash
# 0.99: planted mistakes in ne_cfg.c's cheats line; host/ne_cfg_test.c must fail on every one. PC only, the tree is not changed.
HERE="$(cd "$(dirname "$0")" && pwd)"; S="$HERE/../src"; B="$HOME/prism_app_host/ne_cfg_cheats_mut"; mkdir -p "$B"
n=0; miss=0; broken=0
plant() {	# name, sed expression
	n=$((n + 1))
	sed "$2" "$S/ne_cfg.c" > "$B/ne_cfg.c"
	cmp -s "$S/ne_cfg.c" "$B/ne_cfg.c" && { echo "BROKEN $1: the plant changed nothing"; broken=$((broken + 1)); return; }
	gcc -O1 -I"$S" "$HERE/ne_cfg_test.c" "$B/ne_cfg.c" -o "$B/t" 2>/dev/null || { echo "caught (does not compile) $1"; return; }
	if "$B/t" | tail -1 | grep -q ' 0 failed'; then echo "NOT CAUGHT $1"; miss=$((miss + 1)); else echo "caught $1"; fi
}
plant "any non-zero writes the line"        's/if (l->cheats == 1)/if (l->cheats)/'
plant "never written"                       's/if (l->cheats == 1)/if (l->cheats == 7)/'
plant "written for 0"                       's/if (l->cheats == 1)/if (l->cheats == 0)/'
plant "cheats=0 text"                       's/"cheats=1\\n"/"cheats=0\\n"/'
plant "no line break"                       's/"cheats=1\\n"/"cheats=1"/'
plant "other key"                           's/"cheats=1\\n"/"cheat=1\\n"/'
plant "after video (order)"                 '/this start.s cheats file is there/,/^\t}$/{H;d};/^\treturn k;$/{x;G}'
echo "ne_cfg_cheats_mut: $n planted, $miss not caught, $broken broken"
[ $miss = 0 ] && [ $broken = 0 ]
