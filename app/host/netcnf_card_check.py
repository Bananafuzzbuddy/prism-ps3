"""The BWNETCNF save on a card, read through mymcplus (an outside reader, ECC checked), its .dat files decoded HERE by
an independent implementation (not src/netcnf.c). Read-only.

    python netcnf_card_check.py <card> dump          every file's text
    python netcnf_card_check.py <card> expect <file> <text with \\n escapes>
"""
import sys

from mymcplus import ps2mc

DF_EXISTS, DF_FILE = 0x8000, 0x0010


def read_save(path, save="BWNETCNF"):
    with open(path, "rb") as f:
        mc = ps2mc.ps2mc(f)
        out = {}
        d = mc.dir_open("/" + save)
        try:
            for ent in d:
                mode, name = ent[0], ent[8]
                name = name.decode("latin-1") if isinstance(name, bytes) else name
                if (mode & DF_EXISTS) and (mode & DF_FILE):
                    g = mc.open("/%s/%s" % (save, name), "rb")
                    out[name] = g.read()
                    g.close()
        finally:
            d.close()
        mc.close()
    return out


def plain(name, data):
    if not name.endswith(".dat"):
        return data
    b = bytearray()
    for i in range(0, len(data) - 1, 2):
        v = (data[i] | data[i + 1] << 8) ^ 0xFFFF
        v = ((v >> 1) | (v << 15)) & 0xFFFF
        b += bytes([v & 0xFF, v >> 8])
    if len(data) & 1:
        v = data[-1] ^ 0xFF
        b.append(((v >> 1) | (v << 7)) & 0xFF)
    return bytes(b)


def main(a):
    files = read_save(a[0])
    if a[1] == "dump":
        for n in sorted(files):
            print("== %s (%d)" % (n, len(files[n])))
            if n not in ("icon.sys", "SYS_NET.ICO"):
                print(plain(n, files[n]).decode("latin-1"), end="")
        return 0
    if a[1] == "expect":
        want = a[3].encode().decode("unicode_escape").encode("latin-1")
        got = plain(a[2], files[a[2]]) if a[2] in files else None
        if got == want:
            print("ok %s" % a[2])
            return 0
        print("FAIL %s: %r" % (a[2], got))
        return 1
    if a[1] == "absent":
        bad = [n for n in a[2:] if n in files]
        print("FAIL present: %s" % bad if bad else "ok absent %s" % " ".join(a[2:]))
        return 1 if bad else 0
    return 2


sys.exit(main(sys.argv[1:]))
