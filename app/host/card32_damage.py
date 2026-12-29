#!/usr/bin/env python3
"""card32_damage.py: a DAMAGED copy of a PS2 card file, for host/card32_test.sh section 9.

  card32_damage.py <card.VM2> <out.VM2> <save folder> <length> [loop|-] [file name]

The largest file of the named save (or the file named) gets <length> (a number, 0x.. allowed) written into its entry; with "loop" its
first cluster's chain entry is also pointed at itself. Nothing else changes. Prints the file's name and old length.
With the file name "@folder" the save's own entry in the main folder gets <length> as its entry count instead.
After a session's lr/run_098final5/damaged_card_make.py (which takes the first save and one fixed length); this one
also knows a true 32 MB card (one file with the 512-byte mark behind the card's own bytes)."""
import struct, sys

src, dst, save, newlen = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4], 0)
loop = len(sys.argv) > 5 and sys.argv[5] == "loop"
want = sys.argv[6] if len(sys.argv) > 6 else None
b = bytearray(open(src, "rb").read())
assert b[:28] == b"Sony PS2 Memory Card Format ", "not a PS2 card"
body = len(b) - 512 if len(b) == 34603520 else len(b)
page, ppc = struct.unpack_from("<HH", b, 0x28)
spare = 16 if body % (page + 16) == 0 else 0
cl = page * ppc
alloc_offset, alloc_end, rootdir = struct.unpack_from("<III", b, 0x34)
ifc = struct.unpack_from("<32I", b, 0x50)
per = cl // 4


def cl_off(n, off):
    p, o = divmod(off, page)
    return (n * ppc + p) * (page + spare) + o


def rd(n, off, ln):
    out = bytearray()
    while ln:
        take = min(ln, page - off % page)
        o = cl_off(n, off)
        out += b[o:o + take]
        off += take
        ln -= take
    return bytes(out)


def fat_where(n):
    fatcl = struct.unpack("<I", rd(ifc[n // (per * per)], 4 * ((n // per) % per), 4))[0]
    return fatcl, 4 * (n % per)


def fat(n):
    c, o = fat_where(n)
    return struct.unpack("<I", rd(c, o, 4))[0]


def chain(first, count):
    out, k = [], first
    while len(out) < count:
        out.append(k)
        e = fat(k)
        if e == 0xFFFFFFFF or not e & 0x80000000:
            break
        k = e & 0x7FFFFFFF
    return out


def entries(first, count):
    cls = chain(first, (count * 512 + cl - 1) // cl)
    return [(cls[i * 512 // cl], (i * 512) % cl) for i in range(count) if i * 512 // cl < len(cls)]


rootlen = struct.unpack_from("<I", rd(alloc_offset + rootdir, 0, 512), 4)[0]
for (c, o) in entries(rootdir, rootlen):
    e = rd(alloc_offset + c, o, 512)
    mode, dlen, dfirst = struct.unpack_from("<H", e, 0)[0], struct.unpack_from("<I", e, 4)[0], struct.unpack_from("<I", e, 0x10)[0]
    if not (mode & 0x8000 and mode & 0x20) or e[0x40:0x60].split(b"\0")[0].decode("ascii", "replace") != save:
        continue
    if want == "@folder":
        struct.pack_into("<I", b, cl_off(alloc_offset + c, o + 4), newlen)
        open(dst, "wb").write(b)
        print("@folder %d" % dlen)
        sys.exit(0)
    best = None
    for (fc, fo) in entries(dfirst, dlen)[2:]:
        f = rd(alloc_offset + fc, fo, 512)
        fmode, flen, ffirst = struct.unpack_from("<H", f, 0)[0], struct.unpack_from("<I", f, 4)[0], struct.unpack_from("<I", f, 0x10)[0]
        fname = f[0x40:0x60].split(b"\0")[0].decode("ascii", "replace")
        if fmode & 0x8000 and fmode & 0x10 and flen and (fname == want if want else best is None or flen > best[2]):
            best = (fc, fo, flen, ffirst, fname)
    if not best:
        sys.exit("the save holds no file with bytes")
    fc, fo, flen, ffirst, fname = best
    struct.pack_into("<I", b, cl_off(alloc_offset + fc, fo + 4), newlen)
    if loop:
        c2, o2 = fat_where(ffirst)
        struct.pack_into("<I", b, cl_off(c2, o2), 0x80000000 | ffirst)
    open(dst, "wb").write(b)
    print("%s %d" % (fname, flen))
    sys.exit(0)
sys.exit("no save of that name on this card")
