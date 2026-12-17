"""12-16: one planted mistake at a time in a copy of src/, host/usbcopy_test.sh on each. WSL: python3 host/usbcopy_mutants.py
Killed = the suite's own FAIL (exit 1) or a time-out; BROKEN (exit 2) is never a kill."""
import os, shutil, subprocess, sys
H = os.path.dirname(os.path.abspath(__file__)); S = os.path.join(H, "..", "src"); W = "/tmp/usbcopy_mut"
M = [("USB over 4 GB refused again", "rip.c", "return ps2_img && (i == 0 || (i >= 2 && i <= 9));", "return ps2_img && i == 0;"),
 ("any big file taken by USB", "rip.c", "return ps2_img && (i == 0 ||", "return (i == 0 ||"),
 (".0 named first", "rip.c", "for (i = p->split ? p->parts - 1 : -1; i >= (p->split ? 0 : -1) && !r; i--)", "for (i = p->split ? 0 : -1; i < (p->split ? p->parts : 0) && !r; i++)"),
 ("a stopped copy stays", "rip.c", "	if (!keep)\n	{\n		for (i = -1; i < RC_PARTS_MAX; i++)\n", "	if (!keep)\n	{\n		for (i = -1; i < 1; i++)\n"),
 ("old parts stay", "rip.c", "	for (i = -1; i < RC_PARTS_MAX; i++)\n	{\n		pk_path(a, sizeof a, i, 0);", "	for (i = -1; i < 2; i++)\n	{\n		pk_path(a, sizeof a, i, 0);"),
 ("hard disk copy in parts", "rip.c", "rc_parts_begin(&p, size, RC_PART_MAX, whole_max)", "rc_parts_begin(&p, size, RC_PART_MAX, RC_WHOLE_MAX)"),
 ("read back stops at part 0", "rip.c", "if (ps2p_open(&fa, src) != 0 || fa.size != size)\n		r = -1;", "if (ps2p_open(&fa, src) != 0)\n		r = -1;\n	size = fa.part[0];"),
 ("listed by .iso.0", "ps2parts.c", "	out[l - 2] = 0;\n", "	out[l - 2] = '.'; out[l - 1] = '0'; out[l] = 0;\n"),
 ("split not listed", "ps2parts.c", 'if (strcmp(e, ".iso.0") && strcmp(e, ".bin.0"))', "if (1)"),
 ("size of .0 only", "ps2parts.c", "		f->size += st.st_size;", "		f->size = f->part[0];"),
 ("a gap accepted", "ps2parts.c", "	if (sysFsStat(p, &st) == 0)\n		return -2;", "	if (0)\n		return -2;"),
 ("17 parts accepted as 16", "ps2parts.c", "if (k == PS2P_MAX || ", "if (k == PS2P_MAX) break; if ("),
 ("an odd part accepted", "ps2parts.c", " || (k && f->part[k - 1] % 2048)", ""),
 ("seek forgotten", "ps2parts.c", "if (f->pos != in)", "if (0)"),
 ("hidden names listed", "ps2parts.c", "l < 7 || name[0] == '.' ||", "l < 7 ||"),
 ("whole and parts listed twice", "games.c", "split != (parts > 0) || ", ""),
 ("hard disk parts listed", "games.c", "split = where >= 3 && ps2p_first", "split = ps2p_first"),
 ("delete .0 only", "manage.c", "for (i = 63; i >= 0; i--)", "for (i = 0; i >= 0; i--)"),
 ("delete stops at 2", "manage.c", "for (i = 63; i >= 0; i--)", "for (i = 1; i >= 0; i--)"),
 ("delete .0 first", "manage.c", 'snprintf(p, sizeof p, "%s.%d", g->path, i);\n				add_file(p);', 'snprintf(p, sizeof p, "%s.%d", g->path, 63 - i);\n				add_file(p);'),
 ("Circle between parts", "manage.c", "if (stop_asked() && i + 1 >= del_split)", "if (stop_asked())"),
 ("goes on after a failed part", "manage.c", "				if (i < del_split)\n					break;", "				if (0)\n					break;"),
 ("copy back part by part", "manage.c", "	if (del_split)\n		snprintf(out[k++]", "	del_split = 0;\n	if (del_split)\n		snprintf(out[k++]")]
def run(d): return subprocess.run(["bash", H + "/usbcopy_test.sh", d], capture_output=True, text=True)
b = run(S)
if b.returncode: sys.exit("BASELINE: " + b.stdout[-400:])
bad = 0
for n, f, a, c in M:
    shutil.rmtree(W, ignore_errors=True); shutil.copytree(S, W); p = W + "/" + f; t = open(p, newline="").read()
    if t.count(a) != 1: print("BROKEN  ", n, t.count(a)); bad += 1; continue
    open(p, "w", newline="").write(t.replace(a, c)); r = run(W); L = [x for x in r.stdout.splitlines() if x.startswith("FAIL")]
    k = (r.returncode == 1 and L) or r.returncode == 124
    bad += not k; print("killed  " if k else "SURVIVED" if r.returncode == 0 else "BROKEN  ", n, "|", L[0][6:80] if L else r.returncode)
print("planted mistakes:", len(M), "not caught:", bad); sys.exit(bad != 0)
