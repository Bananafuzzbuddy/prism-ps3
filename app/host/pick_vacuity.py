"""Planted mistakes in the pick screen: each must make patchpick_test or pick_screen_test fail (a build that breaks does not count).
wsl: python3 host/pick_vacuity.py"""
import os, shutil, subprocess, sys
H = os.path.dirname(os.path.abspath(__file__)); S = H + "/../src"; W = os.path.expanduser("~/prism_app_host/pick_mut")
C, P, U = "patchpick_core.c", "patchpick.c", "patchui.c"
M = [
 ("beside-game name ignored", C, "!strncasecmp(name, w->base, (size_t)(ext - name))", "0"),
 ("any .cht is offered", C, "if (n < 0 || !cht_is_for(name, buf_a, n, s->serial))", "if (n < 0)"),
 ("serial not put in the name", C, 'pnach || cht_name_serial(name, s->serial) ? "" : s->serial', '""'),
 ("downloaded shown over the player's own", C, "		if (there(p))\n			return;", "		(void)there;"),
 ("same file twice", C, "&& same_file(s->o[i].path, o.path)", "&& same_file(s->o[i].path, o.path) && 0"),
 ("other version not counted", C, "s->other += cht_name_serial(name, s->serial);", ""),
 ("checksum not asked for", C, "s->need_crc += cht_name_serial(name, s->serial) || bare_crc(name);", "s->need_crc += 0 * bare_crc(name);"),
 ("limit not said", C, "	if (s->n == PP_OFFERS)\n	{\n		s->more = 1;", "	if (s->n == PP_OFFERS)\n	{"),
 ("replaced without asking", C, "if (n != -1 && !replace)", "if (0 && !replace)"),
 ("old file lost when a copy fails", C, "			ops->rename(old, to);\n", ""),
 ("copy left behind", C, "		ops->unlink(old);\n		return 0;", "		return 0;"),
 ("no checksum line", C, '"@crc %08X\\n%s", crc, w + 1', '"%s%s", crc ? "" : "", w + 1'),
 ("one that cannot run stays on", C, "			c.it[i].on = 0;", "			c.it[i].on |= 0;"),
 ("picks stay when the setting fails", C, "		ops->unlink(p);\n		return -4;", "		return -4;"),
 ("off leaves the setting", C, 'int r = gs_game_set(g, "cheat", NULL);', "int r = 0;"),
 ("status ignores which file", C, "|| memcmp(t, v, strlen(v))", ""),
 ("status: file gone not seen", C, "		if (there(p))\n			return on;", "		return on;"),
 ("elf read one sector off", P, "(size + 2047) / 2048 - 1)", "(size + 2047) / 2048)"),
 ("saved without a change", P, "		if (!changed)\n			break;", ""),
 ("answer Circle still replaces", P, '"X: replace  " DOT "  Circle: back"))\n				return 0;', '"X: replace  " DOT "  Circle: back"))\n				;'),
 ("says used on another emulator", P, "ne_prism_exact() ?", "1 ?"),
 ("old picks not shown", P, "			cht_picks_read(&cf, ptxt, k);", "			;"),
 ("both same-named files say on", P, "cur = cur && strcmp(sc.o[k].stored, now);", ""),
 ("drive's disc is listed", P, "		if (!patches_can(g))\n			continue;", ""),
 ("a greyed entry can be switched", P, "!cf.it[sel].master && !cf.it[sel].why[CA_ENGINE]", "1"),
 ("a held button repeats", U, "hit = b & ~before", "hit = b"),
]
missed = 0
for n, f, a, b in M:
    shutil.rmtree(W, ignore_errors=True); shutil.copytree(S, W)
    t = open(W + "/" + f, encoding="utf-8").read()
    if t.count(a) != 1: print("NOT PLANTED", t.count(a), n); missed += 1; continue
    open(W + "/" + f, "w", encoding="utf-8").write(t.replace(a, b))
    r = [subprocess.run(["bash", H + "/" + s], env={**os.environ, "CA_SRC": W}, capture_output=True, text=True, timeout=120) for s in ("patchpick_test.sh", "pick_screen_test.sh")]
    if any("BUILD-BROKEN" in x.stdout for x in r): print("BUILD BROKEN", n); missed += 1
    elif all(x.returncode == 0 for x in r): print("MISSED", n); missed += 1
    else: print("caught", n)
print(len(M) - missed, "of", len(M), "caught"); sys.exit(missed)
