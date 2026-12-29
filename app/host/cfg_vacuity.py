"""Planted mistakes in cfg_place.c: each must make cfg_place_test fail. wsl: python3 host/cfg_vacuity.py"""
import os, shutil, subprocess, sys
H = os.path.dirname(os.path.abspath(__file__)); S = H + "/../src"; W = os.path.expanduser("~/prism_app_host/cfg_mut")
M = [
 ("size not compared", "m >= 0 && m == size && cl_hash(b, m) == hash", "m >= 0 && size >= 0 && hash != 1"),
 ("a record may name any file", '	    || strlen(path) <= 7 || strcmp(path + strlen(path) - 7, ".CONFIG"))', ")"),
 ("a failed removal is ignored", "&& gs_console.unlink(path))\n		return -1;", "&& gs_console.unlink(path))\n		(void)0;"),
 ("the player's file is written over", "		return CP_PLAYERS;	/*", "		gs_console.unlink(to);	/*"),
 ("no record", "if (spit(CP_REC, r, k) || slurp(CP_REC, back, sizeof back) != k || memcmp(back, r, (size_t)k))", "if (k < 0)"),
 ("record failure ignored", "		gs_console.unlink(CP_REC);\n		return CP_E_REC;", "		gs_console.unlink(CP_REC);"),
 ("record stays when the move fails", "		gs_console.unlink(CP_REC);\n		return CP_E_MOVE;", "		return CP_E_MOVE;"),
 ("work file stays when the move fails", "		gs_console.unlink(CP_TMP);\n		gs_console.unlink(CP_REC);\n		return CP_E_MOVE;", "		gs_console.unlink(CP_REC);\n		return CP_E_MOVE;"),
 ("off still places", "else if (on && ", "else if (on >= 0 && "),
 ("off does not clean", "	if (remove_last())", "	if (on && remove_last())"),
 ("NET before CUSTOM", '"CUSTOM", "NET" }', '"NET", "CUSTOM" }'),
 ("GX is read", '"NET" }', '"GX" }'),
 ("serial not checked", "on && cfg_serial_ok(g->id) &&", "on && (cfg_serial_ok(g->id) || 1) &&"),
 ("an empty file is used", "if (n > 0)\n			{\n				r = place", "if (n >= 0)\n			{\n				r = place"),
 ("the pack before the fetched one", "if (i)\n				snprintf", "if (i || 1)\n				snprintf"),
 ("Prism's own counts as the player's", "return !cfg_place_is_ours(to);", "return 1;"),
 ("stale not said", "&& cfg_place_is_ours(to) ? CP_E_STALE : CP_E_OLD", "&& cfg_place_is_ours(to) ? CP_E_OLD : CP_E_OLD"),
 ("a game's own image stops too", "strcmp(mounted, g->path) && cfg_place_is_ours(to)", "cfg_place_is_ours(to)"),
 ("any left file stops", "strcmp(mounted, g->path) && cfg_place_is_ours(to)", "strcmp(mounted, g->path)"),
 ("tidy takes any", "return cfg_place_is_ours(to) ? remove_last() : 0;", "return remove_last();"),
 ("tidy does nothing", "return cfg_place_is_ours(to) ? remove_last() : 0;", "return to[0] ? 0 : remove_last();"),
 ("ours whatever the path", "return placed(path) && !strcmp(path, config_path);", "return placed(path) && config_path[0];"),
 ("limit one short", "char p[PATH_N], to[PATH_N], b[CP_MAX + 1];", "char p[PATH_N], to[PATH_N], b[CP_MAX];"),
]
for s in ("cfg_place_test.sh",):	# a red suite would "catch" everything
    if subprocess.run(["bash", H + "/" + s], env={**os.environ, "CA_SRC": S}, capture_output=True, timeout=120).returncode: sys.exit("UNCHANGED CODE FAILS " + s)
missed = 0
for n, a, b in M:
    shutil.rmtree(W, ignore_errors=True); shutil.copytree(S, W); f = W + "/cfg_place.c"; t = open(f).read()
    if t.count(a) != 1: print("NOT PLANTED", t.count(a), n); missed += 1; continue
    open(f, "w").write(t.replace(a, b))
    r = subprocess.run(["bash", H + "/cfg_place_test.sh"], env={**os.environ, "CA_SRC": W}, capture_output=True, text=True, timeout=120)
    bad = "BUILD BROKEN" if "BUILD-BROKEN" in r.stdout else "MISSED" if r.returncode == 0 else ""
    print(bad or "caught", n); missed += bool(bad)
print(len(M) - missed, "of", len(M), "caught"); sys.exit(missed)
