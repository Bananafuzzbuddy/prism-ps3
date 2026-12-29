#!/bin/bash
# usage: ask_render.sh <out dir>
H="$(cd "$(dirname "$0")" && pwd)"; L="${LAND:-$H/../../app_099ui1}/src"; B="$HOME/prism_app_host/ask_render"; mkdir -p "$B" "$1"
gcc -O1 -w -I"$H/stub_pick" -I"$H/stub" -I"$L" "$H/ask_render.c" "$L/cardpop.c" "$L/ui.c" -lm -o "$B/x" && "$B/x" "$1"
