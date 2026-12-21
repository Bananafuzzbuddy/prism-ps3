"""12-19 (was 12-17): the REAL src/vmcxmb.c, the real fw_mods line of src/check.c and the real src/fwrow_core.c table: vmcreg is asked for only when the
   console's vsh.self is a row whose addresses the modules have compiled in (rows 0 and 1) AND the row allows FW_VMCREG. The version number decides
   nothing (read_fw is still run: a 4.93 version.txt with the 4.93 D-PEX row, and a 4.88 version.txt with the E01 row, are cases).
   wsl -d PSBBN -- python3 host/vmcreg_fw_test.py [--mutants]"""
import os, re, subprocess, sys, tempfile
H = os.path.dirname(os.path.abspath(__file__)); SRCD = os.path.join(H, "../src"); rd = lambda f: open(os.path.join(SRCD, f), encoding="utf-8").read()
V, C = rd("vmcxmb.c"), rd("check.c")
R = re.search(r"^static void read_fw\(void\)\n\{.*?^\}\n", C, re.S | re.M).group(0)
MODS = re.search(r"^\tchk\.fw_mods = .*;$", C, re.M).group(0)   # the line check_console runs
M = r"""#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef long long s64; typedef unsigned long long u64;
#include "fwrow.h"
#include "fwrow_core.c"
static struct { int fw_num; int fw_mods; char fw[16]; } chk; static char D[300]; static int wm, sc, which = -1;
const fw_row_t *fw_row(void){ return which >= 0 ? fw_row_at(which) : NULL; }   /* the console half's answer: row number from argv, -1 = unknown */
static FILE *o(const char *p, const char *m){ char b[400]; snprintf(b, sizeof b, "%%s/%%s", D, strrchr(p, '/') + 1); return fopen(b, m); }
#define fopen o
#define lv2syscall3(a,b,c,d) sc++
#define return_to_user_prog(t) return 0
#define VERSION_TXT "/v/version.txt"
static int wm_get(const char *u, char *r, int n){ (void)r;(void)n; if (strstr(u, "/loadprx.ps3?prx=") && strstr(u, "vmcreg.sprx")) wm++; return 200; }
%s
%s
int main(int c, char **v){ (void)c; snprintf(D, sizeof D, "%%s", v[1]); which = atoi(v[2]); read_fw();
%s
 chk.fw_mods &= atoi(v[3]);   /* the test can take bits away: only FW_VMCREG may decide */
 int a = vmc_xmb_note("A.VM2"), b = vmc_xmb_note("B.VM2"); printf("%%d %%d %%d %%d %%d", chk.fw_num, a, b, wm, sc); return 0; }
"""
def run(v, r, mods, quiet=False):
    n = bad = 0
    with tempfile.TemporaryDirectory() as d:
        c = os.path.join(d, "t.c"); open(c, "w").write(M % (re.sub(r'^#include .*\n', "", v, flags=re.M), r, mods)); x = c[:-2]
        subprocess.run(["gcc", "-O1", "-Wall", "-Wno-format-truncation", "-Wno-unused-value", "-fsanitize=address,undefined", "-I", SRCD, "-o", x, c], check=True, capture_output=True, text=True)
        N = len(re.findall(r'^\t\{ "[0-9a-f]{64}"', rd("fw_rows.h"), re.M))
        for name, t, num in [("4.93", b"release:04.9300:\nbuild:1\ntarget:0001:CEX-ww\n", 493), ("4.88", b"release:04.8800:\ntarget:0001:CEX-ww\n", 488), ("4.94", b"release:04.9400:\n", 494),
                             ("no file", None, 0), ("cut short", b"release:04.9", 0)]:
            for row in range(-1, N):
                for mask, bit in ((15, 1), (4, 1), (11, 0), (0, 0)):
                    for f in ("version.txt", "prism_vmcreg.txt"):
                        if os.path.exists(os.path.join(d, f)): os.remove(os.path.join(d, f))
                    if t is not None: open(os.path.join(d, "version.txt"), "wb").write(t)
                    p = subprocess.run([x, d, str(row), str(mask)], capture_output=True, text=True); g = p.stdout.split(); q = os.path.join(d, "prism_vmcreg.txt")
                    q = open(q, "rb").read() if os.path.exists(q) else None
                    on = row in (0, 1) and bit    # rows 0 / 1 = 4.93 PEX / CEX (the E01's addresses); mask 11 takes FW_VMCREG (4) away
                    ok = p.returncode == 0 and g[0] == str(num) and (g[1:], q) == ((["0", "0", "1", "1"], b"A.VM2\nB.VM2\n") if on else (["1", "1", "0", "0"], None))
                    n += 1; bad += not ok
                    if not ok and not quiet: print("FAIL", name, "row", row, "mask", mask, g, q, p.stderr[-300:])
    return n, bad
if "--mutants" in sys.argv:
    G = "if (!(chk.fw_mods & FW_VMCREG))"; assert V.count(G) == 1
    res = []
    for m in ("if (0)", "if (1)", "if (!chk.fw_mods)", "if (!(chk.fw_mods & FW_BTFIX))", "if (chk.fw_num != 493)", "if (chk.fw_num != 493 || !(chk.fw_mods & FW_VMCREG))", "if (!(chk.fw_mods & FW_VMCREG) && chk.fw_num != 493)", "if ((chk.fw_mods & FW_VMCREG))"):
        res.append(("gate", m, run(V.replace(G, m), R, MODS, True)[1]))
    for m in ("chk.fw_mods = FW_ALL;", "chk.fw_mods = 0;", "chk.fw_mods = fw_row() ? fw_row()->allow : 0;", "chk.fw_mods = fw_row() ? FW_ALL : 0;", "chk.fw_mods = chk.fw_num == 493 ? FW_ALL : 0;"):
        res.append(("check.c line", m, run(V, R, "\t" + m, True)[1]))
    for k, m, b in res: print("killed" if b else "SURVIVED", "|", k, "|", m)
    print("vmcreg_fw_test mutants: %d, survived %d" % (len(res), sum(1 for r in res if not r[2]))); sys.exit(any(not r[2] for r in res))
else:
    assert MODS.strip() == "chk.fw_mods = (int)fw_row_mods(fw_row());", MODS
    n, bad = run(V, R, MODS); print("vmcreg_fw_test: %d checks, %d failed" % (n, bad)); sys.exit(bad != 0)
