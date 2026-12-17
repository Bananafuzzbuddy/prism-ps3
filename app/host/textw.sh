#!/bin/bash
# width in px (F_SMALL, tracking 1) of each argument line on stdin, with the app's own font code
H="$(cd "$(dirname "$0")" && pwd)"; S="$H/../src"; T=$(mktemp -d)
cat > $T/w.c <<'C'
#include <stdio.h>
#include <string.h>
#include "gfx.h"
#include "ui.h"
int main(void){char l[300];while(fgets(l,300,stdin)){l[strcspn(l,"\n")]=0;printf("%4d  %s\n",text_w(F_SMALL,l,1)+0,l);}return 0;}
C
gcc -O1 -w -I"$H/stub" -I"$H/stub_ne" -I"$S" $T/w.c "$S/ui.c" -Wl,--unresolved-symbols=ignore-all -lm -o $T/w && $T/w
