#!/bin/bash
# usage: pick_render.sh <out dir>
H="$(cd "$(dirname "$0")" && pwd)"; L="${LAND:-$H/../../app_099ui1}/src"; B="$HOME/prism_app_host/pick_render"; mkdir -p "$B" "$1"
gcc -O1 -w -I"$H/stub" -I"$L" "$H/pick_render.c" "$L/ui.c" "$L/cardpop.c" -lm -o "$B/x" && "$B/x" "$1"
