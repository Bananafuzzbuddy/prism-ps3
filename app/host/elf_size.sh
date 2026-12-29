#!/bin/bash
# 0.99: the linked program's size figures (text, data, bss) for this tree and, if given, another. usage: elf_size.sh [other tree]
exec 2>&1
export PATH="$HOME/ps3dev/ps3dev/bin:$HOME/ps3dev/ps3dev/ppu/bin:/usr/bin:/bin"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
for d in "$HERE" "$@"; do for e in "$d"/build/*.elf; do [ -f "$e" ] && { echo "$e"; ppu-size "$e" | tail -1; }; done; done
