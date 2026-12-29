"""Prism's face over the XMB at start-up (12-04): planted bugs in src/xmb_face.c / xmb_face.h, each run against
host/xmb_test.sh. The same rules as ne_mutants.py: the clean baseline first, and abort unless it passes; a KILL counts only
on the test's own FAIL (exit 1); a build or run that breaks (exit 3, a crash, anything else) is BROKEN, never a kill.
usage: python xmb_mutants.py [ID ...]"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(os.path.dirname(HERE), "src")
WSL_HOST = "/path/to/PS3 software/lr/app/host"

# (id, file, old, new, why). Each old must occur exactly once; old may be a list of (old, new) pairs (new is then None).
MUTANTS = [
    ("X1", "xmb_face.c", '\t"abort if L1\\r\\n"\n', "", "wrong block text: the L1 test dropped"),
    ("X2", "xmb_face.c", '"md " XMB_MARKER "/\\r\\n"', '"md " XMB_MARKER "\\r\\n"', "wrong block text: md without its '/' (makes no marker)"),
    ("X3", "xmb_face.c", "\tc = xmb_text_cut(in, n, out, max, &had);\n", "\tc = xmb_text_cut(in, n, out, max, &had);\n\tc = 0;\n",
     "the user's other lines dropped on On"),
    ("X4", "xmb_face.c", "\t\ti = e;\n\t\t(*had)++;", "\t\ti = n;\n\t\t(*had)++;", "the user's lines AFTER our block dropped"),
    # 12-04 (Bananafuzzbuddy): webMAN missing = a block; an untested vsh.self = a warning (On after a yes)
    ("X5", "xmb_face.c", "\tif (gate == XG_WEBMAN)\n", "\tif (0)\n", "the webMAN block skipped on On"),
    ("X6", "xmb_face.c", "\tr = xmb_off(o, msg, n);\n\tif (!v->on && !r)",
     "\tif (v->gate != XG_OK)\n\t{\n\t\tsnprintf(msg, n, \"%s\", xmb_gate_why(v->gate));\n\t\treturn -1;\n\t}\n\tr = xmb_off(o, msg, n);\n\tif (!v->on && !r)",
     "Off blocked by the gate"),
    ("X23", "xmb_face.c", "\tif (gate == XG_VSH && !confirmed)\n", "\tif (0)\n", "an untested VSH turned on without the yes to the warning"),
    ("X24", "xmb_face.c", "\tif (gate == XG_VSH && !confirmed)\n", "\tif (gate == XG_VSH)\n", "an untested VSH refused even after the yes (the old block)"),
    ("X25", "xmb_face.c", "\tif (!v->on && v->gate != XG_WEBMAN)\n\t\treturn XMB_ASK;",
     "\tif (!v->on && v->gate != XG_WEBMAN)\n\t\treturn xmb_on(o, v->gate, 1, msg, n);", "the row turns it on without asking"),
    ("X26", "xmb_face.c", "\treturn o->exists(XMB_MARKER) ? 2 : 1;", "\treturn 1;",
     "the marker of a start that hung ignored: shown on, and the row takes it OFF instead of loading it again"),
    ("X27", "xmb_face.h", "#define XMB_L1_LINE\t\"Hold L1 while signing in to keep the face off for that start.\"",
     "#define XMB_L1_LINE\t\"Hold L1 at sign-in to skip it.\"", "the L1 line not Bananafuzzbuddy's words"),
    ("X7", "xmb_face.c", "\t\to->unlink(XMB_FONT);\n", "\t\t;\n", "Off leaves the font file behind"),
    ("X8", "xmb_face.c", "\t\tany = 1;\n\t\to->rmdir(XMB_MARKER);", "\t\tany = 1;\n\t\t;", "Off leaves the marker folder behind"),
    # (12-04: each file is read back twice, beside its place and in it; skipping ONE of the two survived (the other catches
    # a single fault), so "read-back skipped" plants both)
    ("X9", "xmb_face.c", [("\tif (!verify(o, tmp, n, sha))", "\tif (0)"), ("\tif (!verify(o, path, n, sha))\n\t{\n\t\to->unlink(path);",
                                                                         "\tif (0)\n\t{\n\t\to->unlink(path);")], None,
     "the plugin files' read-back skipped (both)"),
    ("X10", "xmb_face.c", [("\tif (!same(o, XMB_SCRIPT_NEW, t, n))", "\tif (0)"), ("\tif (!same(o, XMB_SCRIPT, t, n))", "\tif (0)")], None,
     "autoexec.bat's read-back skipped (both)"),
    ("X11", "xmb_face.c", "\tif (!sized)\n", "\tif (0)\n", "the size check skipped (vsh.self hashed whatever its size)"),
    ("X12", "xmb_face.c", "\tif (!webman_there(o))\n", "\tif (0)\n", "the webMAN MOD check skipped"),
    ("X13", "xmb_face.c", "\t\t\t\tlf = 1;", "\t\t\t\tlf = 0;", "an LF file's last line gets a CRLF"),
    ("X14", "xmb_face.c", "\t\tif (had_old)\n\t\t\to->rename(XMB_SCRIPT_OLD, XMB_SCRIPT);\n\t\to->unlink(XMB_SCRIPT_NEW);\n\t\treturn -4;",
     "\t\to->unlink(XMB_SCRIPT_NEW);\n\t\treturn -4;", "a failed rename does not put the old autoexec.bat back"),
    ("X15", "xmb_face.c", "\t\t\tif (blank(out, tn))", "\t\t\tif (0)", "Off leaves an empty autoexec.bat behind (ours only)"),
    ("X16", "xmb_face.h", "#define XMB_FACE_DEFAULT_ON\t0", "#define XMB_FACE_DEFAULT_ON\t1", "the default flipped to On"),
    ("X17", "xmb_face.c", "\tint r = xmb_on(o, v->gate, 1, msg, n);", "\tint r = xmb_on(o, xmb_gate(o), 1, msg, n);",
     "vsh.self hashed at every press, not once per visit"),
    ("X18", "xmb_face.c", "\t\tb = line_at(in, n, i, XMB_BEGIN);",
     "\t\tb = line_at(in, n, i, XMB_BEGIN \": Prism's face over the XMB, loaded EARLY\");",
     "only the EARLY form recognised: step5's old (wait user) block never removed"),
    ("X19", "xmb_face.c", "\tif (*n != size || strcmp(hex, sha))", "\tif (0)", "the shipped files' pins not checked"),
    ("X20", "xmb_face.c", "\t\to->rmdir(XMB_MARKER);\n\t\tif (o->exists(XMB_MARKER))", "\t\tif (o->exists(XMB_MARKER))",
     "On leaves a stale marker (the face would never load)"),
    ("X21", "xmb_face.c", "\thad_old = o->exists(XMB_SCRIPT);\n\tif (had_old && o->read(XMB_SCRIPT, &old, &on) != 0)",
     "\thad_old = o->read(XMB_SCRIPT, &old, &on) == 0;\n\tif (0)", "an unreadable autoexec.bat taken as missing (replaced by our block)"),
    ("X22", "xmb_face.c", "\tif (had_old)\n\t\to->unlink(XMB_SCRIPT_OLD);\n\treturn 0;", "\treturn 0;",
     "the old autoexec.bat left aside after a swap"),
    # 12-08 (Bananafuzzbuddy): the two face settings, a flag file each (present = off)
    ("F1", "xmb_face.c", "\treturn r == XMB_MISSING ? 1 : r == 0 ? 0 : -1;", "\treturn r == XMB_MISSING ? 1 : 0;",
     "a failed stat read as a setting (off)"),
    ("F2", "xmb_face.c", "int xmb_combo_on(const xmb_ops_t *o) { return flag_on(o, XMB_NO_COMBO); }",
     "int xmb_combo_on(const xmb_ops_t *o) { return flag_on(o, XMB_NO_AUTO); }", "L1 + R1 reads the other setting's file"),
    ("F3", "xmb_face.c", "\treturn flag_on(o, path) == !on ? 0 : -1;", "\treturn 0;", "a toggle that did not reach the disk reported as done"),
    ("F4", "xmb_face.c", "\tif ((on ? o->write(path, (const unsigned char *)\"\", 0) : o->unlink(path)) != 0)\n\t\treturn -1;",
     "\to->write(path, (const unsigned char *)\"\", 0);", "a toggle can only turn a setting off"),
    ("F5", "xmb_face.c", "\t\tif (on < 0 || o->unlink(flags[i]) != 0 || flag_on(o, flags[i]) != 1)\n\t\t\tflag_error = 1;",
     "\t\tif (on < 0)\n\t\t\tflag_error = 1;", "Off leaves the settings' files behind"),
    ("F6", "xmb_face.c", "\tif (!r && flag_error)\n\t\tr = -10;", "", "Off's flag failure not reported"),
    # 0.98 (NEXT_UPDATE_LIST 10): xmb_fw_check, the face left on by other system software
    ("W1", "xmb_face.c", "\tif (known || !xmb_state(o))\n\t\treturn 0;", "\tif (known || !xmb_state(o) || n > 0)\n\t\treturn 0;", "the start-up check never acts"),
    ("W2", "xmb_face.c", "\tif (known || !xmb_state(o))\n\t\treturn 0;", "\tif ((known && n == 0) || !xmb_state(o))\n\t\treturn 0;", "a known system software's face is taken out too"),
    ("W3", "xmb_face.c", "\tif (kept)\n\t\treturn 0;", "\tif (kept && n == 0)\n\t\treturn 0;", "the yes given on this vsh.self is ignored"),
    ("W4", "xmb_face.c", 'kept = dn == (unsigned long long)tl && !memcmp(d, t, (size_t)tl) && strcmp(t, "0\\n") != 0;', "kept = dn > 0 && tl > 0;", "any answer file keeps the face on (size not compared)"),
    ("W5", "xmb_face.c", ' && strcmp(t, "0\\n") != 0;', ";", "an answer for size 0 (vsh.self unreadable) keeps the face on"),
    ("W6", "xmb_face.c", "\tr = xmb_off(o, m, (int)sizeof m);\n\tlogf_(o, \"fw check: off\", r);", "\tr = 0;\n\tm[0] = 0;\n\tlogf_(o, \"fw check: off\", r);", "says it turned the face off without doing it"),
    ("W7", "xmb_face.c", "\tif (gate == XG_VSH)\n\t{\n\t\tchar t[32];", "\tif (gate == XG_VSH && n == 0)\n\t{\n\t\tchar t[32];", "the yes to the warning is not kept"),
    ("W8", "xmb_face.c", "\n\t\t    || !same(o, XMB_UNTESTED, (const unsigned char *)t, (unsigned long long)tl))", ")", "the kept answer is not read back"),
    ("W9", "xmb_face.c", "\tif (o->exists(XMB_UNTESTED))\t/* 0.98: a yes to the warning ends with the face */\n\t\to->unlink(XMB_UNTESTED);\n", "", "Off leaves the kept answer behind"),
    ("W10", "xmb_face.h", "the system software is not the one it was turned on for. SETTINGS turns it on again.", "wrong system software.", "the start-up line not the agreed words"),
    ("W11", "xmb_face.c", "\telse if (o->exists(XMB_UNTESTED))\n\t\to->unlink(XMB_UNTESTED);\n", "", "On on tested system software leaves an old answer"),
    ("W12", "xmb_face.c", "kept = dn == (unsigned long long)tl && !memcmp(d, t, (size_t)tl)", "kept = dn >= 1 && !memcmp(d, t, 1)", "only the first digit of the size is compared"),
]


def run_tests(src):
    """-> (verdict, tail): PASS / FAIL / BROKEN from xmb_test.sh on the tree src"""
    if os.name == "nt":
        wsrc = "/mnt/" + src[0].lower() + src[2:].replace("\\", "/")
        cmd = ["wsl", "-d", "PSBBN", "--", "nice", "-n", "19", "bash", WSL_HOST + "/xmb_test.sh", wsrc]
    else:
        cmd = ["bash", os.path.join(HERE, "xmb_test.sh"), src]
    r = subprocess.run(cmd, capture_output=True, text=True,
                       env=dict(os.environ, MSYS_NO_PATHCONV="1"))
    lines = r.stdout.splitlines()
    if not lines or lines[-1] != "xmb_test exit %d" % r.returncode:
        return "BROKEN", (r.stdout + r.stderr)[-300:]
    if r.returncode == 1 and any(line.startswith("FAIL ") for line in lines):
        return "FAIL", "".join(l + "\n" for l in r.stdout.splitlines() if l.startswith("FAIL"))[:300]
    if r.returncode == 0:
        return "PASS", ""
    return "BROKEN", (r.stdout + r.stderr)[-300:]


def tree():
    d = tempfile.mkdtemp(prefix="xmb_mut_", dir=HERE if os.name == "nt" else "/tmp")
    dest = os.path.join(d, "src")
    os.mkdir(dest)
    for name in ("xmb_face.c", "xmb_face.h", "xmb_pins.h", "sha256.c", "sha256.h"):
        shutil.copyfile(os.path.join(SRC, name), os.path.join(dest, name))
    return d


def main(ids):
    d = tree()
    v, tail = run_tests(os.path.join(d, "src"))
    shutil.rmtree(d)
    print("baseline: %s" % v, flush=True)
    if v != "PASS":
        print(tail)
        sys.exit("ABORT: the clean tree does not pass")
    res = {}
    for mid, f, old, new, why in MUTANTS:
        if ids and mid not in ids:
            continue
        d = tree()
        p = os.path.join(d, "src", f)
        s = open(p, encoding="latin1").read()
        pairs = old if isinstance(old, list) else [(old, new)]
        n = [s.count(a) for a, _ in pairs]
        if n != [1] * len(pairs):
            print("%s  BROKEN  a pattern does not occur exactly once in %s: %s" % (mid, f, n), flush=True)
            res[mid] = "BROKEN"
            shutil.rmtree(d)
            continue
        for a, b in pairs:
            s = s.replace(a, b)
        open(p, "w", encoding="latin1", newline="").write(s)
        v, tail = run_tests(os.path.join(d, "src"))
        shutil.rmtree(d)
        res[mid] = "KILLED" if v == "FAIL" else "SURVIVED" if v == "PASS" else "BROKEN"
        print("%s  %-8s %s\n      %s" % (mid, res[mid], why, tail.strip().split("\n")[0][:200] if tail.strip() else ""), flush=True)
    k = sum(1 for v in res.values() if v == "KILLED")
    print("%d/%d killed; %s" % (k, len(res), {m: v for m, v in res.items() if v != "KILLED"}))
    return 0 if k == len(res) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
