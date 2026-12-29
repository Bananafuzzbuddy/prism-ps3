#!/bin/bash
# The launch-file I/O-discipline core (host/cht_launch_test.c + src/cht_launch.c). Exit code = failures.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
S="${CL_SRC:-$HERE/../src}"
B="$HOME/prism_app_host/cht_launch_test"
rm -rf "$B"; mkdir -p "$B/w"
gcc -O1 -g -Wall -Wextra -Wno-unused-function -fsanitize=address,undefined -I"$S" \
	"$HERE/cht_launch_test.c" "$S/cht_launch.c" -o "$B/t" || { echo "BUILD-BROKEN"; exit 99; }
"$B/t" "$B/w"
