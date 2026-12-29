"""0.99: one planted mistake at a time in a copy of src/exfcopy_core.c, host/exfcopy_test.sh on each (the rules only:
EXFC_UNIT_ONLY=1). WSL: python3 host/exfcopy_mutants.py
Killed = the suite's own FAIL (exit 1); BROKEN (exit 2, it did not build) is never a kill. The unchanged copy must pass."""
import os, subprocess, sys
H = os.path.dirname(os.path.abspath(__file__)); S = os.path.join(H, "..", "src", "exfcopy_core.c"); W = "/tmp/exfcopy_mut"
T = "\t"
M = [
 ("the image gets its name first", "i = k < s->n ? k : 0;", "i = k - 1;"),
 ("a failed copy leaves its .part files", "if (s->f[i].made == 1 && !dst_path(p, sizeof p, dst_dir, s->f[i].name, \".part\"))", "if (0)"),
 ("a failed copy leaves the files already renamed", "else if (s->f[i].made == 2 && !dst_path(p, sizeof p, dst_dir, s->f[i].name, \"\"))", "else if (0)"),
 ("nothing is taken away after a failure", "say(io, \"stopped at \", bad, r);\n\t\tundo(io, s, dst_dir);", "say(io, \"stopped at \", bad, r);\n\t\tif (0)\n\t\t\tundo(io, s, dst_dir);"),
 ("a side file that was there is written over", "if (i > 0 && io->dst_exists(io->ctx, p))", "if (0)"),
 ("an image that is there is copied again", "if (exfc_there(io, s, dst_dir))\n\t{", "if (0)\n\t{"),
 ("a changed size goes unnoticed", "if (!r && size != s->f[i].size)", "if (0)"),
 ("Circle does nothing", "if (io->tick && io->tick(io->ctx, s->f[i].name, *done, s->total))", "if (io->tick && io->tick(io->ctx, s->f[i].name, *done, s->total) && 0)"),
 ("a read error goes unnoticed", "if (io->src_read(io->ctx, off, buf, n) != 0)\n\t\t\t\tr = EXFC_E_READ;", "if (io->src_read(io->ctx, off, buf, n) != 0 && 0)\n\t\t\t\tr = EXFC_E_READ;"),
 ("a write error goes unnoticed", "else if (io->dst_write(io->ctx, buf, n) != 0)", "else if (io->dst_write(io->ctx, buf, n) != 0 && 0)"),
 ("a close error goes unnoticed", "if (io->dst_close(io->ctx) != 0 && !r)", "if (io->dst_close(io->ctx) != 0 && 0)"),
 ("a rename error goes unnoticed", "if (io->dst_rename(io->ctx, part, p) != 0)", "if (io->dst_rename(io->ctx, part, p) != 0 && 0)"),
 ("a file that cannot be made goes unnoticed", "if (!r && io->dst_create(io->ctx, part) != 0)", "if (!r && io->dst_create(io->ctx, part) != 0 && 0)"),
 ("a file that no longer opens goes unnoticed", "r = open_src(io, s, s->f[i].name, &size);\n\t\tif (!r && size", "r = open_src(io, s, s->f[i].name, &size);\n\t\tr = 0;\n\t\tif (!r && size"),
 ("FILE in capitals only", "if (e - i > 5 && fold((unsigned char)text[i]) == 'F'", "if (e - i > 5 && text[i] == 'F'"),
 ("FILE anywhere after spaces or not", "while (i < e && (text[i] == ' ' || text[i] == '\\t'))\n\t\t\ti++;\n\t\tif (e - i > 5", "while (i < e && text[i] != 'F')\n\t\t\ti++;\n\t\tif (e - i > 5"),
 ("a cue name with '/' taken", "return nm[0] && !strchr(nm, '/') && ", "return nm[0] && "),
 ("a cue name with a backslash taken", " && !strchr(nm, '\\\\') && ", " && "),
 ("a cue name with '..' taken", " && !strstr(nm, \"..\");", ";"),
 ("an empty cue name taken", "return nm[0] && !strchr", "return !strchr"),
 ("a cue name listed twice", "if (k == n && n < max)", "if (n < max)"),
 ("more cue names than there is room for", "if (k == n && n < max)", "if (k == n && (n < max || max))"),
 ("a cut cue name taken", "if (cut || !name_ok(nm))", "if ((cut && 0) || !name_ok(nm))"),
 ("the PSP picture is not taken", "if (plat == EXFC_PSP)", "if (0)"),
 ("the .cue is not read for tracks", "if (r == 1)\n\t\t{\n\t\t\tsize = s->f[s->n - 1].size;", "if (0)\n\t\t{\n\t\t\tsize = s->f[s->n - 1].size;"),
 ("the .cue itself is not taken", "r = add(io, s, other);\n\t\tif (r < 0)\n\t\t\treturn r;\n\t\tif (r == 1)", "r = add(io, s, other);\n\t\tif (r < 0)\n\t\t\treturn r;\n\t\tif (r == 1)\n\t\t\ts->n--, s->total -= s->f[s->n].size;\n\t\tif (r == 1)"),
 ("a missing track stops the copy", "if (!s->n_missing)\n\t\t\t\t\t\tstrcpy(s->missing, names[i]);", "return EXFC_E_OPEN;"),
 ("a missing track is not counted", "s->n_missing++;", ";"),
 ("the image named in its .cue is taken twice", "if (have)\n\t\t\t\t\tcontinue;", "if (0)\n\t\t\t\t\tcontinue;"),
 ("a game in another platform's folder is taken", "if (!same_name(s->dir + 1, sub))\n\t\treturn EXFC_E_PATH;", "if (0)\n\t\treturn EXFC_E_PATH;"),
 ("an empty image is taken", "if (io->src_open(io->ctx, rel, size) != 0 || !*size)", "if (io->src_open(io->ctx, rel, size) != 0)"),
 ("names compared by case", "return c >= 'a' && c <= 'z' ? c - 32 : c;", "return c;"),
 ("too many files: a part of the game is taken", "if (s->n >= EXFC_MAX)\n\t\treturn EXFC_E_MANY;", "if (s->n >= EXFC_MAX)\n\t\treturn 0;"),
 ("a huge .cue is read", "if (size > EXFC_CUE_MAX)", "if (size > EXFC_CUE_MAX + 4096)"),
 ("a kept side file is not counted as done", "*done += s->f[i].size;\n\t\t\tcontinue;", "continue;"),
 ("the total is not summed", "s->total += size;", ";"),
 ("the largest file is the smallest", "if (size > s->biggest)", "if (size < s->biggest || !s->biggest)"),
 ("a path too long is found after files are made", "return EXFC_E_PATH;\t/* before anything is made */", "break;"),
 ("the last piece is read past the end", "uint32_t n = size - off < buf_n ? (uint32_t)(size - off) : buf_n;", "uint32_t n = buf_n;"),
 ("the count runs ahead", "*done += n;", "*done += buf_n;"),
 ("the target's folder is the path's spelling", "strcpy(s->sub, sub);", "strcpy(s->sub, s->dir + 1);"),
 ("no device in the path accepted", "if (!a || a == gpath + 1)", "if (!a)"),
 ("an empty folder name accepted", "if (!b || b == a + 1 || !b[1] || strchr(b + 1, '/'))", "if (!b || !b[1] || strchr(b + 1, '/'))"),
 ("'..' as a name accepted", "if (!gpath || gpath[0] != '/' || strstr(gpath, \"..\"))", "if (!gpath || gpath[0] != '/')"),
 ("the .cue of another name is read", "with_ext(other, sizeof other, name, \".cue\")", "with_ext(other, sizeof other, \"Other.bin\", \".cue\")"),
 ("a .part written over leaves no log line", "if (!r && io->dst_exists(io->ctx, part))\n\t\t\tsay(io,", "if (0)\n\t\t\tsay(io,"),
 ("a log line for every file, a .part there or not", "if (!r && io->dst_exists(io->ctx, part))\n\t\t\tsay(io,", "if (!r)\n\t\t\tsay(io,"),
 ("sweep deletes nothing", "io->dst_unlink(io->ctx, part);\n\t\tif (io->dst_exists(io->ctx, part))", "if (io->dst_exists(io->ctx, part))"),
 ("sweep deletes the game's whole files", "if (dst_path(part, sizeof part, dst_dir, s->f[i].name, \".part\") || !io->dst_exists(io->ctx, part))", "if (dst_path(part, sizeof part, dst_dir, s->f[i].name, \"\") || !io->dst_exists(io->ctx, part))"),
 ("sweep stops after the image", "\t\tsay(io, \"a .part left by a copy that was cut off, taken away: \", s->f[i].name, 0);\n\t\tn++;", "\t\tsay(io, \"a .part left by a copy that was cut off, taken away: \", s->f[i].name, 0);\n\t\tn++;\n\t\tbreak;"),
 ("sweep counts nothing", "s->f[i].name, 0);\n\t\tn++;\n\t}\n\treturn n;", "s->f[i].name, 0);\n\t}\n\treturn n;"),
 ("sweep says nothing", "\t\tsay(io, \"a .part left by a copy that was cut off, taken away: \", s->f[i].name, 0);\n\t\tn++;", "\t\tn++;"),
 ("sweep calls a file it could not delete taken away", "\t\tif (io->dst_exists(io->ctx, part))\n\t\t{\n\t\t\t/* the log says", "\t\tif (0)\n\t\t{\n\t\t\t/* the log says"),
 ("sweep says nothing of a file it could not delete", "\t\t\tsay(io, \"a .part left by a copy that was cut off is still there, it could not be deleted: \", s->f[i].name, 0);\n", ""),
 ("an unknown platform has a folder", "plat == EXFC_PS3 ? \"PS3ISO\" : NULL;", "\"PS3ISO\";"),
]
os.makedirs(W, exist_ok=True)
src = open(S, encoding="utf-8").read()
def run(core):
    e = dict(os.environ, EXFC=core, EXFC_UNIT_ONLY="1", EXFC_W=W + "/w")
    return subprocess.run(["bash", H + "/exfcopy_test.sh"], capture_output=True, text=True, env=e)
b = run(S)
if b.returncode:
    sys.exit("BASELINE does not pass: " + b.stdout[-600:])
print("unchanged copy: PASS (" + b.stdout.strip().splitlines()[0] + ")")
killed = 0; lived = []; broken = []; unplanted = []
for name, old, new in M:
    if src.count(old) != 1:
        unplanted.append((name, src.count(old))); continue
    m = os.path.join(W, "exfcopy_core.c")
    open(m, "w", encoding="utf-8").write(src.replace(old, new))
    r = run(m)
    if r.returncode == 1:
        killed += 1
        first = [l for l in r.stdout.splitlines() if l.startswith("FAIL")][:1]
        print("caught    %-48s %s" % (name, first[0][:90] if first else ""))
    elif r.returncode == 2:
        broken.append(name); print("BROKEN    " + name + ": " + r.stdout.strip()[-200:])
    else:
        lived.append(name); print("NOT CAUGHT " + name)
print("RESULT: %d planted, %d caught, %d not caught, %d did not build, %d not planted" % (len(M) - len(unplanted), killed, len(lived), len(broken), len(unplanted)))
for n, c in unplanted:
    print("  not planted (text found %d times): %s" % (c, n))
sys.exit(0 if not lived and not broken and not unplanted else 1)
