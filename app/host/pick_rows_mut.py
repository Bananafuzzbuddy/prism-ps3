"""Planted mistakes in the pick screen's two address rows (src/patchpick.c under PRISM_FILE_FETCH); each must make pick_rows_test fail.
wsl: python3 host/pick_rows_mut.py"""
import os, shutil, subprocess, sys
H = os.path.dirname(os.path.abspath(__file__)); S = H + "/../src"; W = os.path.expanduser("~/prism_app_host/pr_mut")
F = "patchpick.c"
M = [
 ("a patch row for a game on a server", "ask_p = g->where != WHERE_NET && files_can_search(FS_PATCH) ? n : -1;", "ask_p = files_can_search(FS_PATCH) ? n : -1;"),
 ("the patch row without an address", "ask_p = g->where != WHERE_NET && files_can_search(FS_PATCH) ? n : -1;", "ask_p = g->where != WHERE_NET ? n : -1;"),
 ("the cheat row without an address", "ask_c = files_can_search(FS_CHEAT) ? n : -1;", "ask_c = n;"),
 ("the cheat row never there", "ask_c = files_can_search(FS_CHEAT) ? n : -1;", "ask_c = -1;"),
 ("the cheat row asks for a patch file", "files_search(g, sel == ask_p ? FS_PATCH : FS_CHEAT);", "files_search(g, FS_PATCH);"),
 ("the patch row asks for a cheat file", "files_search(g, sel == ask_p ? FS_PATCH : FS_CHEAT);", "files_search(g, FS_CHEAT);"),
 ("a press on a row does nothing", "\t\telse if (sel == ask_p || sel == ask_c)\n\t\t\tfiles_search(g, sel == ask_p ? FS_PATCH : FS_CHEAT);\n", ""),
 ("a press on the patch row does nothing", "else if (sel == ask_p || sel == ask_c)", "else if (sel == ask_c)"),
 ("a press on a row opens a file's entries", "if (sel - (off >= 0) < sc.n)\n\t\t\tentries(g, &sc.o[sel - (off >= 0)]);\n#ifdef PRISM_FILE_FETCH", "if (sel - (off >= 0) <= sc.n)\n\t\t\tentries(g, &sc.o[sel - (off >= 0)]);\n#ifdef PRISM_FILE_FETCH"),
 ("a press on a file asks the address", "if (sel - (off >= 0) < sc.n)\n\t\t\tentries(g, &sc.o[sel - (off >= 0)]);\n#ifdef PRISM_FILE_FETCH", "if (0)\n\t\t\tentries(g, &sc.o[sel - (off >= 0)]);\n#ifdef PRISM_FILE_FETCH"),
 ("the patch row says Search though a file is there", 'files_has(g, FS_PATCH) ? "Fetch the patch file again"', '0 ? "Fetch the patch file again"'),
 ("the cheat row says Search though a file is there", 'files_has(g, FS_CHEAT) ? "Fetch the cheat file again"', '0 ? "Fetch the cheat file again"'),
 ("the patch row says again though no file is there", 'files_has(g, FS_PATCH) ? "Fetch the patch file again"', '1 ? "Fetch the patch file again"'),
 ("the patch row is called a download", '"Search for a patch file");\n\t\t\tsnprintf(rows[n++].info, sizeof rows[0].info, "Your address");\n\t\t}\n\t\task_c', '"Search for a patch file");\n\t\t\tsnprintf(rows[n++].info, sizeof rows[0].info, "Download");\n\t\t}\n\t\task_c'),
 ("the rows come before the files", "\t\task_p = g->where != WHERE_NET && files_can_search(FS_PATCH) ? n : -1;\n\t\tif (ask_p >= 0)\n\t\t{", "\t\task_p = g->where != WHERE_NET && files_can_search(FS_PATCH) ? 0 : -1;\n\t\tif (ask_p >= 0)\n\t\t{"),
]
T = "pick_rows_test.sh"
if subprocess.run(["bash", H + "/" + T], env={**os.environ, "CA_SRC": S}, capture_output=True, timeout=300).returncode: sys.exit("UNCHANGED CODE FAILS " + T)
missed = 0
for n, a, b in M:
    shutil.rmtree(W, ignore_errors=True); shutil.copytree(S, W); p = W + "/" + F; t = open(p).read()
    if t.count(a) != 1: print("NOT PLANTED", t.count(a), n); missed += 1; continue
    open(p, "w").write(t.replace(a, b))
    r = subprocess.run(["bash", H + "/" + T], env={**os.environ, "CA_SRC": W}, capture_output=True, text=True, timeout=300)
    bad = "BUILD BROKEN" if "BUILD-BROKEN" in r.stdout else "MISSED" if r.returncode == 0 else ""
    print(bad or "caught", n); missed += bool(bad)
print(len(M) - missed, "of", len(M), "caught"); sys.exit(missed)
