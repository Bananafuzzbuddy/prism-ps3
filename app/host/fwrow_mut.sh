#!/bin/bash
# 12-19: planted mistakes in src/fwrow_core.c; every one must make host/fwrow_test.sh print a FAIL line (a build break is not a kill).
# bash host/fwrow_mut.sh   (WSL)
H="$(cd "$(dirname "$0")" && pwd)"; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
python3 - "$H" "$T" <<'PY'
import os, shutil, subprocess, sys
H, T = sys.argv[1], sys.argv[2]; SRC = os.path.join(H, "..", "src"); core = open(os.path.join(SRC, "fwrow_core.c"), newline="").read()
M = [
 ("compare only size, not sha", "if (k == 64 && !sha_hex[64])", "if (1)"),
 ("sha prefix only (first 8)", "if (k == 64 && !sha_hex[64])", "if (k >= 8)"),
 ("case-sensitive hex", "static int lc(int c) { return c >= 'A' && c <= 'F' ? c + 32 : c; }", "static int lc(int c) { return c; }"),
 ("size ignored", "if (rows[i].vsh_size != size)\n\t\t\tcontinue;", "if (rows[i].vsh_size != size && size == 0)\n\t\t\tcontinue;"),
 ("compiled: guard words skipped", "if (r->guard[i][0] != z->guard[i][0] || r->guard[i][1] != z->guard[i][1])", "if (0)"),
 ("compiled: guard words only compared by address", "r->guard[i][0] != z->guard[i][0] || r->guard[i][1] != z->guard[i][1]", "r->guard[i][0] != z->guard[i][0]"),
 ("compiled: n_guard not compared", "if (r->n_guard != z->n_guard)\n\t\treturn 0;", ""),
 ("compiled: ctl_hash skipped", " || memcmp(r->ctl_hash, z->ctl_hash, sizeof r->ctl_hash)", ""),
 ("compiled: ctl_range skipped", "memcmp(r->ctl_range, z->ctl_range, sizeof r->ctl_range) || ", ""),
 ("compiled: code_hi skipped", "\n\t    || r->code_hi != z->code_hi", "\n\t   "),
 ("compiled: always 1", "int fw_row_compiled(const fw_row_t *r)\n{", "int fw_row_compiled(const fw_row_t *r)\n{\n\treturn r != NULL;"),
 ("allow bit ignored", "return r && fw_row_compiled(r) && (r->allow & what) != 0;", "return r && fw_row_compiled(r) && (what || (r->allow & what));"),
 ("compiled not required by fw_allows", "return r && fw_row_compiled(r) && (r->allow & what) != 0;", "return r && (r->allow & what) != 0;"),
 ("mods ignore compiled", "unsigned fw_row_mods(const fw_row_t *r) { return fw_row_compiled(r) ? r->allow : 0; }", "unsigned fw_row_mods(const fw_row_t *r) { return r ? r->allow : 0; }"),
 ("CRC not checked", "if (get32(in + n - 4) != fw_crc32(in, (size_t)n - 4))\n\t\treturn -4;", ""),
 ("CRC over all but the last byte", "put32(p, fw_crc32(out, (size_t)(p - out)))", "put32(p, fw_crc32(out, (size_t)(p - out) - 1))"),
 ("version not checked", "if (get32(in + 8) != FW_ROW_FORMAT)\n\t\treturn -3;", ""),
 ("magic not checked", "if (memcmp(in, FW_ROW_MAGIC, 8))\n\t\treturn -2;", ""),
 ("length not checked", "if (g > FW_GUARD_MAX || n != (int)(p - in) + 4 + (int)g * 8 + 4)", "if (g > FW_GUARD_MAX)"),
 ("guards not written", "p = put32(p, r->guard[i][0]); p = put32(p, r->guard[i][1]);", "p = put32(p, r->guard[i][0]); p = put32(p, 0);"),
]
bad = 0
for name, a, b in M:
    if core.count(a) != 1: print("BROKEN (pattern x%d) | %s" % (core.count(a), name)); bad += 1; continue
    d = os.path.join(T, "s"); shutil.rmtree(d, ignore_errors=True); shutil.copytree(SRC, d)
    open(os.path.join(d, "fwrow_core.c"), "w", newline="").write(core.replace(a, b))
    p = subprocess.run(["bash", os.path.join(H, "fwrow_test.sh"), d], capture_output=True, text=True)
    out = p.stdout + p.stderr
    if p.returncode == 1 and "FAIL" in out: print("killed | %s | %s" % (name, [l for l in out.splitlines() if l.startswith("FAIL")][0][:90]))
    elif p.returncode == 3 or "BROKEN" in out or "error" in out: print("BROKEN BUILD | %s | %s" % (name, out[-200:])); bad += 1
    else: print("SURVIVED | %s" % name); bad += 1
print("fwrow_mut: %d mutants, %d not killed" % (len(M), bad)); sys.exit(bad != 0)
PY
