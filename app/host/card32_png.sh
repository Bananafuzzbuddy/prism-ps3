#!/bin/bash
# WSL: the pictures of card32_render_run.sh as PNG files in the folder given
O="$HOME/prism_app_host/card32_render"; mkdir -p "$1"
python3 - "$O" "$1" <<'PY'
import sys, os, glob, zlib, struct
src, dst = sys.argv[1], sys.argv[2]
def png(path, w, h, rgb):
    raw = b"".join(b"\x00" + rgb[y*w*3:(y+1)*w*3] for y in range(h))
    def ch(t, d): return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + ch(b"IDAT", zlib.compress(raw, 6)) + ch(b"IEND", b""))
for f in sorted(glob.glob(src + "/*/c32_*.ppm")):
    d = open(f, "rb").read()
    parts = d.split(b"\n", 3)
    w, h = map(int, parts[1].split())
    name = os.path.basename(os.path.dirname(f)) + "_" + os.path.basename(f)[:-4] + ".png"
    png(os.path.join(dst, name), w, h, parts[3])
    print(name, w, h)
PY
