"""Planted mistakes in option C; each must make cfgsrc_test or cfgsrc_screen_test fail. wsl: python3 host/cfgsrc_vacuity.py"""
import os, shutil, subprocess, sys
H = os.path.dirname(os.path.abspath(__file__)); S = H + "/../src"; W = os.path.expanduser("~/prism_app_host/cs_mut")
K, C, T = "cfgsrc_core.c", "cfgsrc.c", "typebox.c"
M = [
 ("another kind taken", K, 'else if (strstr(t, "://"))', 'else if (0)'), ("http not explained", K, 'else if (!strncasecmp(t, "http://", 7))', 'else if (0)'), ("blanks and line ends taken", K, "t[i] <= ' ' ||", ""),("host one too long", K, "h >= (int)sizeof a->host", "h > (int)sizeof a->host"), ("no dot needed", K, "!strchr(a->host, '.') || ", ""), ("way up taken", K, 'if (strstr(t + h, "/.."))', "if (0)"),
 ("question without =", K, "if (q && t[n - 1] != '=')", "if (0)"), ("length", K, "n > CS_TEXT", "n > CS_TEXT + 1"), ("web page kept", K, "(b[0] != 0x3d && b[0] != 0x0a)", "0"),
 ("where the file is, not shown", C, '"%s", a.path);', '"%s", "");'), ("tls failure not explained", C, "st == NO_TLS", "0"), ("a slow site not explained", C, "st == TOO_SLOW", "0"),
 ("rest of the start", K, "|| b[1] || b[2] || b[3]", ""), ("size", K, "len > CS_MAX", "len > CS_MAX + 1"), ("comment line read", K, "|| t[k] == '#'", ""),
 ("address in the log", C, 'id, a->host, st, len', 'id, a->path, st, len'), ("all asked without a yes", C, 'a.host, "X: fetch  " DOT "  Circle: back"))\n		return;', 'a.host, "X: fetch  " DOT "  Circle: back"))\n		;'), ("asked without a yes", C, 'g->shown, "X: fetch  " DOT "  Circle: back"))\n		return;', 'g->shown, "X: fetch  " DOT "  Circle: back"))\n		;'),
 ("kept though refused", C, ": why ? ASK_REFUSED", ": 0 ? ASK_REFUSED"), ("no limit", C, "https_limit(40);", "https_limit(0);"), ("limit left on", C, "	https_end();\n	https_limit(0);\n	pu_message(g, TITLE, m);", "	https_end();\n	pu_message(g, TITLE, m);"), ("limit left on after all", C, "	https_end();\n	https_limit(0);\n	if (why_not[0])", "	https_end();\n	if (why_not[0])"),
 ("no clock", C, "now ? now : (u64)time(NULL)", "now"),
 ("off not said", C, "!cfg_apply_on() ?", "0 ?"), ("off not said after all", C, "&& !cfg_apply_on())", "&& 0)"),
 ("a serial asked twice", C, "if (k < todo)\n			continue;", ""), ("all: fetched ones asked again", C, "	if (!again)", "	if (0)"), ("all again does not", C, "had == todo || sel == 1", "had == todo"), ("all: skipped not said", C, "again ? 0 : had", "0"),
 ("all: a dead site asked to the end", C, "row == 3 || ", ""), ("all: failures counted together", C, "row + 1 : 0", "row + 1 : row"), ("all: web pages count as a dead site", C, "x == ASK_FAILED ?", "x == ASK_FAILED || x == ASK_REFUSED ?"),
 ("all: Circle does nothing", C, "pad_buttons() & PAD_CIRCLE)", "0)"), ("all: no end", C, "if (left <= 0)", "if (0)"), ("all: 40 s for one", C, "left < 20 ? left : 20", "left < 40 ? left : 40"), ("all: left not said", C, "todo - done, 0", "0, 0"),
 ("all: no serial not said", C, "no_id, 0", "0, 0"), ("all: no network check", C, "pu_message(&none, TITLE, m);\n		return;", "pu_message(&none, TITLE, m);"), ("list not read again", C, "for (i = 2; i < n; i++)", "for (i = 2; i < 3; i++)"), ("all: reason not said", C, "if (why_not[0])", "if (0)"), ("other config not said", C, "cfg_players_there(g->where == 2 ? g->path : NE_CARRIER) ?", "0 ?"), ("bad address saved", C, "		if (why)\n		{", "		if (why && 0)\n		{"),
 ("redirect as any answer", C, "st >= 300 && st < 400", "0"), ("drive listed", C, "!= NE_ROUTE_NE)\n			continue;", "!= NE_ROUTE_NE)\n			;"),
 ("alphabet", T, '"qwertyuiop/?&", "asdfghjkl', '"asdfghjklo/?&", "qwertyuip'), ("a letter lost", T, "ZXCVBNM,%", "ZXCVBNN,%"), ("no repeat", T, "hit |= k;", ""), ("repeat at once", T, "clock + TB_HZ * 4 / 10", "clock"), ("repeat too slow", T, "TB_HZ * 9 / 100", "TB_HZ"), ("Square does not repeat", T, " | PAD_SQUARE), hit", "), hit"), ("X repeats", T, "PAD_RIGHT | PAD_SQUARE)", "PAD_RIGHT | PAD_SQUARE | PAD_CROSS)"), ("another key goes on repeating", T, "if (k != h->key)", "if (!h->key)"),
 ("no limit on letters", T, "n < t->cap", "n < 250"), ("no capitals", T, "t->caps = !t->caps;", "(void)0;"),
]
for s in ("cfgsrc_test.sh", "cfgsrc_screen_test.sh"):	# a red suite would "catch" everything
    if subprocess.run(["bash", H + "/" + s], env={**os.environ, "CA_SRC": S}, capture_output=True, timeout=120).returncode: sys.exit("UNCHANGED CODE FAILS " + s)
missed = 0
for n, f, a, b in M:
    shutil.rmtree(W, ignore_errors=True); shutil.copytree(S, W); p = W + "/" + f; t = open(p).read()
    if t.count(a) != 1: print("NOT PLANTED", t.count(a), n); missed += 1; continue
    open(p, "w").write(t.replace(a, b))
    r = [subprocess.run(["bash", H + "/" + s], env={**os.environ, "CA_SRC": W}, capture_output=True, text=True, timeout=120) for s in ("cfgsrc_test.sh", "cfgsrc_screen_test.sh")]
    bad = "BUILD BROKEN" if any("BUILD-BROKEN" in x.stdout for x in r) else "MISSED" if all(x.returncode == 0 for x in r) else ""
    print(bad or "caught", n); missed += bool(bad)
print(len(M) - missed, "of", len(M), "caught"); sys.exit(missed)
