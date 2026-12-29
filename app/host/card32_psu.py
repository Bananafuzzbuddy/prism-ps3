#!/usr/bin/env python3
"""card32_psu.py: many PS2 save files (.psu) from one real one, for host/card32_test.sh (a card with many saves).

  card32_psu.py copies <in.psu> <out dir> <count> <name prefix>   the whole save, <count> times, each under its own folder name
  card32_psu.py tiny   <in.psu> <out dir> <count> <name prefix>   the same, but only the save's first file is kept (small saves)

A .psu is the card's own 512-byte entries in a row: the save's folder (its length = the entries that follow), ".",
"..", then each file's entry followed by its bytes filled up to 1024. Only the folder's name (+0x40, 32 bytes) and,
for tiny, its length (+4) are changed. Names: <prefix><4 digits>."""
import os, struct, sys


def main():
    kind, src, out, count, prefix = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5]
    d = open(src, "rb").read()
    n = struct.unpack_from("<I", d, 4)[0]
    if kind == "tiny":
        if n < 3:
            sys.exit("the save holds no file")
        flen = struct.unpack_from("<I", d, 512 * 3 + 4)[0]
        d = d[:4] + struct.pack("<I", 3) + d[8:512 * 4 + (flen + 1023) // 1024 * 1024]
    os.makedirs(out, exist_ok=True)
    for k in range(count):
        name = ("%s%04d" % (prefix, k)).encode()
        assert len(name) < 32
        open(os.path.join(out, "%s%04d.psu" % (prefix, k)), "wb").write(d[:0x40] + name.ljust(32, b"\0") + d[0x60:])
    print("%d files of %d bytes" % (count, len(d)))


if __name__ == "__main__":
    main()
