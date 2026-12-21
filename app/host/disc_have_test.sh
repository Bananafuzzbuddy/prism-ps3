#!/bin/bash
# 0.97 test 12: build and run host/disc_have_test.c on src/disc_have.c (DH_SRC = another copy of src). rc 3 = build broke
H=$(cd "$(dirname "$0")" && pwd); S=${DH_SRC:-$H/../src}; O=$(mktemp -d)
gcc -Wall -Wextra -Werror -fsanitize=address,undefined -I"$S" -o "$O/t" "$H/disc_have_test.c" "$S/disc_have.c" -include "$S/disc_have.h" 2>"$O/e" || { cat "$O/e"; echo "BROKEN build"; rm -rf "$O"; exit 3; }
"$O/t"; r=$?; rm -rf "$O"; exit $r
