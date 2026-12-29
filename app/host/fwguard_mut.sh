#!/bin/bash
# 0.98: planted mistakes in src/fwguard.h; every one must make host/fwguard_test.sh print a FAIL line (a build break or a
# sanitizer stop is not a kill).   bash host/fwguard_mut.sh   (WSL)
H="$(cd "$(dirname "$0")" && pwd)"; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
python3 - "$H" "$T" <<'PY'
import os, shutil, subprocess, sys
H, T = sys.argv[1], sys.argv[2]; SRC = os.path.join(H, "..", "src"); core = open(os.path.join(SRC, "fwguard.h"), newline="").read()
P2 = "\t\tif ((u32)FWG_PEEK(fwg_be32(g + i * 8)) != fwg_be32(g + i * 8 + 4))\n\t\t{\n\t\t\t*at = i;\n\t\t\treturn FWG_GUARD;\n\t\t}\n"
M = [
 ("CRC not checked", "if (fwg_be32(b + n - 4) != fwg_crc32(b, n - 4))", "if (n == 0 && fwg_be32(b + n - 4) != fwg_crc32(b, n - 4))"),
 ("CRC over all but the last byte", "fwg_crc32(b, n - 4))", "fwg_crc32(b, n - 5))"),
 ("CRC compare inverted", "if (fwg_be32(b + n - 4) != fwg_crc32(b, n - 4))", "if (fwg_be32(b + n - 4) == fwg_crc32(b, n - 4))"),
 ("magic not checked", "\t\tif (b[i] != magic[i])\n\t\t\treturn FWG_MAGIC;", "\t\tif (n == 0 && b[i] != magic[i])\n\t\t\treturn FWG_MAGIC;"),
 ("magic: first 4 bytes only", "for (i = 0; i < 8; i++)\n\t\tif (b[i] != magic[i])", "for (i = 0; i < 4; i++)\n\t\tif (b[i] != magic[i])"),
 ("format not checked", "\tif (fwg_be32(b + 8) != FWG_FORMAT)\n\t\treturn FWG_VERSION;\n", ""),
 ("format: any up to 2", "if (fwg_be32(b + 8) != FWG_FORMAT)", "if (fwg_be32(b + 8) > 2u)"),
 ("length need not match the guard count", "if (k > FWG_GUARD_MAX || n != FWG_HEAD + 4u + k * 8u + 4u)", "if (k > FWG_GUARD_MAX)"),
 ("a longer file passes", "n != FWG_HEAD + 4u + k * 8u + 4u)", "n < FWG_HEAD + 4u + k * 8u + 4u)"),
 # "k > FWG_GUARD_MAX" alone and "n > FWG_FILE_MAX" alone each change nothing (the exact-length rule makes one imply the
 # other): they are planted together.
 ("no upper limit on the length or the guard count", "if (n < FWG_HEAD + 4u + 4u || n > FWG_FILE_MAX)\n\t\treturn FWG_LENGTH;\n\tfor (i = 0; i < 8; i++)\n\t\tif (b[i] != magic[i])\n\t\t\treturn FWG_MAGIC;\n\tif (fwg_be32(b + 8) != FWG_FORMAT)\n\t\treturn FWG_VERSION;\n\tk = fwg_be32(b + FWG_HEAD);\n\tif (k > FWG_GUARD_MAX || n != ", "if (n < FWG_HEAD + 4u + 4u)\n\t\treturn FWG_LENGTH;\n\tfor (i = 0; i < 8; i++)\n\t\tif (b[i] != magic[i])\n\t\t\treturn FWG_MAGIC;\n\tif (fwg_be32(b + 8) != FWG_FORMAT)\n\t\treturn FWG_VERSION;\n\tk = fwg_be32(b + FWG_HEAD);\n\tif (n != "),
 ("no guards is a go", "\tif (k == 0)\n\t\treturn FWG_EMPTY;\n", ""),
 ("window: no lower bound", "if (a < FWG_LO || a > FWG_HI - 4u || (a & 3u))", "if (a > FWG_HI - 4u || (a & 3u))"),
 ("window: no upper bound", "if (a < FWG_LO || a > FWG_HI - 4u || (a & 3u))", "if (a < FWG_LO || (a & 3u))"),
 ("window: upper bound one word late", "a > FWG_HI - 4u", "a > FWG_HI"),
 ("window: lower bound one word late", "a < FWG_LO ||", "a <= FWG_LO ||"),
 ("window: alignment not checked", " || (a & 3u))", ")"),
 ("window: refusal not told which guard", "\t\t\t*at = i;\n\t\t\treturn FWG_WINDOW;", "\t\t\treturn FWG_WINDOW;"),
 ("order not checked", "if (i && a <= last)", "if (i && a <= last && n == 0)"),
 ("order: the same address twice passes", "if (i && a <= last)", "if (i && a < last)"),
 ("the XMB is read before the file has passed", "\t\ta = fwg_be32(g + i * 8);\n", "\t\ta = fwg_be32(g + i * 8);\n\t\t(void)FWG_PEEK(a);\n"),
 ("no live check at all", "if ((u32)FWG_PEEK(fwg_be32(g + i * 8)) != fwg_be32(g + i * 8 + 4))", "if (n == 0 && (u32)FWG_PEEK(fwg_be32(g + i * 8)) != fwg_be32(g + i * 8 + 4))"),
 ("live compare inverted", "if ((u32)FWG_PEEK(fwg_be32(g + i * 8)) != fwg_be32(g + i * 8 + 4))", "if ((u32)FWG_PEEK(fwg_be32(g + i * 8)) == fwg_be32(g + i * 8 + 4))"),
 ("live compare: high half only", "if ((u32)FWG_PEEK(fwg_be32(g + i * 8)) != fwg_be32(g + i * 8 + 4))", "if ((u32)FWG_PEEK(fwg_be32(g + i * 8)) >> 16 != fwg_be32(g + i * 8 + 4) >> 16)"),
 ("live compare: low half only", "if ((u32)FWG_PEEK(fwg_be32(g + i * 8)) != fwg_be32(g + i * 8 + 4))", "if (((u32)FWG_PEEK(fwg_be32(g + i * 8)) & 0xFFFFu) != (fwg_be32(g + i * 8 + 4) & 0xFFFFu))"),
 ("only the first guard is checked", "\tfor (i = 0; i < k; i++)\t\t/* pass 2", "\tfor (i = 0; i < 1; i++)\t\t/* pass 2"),
 ("the last guard is not checked", "\tfor (i = 0; i < k; i++)\t\t/* pass 2", "\tfor (i = 0; i + 1 < k; i++)\t\t/* pass 2"),
 ("every other guard is checked", "\tfor (i = 0; i < k; i++)\t\t/* pass 2", "\tfor (i = 0; i < k; i += 2)\t\t/* pass 2"),
 ("reading goes on after the first wrong word", P2, "\t\tif ((u32)FWG_PEEK(fwg_be32(g + i * 8)) != fwg_be32(g + i * 8 + 4) && !last)\n\t\t{\n\t\t\t*at = i;\n\t\t\tlast = 0;\n\t\t\tn = 0;\n\t\t}\n\tif (!n)\n\t\treturn FWG_GUARD;\n"),
 ("a wrong word is told as guard 0", P2, P2.replace("*at = i;", "*at = 0;")),
 ("the word is read at the address + 4", "FWG_PEEK(fwg_be32(g + i * 8))", "FWG_PEEK(fwg_be32(g + i * 8) + 4u)"),
 ("a wrong word is a go", "\t\t\t*at = i;\n\t\t\treturn FWG_GUARD;", "\t\t\t*at = i;\n\t\t\treturn FWG_OK;"),
 ("count not handed back", "\t*count = k;\n", ""),
 ("why: guard told as crc", '"fwrow refused why=guard" : "fwrow ok"', '"fwrow refused why=crc" : "fwrow ok"'),
 ("why: a refusal reads as ok", 'r == FWG_MISSING ? "fwrow refused why=missing"', 'r == FWG_MISSING ? "fwrow ok"'),
]
bad = 0
for name, a, b in M:
    if core.count(a) != 1: print("BROKEN (pattern x%d) | %s" % (core.count(a), name)); bad += 1; continue
    d = os.path.join(T, "s"); shutil.rmtree(d, ignore_errors=True); shutil.copytree(SRC, d)
    open(os.path.join(d, "fwguard.h"), "w", newline="").write(core.replace(a, b))
    p = subprocess.run(["bash", os.path.join(H, "fwguard_test.sh"), d], capture_output=True, text=True)
    out = p.stdout + p.stderr
    if p.returncode == 1 and "FAIL" in out and "checks," in out: print("killed | %s | %s" % (name, [l for l in out.splitlines() if l.startswith("FAIL")][0][:110]))
    elif p.returncode == 3 or "BROKEN" in out or "error" in out or "ERROR" in out: print("BROKEN BUILD OR RUN | %s | %s" % (name, out[-300:])); bad += 1
    else: print("SURVIVED | %s" % name); bad += 1
print("fwguard_mut: %d mutants, %d not killed" % (len(M), bad)); sys.exit(bad != 0)
PY
