"""12-17: the REAL src/vmcxmb.c and check.c read_fw: vmcreg is asked for on 4.93 only; a firmware that cannot be read is not 4.93.
   wsl -d PSBBN -- python3 host/vmcreg_fw_test.py"""
import os, re, subprocess, sys, tempfile
H = os.path.dirname(os.path.abspath(__file__)); rd = lambda f: open(os.path.join(H, "../src", f), encoding="utf-8").read()
V, C = rd("vmcxmb.c"), rd("check.c"); FW = re.search(r"^#define FW_VSH_MODULES\s+(\d+)", rd("check.h"), re.M).group(1)
R = re.search(r"^static void read_fw\(void\)\n\{.*?^\}\n", C, re.S | re.M).group(0)
M = r"""#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef long long s64; typedef unsigned long long u64;
#define FW_VSH_MODULES %s
static struct { int fw_num; char fw[16]; } chk; static char D[300]; static int wm, sc;
static FILE *o(const char *p, const char *m){ char b[400]; snprintf(b, sizeof b, "%%s/%%s", D, strrchr(p, '/') + 1); return fopen(b, m); }
#define fopen o
#define lv2syscall3(a,b,c,d) sc++
#define return_to_user_prog(t) return 0
#define VERSION_TXT "/v/version.txt"
static int wm_get(const char *u, char *r, int n){ (void)r;(void)n; if (strstr(u, "/loadprx.ps3?prx=") && strstr(u, "vmcreg.sprx")) wm++; return 200; }
%s
%s
int main(int c, char **v){ (void)c; snprintf(D, sizeof D, "%%s", v[1]); read_fw(); int a = vmc_xmb_note("A.VM2"), b = vmc_xmb_note("B.VM2"); printf("%%d %%d %%d %%d %%d", chk.fw_num, a, b, wm, sc); return 0; }
"""
def run(v, r, quiet=False):
    n = bad = 0
    with tempfile.TemporaryDirectory() as d:
        c = os.path.join(d, "t.c"); open(c, "w").write(M % (FW, re.sub(r'^#include .*\n', "", v, flags=re.M), r)); x = c[:-2]
        subprocess.run(["gcc", "-O1", "-Wall", "-Wno-format-truncation", "-Wno-unused-value", "-fsanitize=address,undefined", "-o", x, c], check=True, capture_output=True)
        for name, t, num in [("4.93", b"release:04.9300:\nbuild:1\ntarget:0001:CEX-ww\n", 493), ("4.88", b"release:04.8800:\ntarget:0001:CEX-ww\n", 488), ("4.92", b"release:04.9200:\n", 492), ("4.94", b"release:04.9400:\n", 494),
                             ("no file", None, 0), ("empty", b"", 0), ("cut short", b"release:04.9", 0), ("no release line", b"build:04.9300\n", 0), ("not a number", b"release:??.????:\n", None)]:
            for f in ("version.txt", "prism_vmcreg.txt"):
                if os.path.exists(os.path.join(d, f)): os.remove(os.path.join(d, f))
            if t is not None: open(os.path.join(d, "version.txt"), "wb").write(t)
            p = subprocess.run([x, d], capture_output=True, text=True); g = p.stdout.split(); q = os.path.join(d, "prism_vmcreg.txt")
            q = open(q, "rb").read() if os.path.exists(q) else None
            ok = p.returncode == 0 and (num is None or g[0] == str(num)) and (g[1:], q) == ((["0", "0", "1", "1"], b"A.VM2\nB.VM2\n") if num == 493 else (["1", "1", "0", "0"], None))
            n += 1; bad += not ok
            if not ok and not quiet: print("FAIL", name, g, q, p.stderr[-300:])
    return n, bad
if "--mutants" in sys.argv:
    G = "if (chk.fw_num != FW_VSH_MODULES)"
    for m in ("if (0)", "if (chk.fw_num && chk.fw_num != FW_VSH_MODULES)", "if (chk.fw_num < 484)", "if (chk.fw_num < FW_VSH_MODULES)", "if (chk.fw_num > FW_VSH_MODULES || chk.fw_num < 492)", "if (1)"):
        assert V.count(G) == 1; print("killed" if run(V.replace(G, m), R, True)[1] else "SURVIVED", "|", m)
else:
    n, bad = run(V, R); print("vmcreg_fw_test: %d checks, %d failed" % (n, bad)); sys.exit(bad != 0)
