"""Make a .nepatch (format: lr/netemu/PRISM_OWNPATCH_HANDOVER.md): "NEPATCH1", base ELF sha1, target ELF sha1,
u32 size, u32 count, count x (u32 offset, u16 len, new bytes). Only the changed byte runs: no Sony bytes.
With --copy TO:FROM:LEN (hex; may be given again) it is "NEPATCH2": those bytes of the target are Sony's, a second copy of
what the base has at FROM. They are left out of the runs, and a table goes last: u32 n, n x (u32 to, u32 from, u32 len).
The applier writes the runs, then copies from the user's own file.
usage: python mk_nepatch.py <base.elf> <target.elf> <out.nepatch> [--copy TO:FROM:LEN ...]"""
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

def main(base_p, tgt_p, out_p, *opt):
    a, b = open(base_p, "rb").read(), open(tgt_p, "rb").read()
    if len(a) != len(b):
        sys.exit("sizes differ")
    if opt[0::2] != ("--copy",) * (len(opt) // 2) or len(opt) % 2:
        sys.exit(__doc__)
    copies = [tuple(int(x, 16) for x in o.split(":")) for o in opt[1::2]]
    want = bytearray(b)
    for to, frm, n in copies:
        if not n or a[frm:frm + n] != b[to:to + n] or a[frm:frm + n] != b[frm:frm + n]:
            sys.exit("--copy %x:%x:%x: the target has other bytes there" % (to, frm, n))
        want[to:to + n] = a[to:to + n]          # no run carries them
    rs = list(runs(a, bytes(want)))
    out = bytearray((b"NEPATCH2" if copies else b"NEPATCH1") + hashlib.sha1(a).digest() + hashlib.sha1(b).digest() + struct.pack(">II", len(b), len(rs)))
    for off, d in rs:
        out += struct.pack(">IH", off, len(d)) + d
    if copies:
        out += struct.pack(">I", len(copies)) + b"".join(struct.pack(">III", *c) for c in copies)
    open(out_p, "wb").write(out)
    print("%s: %d runs, %d new bytes, %d B, sha256 %s" % (out_p, len(rs), sum(len(d) for _, d in rs), len(out),
                                                        hashlib.sha256(out).hexdigest()))

if __name__ == "__main__":
    main(*sys.argv[1:])
