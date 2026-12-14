"""Make a .nepatch (format: lr/netemu/PRISM_OWNPATCH_HANDOVER.md): "NEPATCH1", base ELF sha1, target ELF sha1,
u32 size, u32 count, count x (u32 offset, u16 len, new bytes). Only the changed byte runs: no Sony bytes.
usage: python mk_nepatch.py <base.elf> <target.elf> <out.nepatch>"""
import hashlib, struct, sys

def runs(a, b):
    i, n = 0, len(a)
    while i < n:
        if a[i] == b[i]:
            i += 1
            continue
        j = i
        while j < n and a[j] != b[j] and j - i < 0xFFFF:
            j += 1
        yield i, b[i:j]
        i = j

def main(base_p, tgt_p, out_p):
    a, b = open(base_p, "rb").read(), open(tgt_p, "rb").read()
    if len(a) != len(b):
        sys.exit("sizes differ")
    rs = list(runs(a, b))
    out = bytearray(b"NEPATCH1" + hashlib.sha1(a).digest() + hashlib.sha1(b).digest() + struct.pack(">II", len(b), len(rs)))
    for off, d in rs:
        out += struct.pack(">IH", off, len(d)) + d
    open(out_p, "wb").write(out)
    print("%s: %d runs, %d new bytes, %d B, sha256 %s" % (out_p, len(rs), sum(len(d) for _, d in rs), len(out),
                                                        hashlib.sha256(out).hexdigest()))

if __name__ == "__main__":
    main(*sys.argv[1:4])
