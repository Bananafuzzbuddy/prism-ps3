"""Vectors for host/bt_pads_test.c: the answers of lr/netemu_pad/pctool/mk_padfile.py (make) and lr/netemu_pad/padfile.py
(fix_hat, parse) on generated inputs. The C must give the same bytes. All test data is random: no real key or address,
except the optional real registry (argv[2]), whose answer is written to the vector file only (never printed).
  python3 bt_pads_vec.py <out dir> [real xRegistry.sys] [seed]
Vector file: u8 kind (1 make, 2 fix_hat, 3 check), u32 len, input, i32 rc, u32 len, expected bytes (big-endian u32/i32)."""
import contextlib, io, os, random, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
PAD = os.path.join(HERE, "..", "..", "netemu_pad")
sys.path.insert(0, PAD); sys.path.insert(0, os.path.join(PAD, "pctool"))
import padfile as P
import mk_padfile as M

REASONS = ["ok", "short", "magic", "reserved", "count", "length", "crc", "addr_mismatch", "addr_zero", "dup", "key_unused", "native_id", "desc_len"]
DS4 = bytes.fromhex("05010905a101850109300931093209350934093615002600ff75089506814209"   # a DS4-ish body around the hat
                    "39150025077504950181420509190129")
ID_POOL = list(P.WANTED) + list(P.NETEMU_NATIVE) + [(0x054C, 0x1234), (0x1234, 0x05C4)]


def wrap(body):
    n = len(body) + 11
    inner, rep = n - 6, n - 11
    return bytes([0x36, 0, inner & 0xFF, 0x36, inner >> 8, inner & 0xFF, 8, 0x22, 0x26, rep >> 8, rep & 0xFF]) + body


def desc(r):
    k = r.randrange(12)
    if k < 4:   # the DS4 case: one old hat inside a correct wrapper
        a, b = r.randbytes(r.randrange(0, 60)), r.randbytes(r.randrange(0, 60))
        return wrap(a + P.HAT_OLD + b)
    if k == 4:  # DualSense: already has the range
        return wrap(r.randbytes(r.randrange(0, 40)) + P.HAT_NEW + r.randbytes(r.randrange(0, 40)))
    if k == 5:  # two hats
        return wrap(P.HAT_OLD + r.randbytes(r.randrange(0, 20)) + P.HAT_OLD)
    if k == 6:  # wrong wrapper
        d = bytearray(wrap(r.randbytes(10) + P.HAT_OLD)); d[r.randrange(11)] ^= 1 << r.randrange(8); return bytes(d)
    if k == 7:  # the hat starts at 10, inside the wrapper: n = 276, rep = 0x109, so byte 10 is 0x09
        return bytes([0x36, 0, 0x0E, 0x36, 0x01, 0x0E, 8, 0x22, 0x26, 0x01, 0x09]) + P.HAT_OLD[1:] + r.randbytes(276 - 22)
    if k == 8:  # too long to grow
        return wrap(r.randbytes(P.DESC_MAX - 11 - 12 - r.randrange(0, 13)) + P.HAT_OLD)[:P.DESC_MAX]
    if k == 9:
        return wrap(DS4)
    if k == 10:
        return b""
    return r.randbytes(r.randrange(1, P.DESC_MAX))


def rec_blob(r, vid, pid, d, dlen=None):
    rec = bytearray(0x26E)
    rec[1] = r.randrange(256); struct.pack_into(">HH", rec, 2, vid, pid); rec[8] = r.randrange(256)
    struct.pack_into(">H", rec, 0x76, len(d) if dlen is None else dlen)
    rec[0x78:0x78 + min(len(d), 0x26E - 0x78)] = d[:0x26E - 0x78]
    if r.random() < 0.5:   # bytes after the description are not always zero
        for i in range(0x78 + len(d), 0x26E):
            rec[i] = r.randrange(256) if r.random() < 0.05 else 0
    return bytes(rec)


def registry(r, addrs):
    """names table at 0x10, data at 0x10000 (load() in mk_padfile.py), with the hid1..4 values and noise"""
    reg = bytearray(0x40000)
    names = ["/setting/bt/hid%d/%s" % (i, w) for i in range(1, 5) for w in ("linkkey", "sdpinfo")]
    names += ["/setting/bt/controller%d/linkkey" % i for i in range(1, 4)] + ["/setting/x/%d" % i for i in range(6)]
    if r.random() < 0.1:
        names.append(r.choice(names[:8]))      # the same name twice in the table
    r.shuffle(names)
    if r.random() < 0.08:
        names.insert(r.randrange(len(names)), "/l" + "x" * r.choice([299, 300, 301]))   # over 300: load() stops there
    i, off = 0x10, {}
    for nm in names:
        b = nm.encode()
        struct.pack_into(">HHB", reg, i, r.randrange(0xAABA), len(b), 1); reg[i + 5:i + 5 + len(b)] = b
        off.setdefault(nm, []).append(i - 0x10); i += 5 + len(b) + 1
    struct.pack_into(">H", reg, i, 0xAABB)
    vals = []
    for s in range(1, 5):
        if r.random() < 0.25:
            continue
        lk = bytearray(r.randbytes(0x88))
        lk[4:12] = addrs[s - 1]
        lk[0xC] = 0 if r.random() < 0.08 else r.randrange(1, 256)
        if r.random() < 0.05:
            lk = lk[:r.choice([0x87, 0x89, 0x40])] if r.random() < 0.7 else lk + b"x"
        vid, pid = r.choice(ID_POOL) if r.random() < 0.3 else r.choice(list(P.WANTED))
        d = desc(r)
        dl = None
        if r.random() < 0.05:
            dl = r.choice([0, P.DESC_MAX + 1, 0x1FF, 0xFFFF])
        sd = r.randbytes(4) + rec_blob(r, vid, pid, d, dl) + r.randbytes(2)
        if r.random() < 0.05:
            sd = sd[:0x273]
        elif r.random() < 0.05:
            sd = sd + r.randbytes(r.randrange(1, 9))    # longer than 0x274: skipped too
        vals.append(("/setting/bt/hid%d/linkkey" % s, bytes(lk)))
        vals.append(("/setting/bt/hid%d/sdpinfo" % s, sd))
        if r.random() < 0.1:   # a second record for the same name: the FIRST one counts (setdefault)
            vals.append(("/setting/bt/hid%d/linkkey" % s, r.randbytes(0x88)))
    vals += [("/setting/x/%d" % j, r.randbytes(r.randrange(1, 40))) for j in range(4)]
    r.shuffle(vals)
    j = 0x10000
    if r.random() < 0.5:
        reg[j:j + 2] = b"\x4d\x26"; j += 2
    for nm, v in vals:
        o = r.choice(off[nm])
        struct.pack_into(">HHHHB", reg, j, r.randrange(0xAABA), o, r.randrange(65536), len(v), r.randrange(256))
        reg[j + 9:j + 9 + len(v)] = v; j += 9 + len(v) + 1
    struct.pack_into(">H", reg, j, 0xAABB)
    if r.random() < 0.05:
        reg = reg[:r.choice([0x12, 0x30, 0x10001, j - 20, j + 3])]   # cut short
    return bytes(reg)


def mk(reg):
    try:
        with contextlib.redirect_stdout(io.StringIO()):
            data, n = M.make(reg)
        return (len(data), data) if n else (0, b"")
    except Exception:
        return (-1, b"")


def vec(f, kind, inp, rc, exp):
    f.write(struct.pack(">BI", kind, len(inp)) + inp + struct.pack(">iI", rc, len(exp)) + exp)


def main():
    out = sys.argv[1]; real = sys.argv[2] if len(sys.argv) > 2 and sys.argv[2] != "-" else None
    r = random.Random(int(sys.argv[3]) if len(sys.argv) > 3 else 20261220)
    os.makedirs(out, exist_ok=True)
    stats = {}
    with open(os.path.join(out, "vectors.bin"), "wb") as f:
        for _ in range(400):                       # 1: make() on whole registries
            pool = [r.randbytes(8) for _ in range(4)]
            if r.random() < 0.15:
                pool[r.randrange(1, 4)] = pool[0]     # two slots, one address: parse() says dup
            if r.random() < 0.05:
                pool[r.randrange(4)] = bytes(8)
            reg = registry(r, pool)
            rc, data = mk(reg)
            stats["make %s" % ("refused" if rc < 0 else "none" if rc == 0 else "%d pads" % data[4])] = stats.get("make %s" % ("refused" if rc < 0 else "none" if rc == 0 else "%d pads" % data[4]), 0) + 1
            vec(f, 1, reg, rc, data)
        for _ in range(600):                       # 2: fix_hat on record blobs
            blob = r.randbytes(8) + rec_blob(r, 0x054C, 0x09CC, desc(r)) + r.randbytes(6)
            got = P.fix_hat(blob)
            rc = -1 if len(got) != P.REC_SZ else (1 if got != blob else 0)
            stats["fix_hat %d" % rc] = stats.get("fix_hat %d" % rc, 0) + 1
            vec(f, 2, blob, rc, got if rc >= 0 else blob)
        for _ in range(400):                       # 3: parse on good, cut and one-bit-changed files
            ents = []
            for _ in range(r.randrange(0, 5)):
                a = r.randbytes(8); k = bytearray(a + r.randbytes(P.KEY_SZ - 8)); k[8] = r.randrange(1, 256)
                vid, pid = r.choice(ID_POOL) if r.random() < 0.15 else r.choice(list(P.WANTED))
                ents.append((bytes(k), a + rec_blob(r, vid, pid, desc(r)) + r.randbytes(6)))
            data = bytearray(P.build(ents))
            m = r.randrange(6)
            if m == 1 and len(data) > 1:
                data = data[:r.randrange(len(data))]
            elif m == 2:
                p = r.randrange(len(data)); data[p] ^= 1 << r.randrange(8)
            elif m == 3 and len(ents) > 1:   # a dup / mismatch / unused key, with the CRC made right again
                o = P.HDR + P.ENTRY_SZ; w = r.randrange(3)
                if w == 0: data[o:o + 8] = data[P.HDR:P.HDR + 8]; data[o + P.KEY_SZ:o + P.KEY_SZ + 8] = data[P.HDR:P.HDR + 8]
                elif w == 1: data[o + P.KEY_SZ] ^= 1
                else: data[o + 8] = 0
                struct.pack_into(">I", data, 8, __import__("zlib").crc32(bytes(data[P.HDR:])) & 0xFFFFFFFF)
            try:
                P.parse(bytes(data)); why = "ok"
            except P.PadFileError as e:
                why = str(e)
            stats["parse " + why] = stats.get("parse " + why, 0) + 1
            vec(f, 3, bytes(data), REASONS.index(why), b"")
        if real:
            reg = open(real, "rb").read()
            rc, data = mk(reg)
            vec(f, 1, reg, rc, data)
            stats["real registry"] = 1
    for k in sorted(stats):
        print("  %-22s %d" % (k, stats[k]))


if __name__ == "__main__":
    main()
