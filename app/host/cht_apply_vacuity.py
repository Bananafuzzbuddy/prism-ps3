#!/usr/bin/env python3
"""Plants one mistake at a time in the apply path; the two suites must fail on each, with a FAIL line and a sound build."""
import os, shutil, subprocess, sys
H = os.path.dirname(os.path.abspath(__file__)); S = H + "/../src"; W = os.path.expanduser("~/prism_ca_mut")
P = [
 ("name differs", "cht_apply.c", "if ((int)strlen(cheat_val) != l1 ||", "if (0 && (int)strlen(cheat_val) != l1 &&"),
 ("name length", "cht_apply.c", "(int)strlen(cheat_val) != l1 || ", ""),
 ("no serial", "cht_apply.c", "!serial || !serial[0]", "0"),
 ("crc missing", "cht_apply.c", "!h.has_crc || ", ""),
 ("crc judged", "cht_apply.c", "!pn_file_matches(cheat_val, serial, h.crc)", "0"),
 (".cht match", "cht_apply.c", "!cht_is_for(cheat_val, src_text, src_len, serial)", "0 * cht_is_for(cheat_val, src_text, src_len, serial)"),
 ("serial end", "cht_apply.c", "(i >= n || !alnum_((unsigned char)s[i]))", "1"),
 ("wait needed", "cht_apply.c", "h.bad || (pnach && !h.waits)", "h.bad"),
 ("wait checked", "cht_apply.c", "h.bad || (pnach && !h.waits)", "pnach && !h.waits"),
 ("wait aligned", "cht_apply.c", "(a & 3) || ", ""),
 ("wait range", "cht_apply.c", "a >= 0x2000000u || ", ""),
 ("wait written", "cht_apply.c", "if (h.waits)\n", "if (0)\n"),
 ("line limit", "cht_apply.h", "CA_PAIRS\t1024", "CA_PAIRS\t4096"),
 ("folder in name", "cht_build.c", "strchr(name, '/') || ", ""),
 ("own first", "cht_build.c", "%s/my_patches/%s", "%s/nowhere/%s"),
 ("downloaded", "cht_build.c", "%s/patches/%s", "%s/nowhere/%s"),
 ("any netemu", "cht_build.c", "n > 0 && !ne_prism_exact()", "0"),
 ("any netemu, always said", "cht_build.c", "n > 0 && !ne_prism_exact()", "!ne_prism_exact()"),
 ("log bound", "cht_build.c", "> 65536", "> 65536000"),
 ("forget", "cht_build.c", "\tgs_console.unlink(p);", "\t(void)p;"),
 ("remove first", "cht_launch.c", "if (o->unlink(path))", "if (0)"),
]
dead = 0
for i, (name, fn, old, new) in enumerate(P):
    d = f"{W}/{i}"; shutil.rmtree(d, ignore_errors=True); shutil.copytree(S, d + "/src")
    p = f"{d}/src/{fn}"; t = open(p, newline="").read().replace("\r\n", "\n")
    if t.count(old) != 1:
        print("BAD PLANT", name, t.count(old)); continue
    open(p, "w", newline="").write(t.replace(old, new))
    out = ""
    for sh in ("cht_apply_test.sh", "cht_build_test.sh"):
        out += subprocess.run(["bash", f"{H}/{sh}"], env=dict(os.environ, CA_SRC=d + "/src", CB_WORK=d + "/w"), capture_output=True, text=True).stdout
    k = "BUILD-BROKEN" not in out and "\nFAIL " in "\n" + out
    dead += k; print("killed  " if k else "BROKEN BUILD" if "BUILD-BROKEN" in out else "SURVIVED", name)
print(f"{dead} of {len(P)} killed"); sys.exit(dead != len(P))
