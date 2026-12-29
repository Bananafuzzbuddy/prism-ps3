"""Planted mistakes in the patch / cheat address fetch; each must make filesrc_test or filesrc_screen_test fail. wsl: python3 host/filesrc_vacuity.py
With words after it: only the planted mistakes whose name holds one of them (a rerun; the whole list is the gate's)."""
import os, shutil, subprocess, sys
H = os.path.dirname(os.path.abspath(__file__)); S = H + "/../src"; W = os.path.expanduser("~/prism_app_host/fs_mut")
K, C = "filesrc_core.c", "filesrc.c"
M = [
 ("any serial goes into a name", K, "if (!serial_ok(serial))\n\t\treturn -1;", "if (0)\n\t\treturn -1;"),
 ("small letters in a serial", K, "s[i] < 'A' || s[i] > 'Z'", "0"),
 ("a cheat file's name without its ending", K, '"%s.cht", serial', '"%s", serial'),
 ("a request cut short, not said", K, "return k < n ? k : -1;", "return k;"),
 ("size", K, "len > FS_BODY_MAX", "len > FS_BODY_MAX + 1"),
 ("no bytes called something else", K, "return FS_BLANK;", "return FS_NOT;"),
 ("a binary answer kept", K, "if (c == 0 || (c < 32 && c != '\\n' && c != '\\r' && c != '\\t'))\n\t\t\treturn FS_NOT;", "if (c == 0 && c == 1)\n\t\t\treturn FS_NOT;"),
 ("a web page kept", K, "b[i] == '<' || ", ""),
 ("a not-found text kept", K, '(len - i >= 3 && !memcmp(b + i, "404", 3))', "0"),
 ("a text without a cheat kept", K, "if (cht_parse(&f, b, len) < 1)", "if (cht_parse(&f, b, len) < 0)"),
 ("a list without codes called a failure", K, "\t\t\treturn FS_EMPTY;\n\t\treturn f.encrypted", "\t\t\treturn FS_NOT;\n\t\treturn f.encrypted"),
 ("an encrypted list kept", K, "return f.encrypted ? FS_ENCRYPTED : FS_OK;", "return FS_OK;"),
 ("a text without a patch line kept", K, "\treturn FS_EMPTY;\n}\n\nconst char *fs_why", "\treturn FS_OK;\n}\n\nconst char *fs_why"),
 ("a text without a patch line called a failure", K, "\treturn FS_EMPTY;\n}\n\nconst char *fs_why", "\treturn FS_NOT;\n}\n\nconst char *fs_why"),
 ("a patch line counts only on the first line", K, "start = b[i] == '\\n';", "start = 0;"),
 ("a patch line counts in the middle of a line", K, "start = b[i] == '\\n';", "start = 1;"),
 ("no words for a file that is too big", K, "\tcase FS_BIG:\n", ""),
 ("address in the log", C, "file, a->host, st, len, verdict", "file, a->path, st, len, verdict"),
 ("where the file is, not shown", C, 'snprintf(r[1].info, sizeof r[1].info, "%.*s", (int)sizeof r[1].info - 1, a.path);', 'snprintf(r[1].info, sizeof r[1].info, "%.*s", 0, a.path);'),
 ("tls failure not explained", C, "if (st == NO_TLS)", "if (0)"),
 ("a slow site not explained", C, "else if (st == TOO_SLOW)", "else if (0)"),
 ("kept though refused", C, ": why ? ASK_REFUSED", ": 0 ? ASK_REFUSED"),
 ("kept though nothing in it can be used", C, "what == FS_EMPTY || what == FS_ENCRYPTED ? ASK_EMPTY : why ? ASK_REFUSED", "0 ? ASK_EMPTY : 0 ? ASK_REFUSED"),
 ("nothing usable counted as a failure", C, "what == FS_EMPTY || what == FS_ENCRYPTED ? ASK_EMPTY :", "0 ? ASK_EMPTY :"),
 ("nothing usable logged as refused", C, ' : r == ASK_EMPTY ? "nothing usable"', ""),
 ("the same bytes called new", C, ": same_there(p, body, len) ? ASK_SAME", ": 0 ? ASK_SAME"),
 ("only the start of a big file is compared", C, "k = fread(old, 1, sizeof old, f);", "k = fread(old, 1, 65536, f);"),
 ("a big answer is cut", C, "st = https_req(a->host, req, 0, body, FS_BODY_MAX + 1, &len);", "st = https_req(a->host, req, 0, body, 65536, &len);"),
 ("no limit", C, "https_limit(40);", "https_limit(0);"),
 ("limit left on", C, "\thttps_end();\n\thttps_limit(0);\n\tif (x == ASK_SAVED)", "\thttps_end();\n\tif (x == ASK_SAVED)"),
 ("no clock", C, "now ? now : (u64)time(NULL)", "now"),
 ("one asked without a yes", C, '"Ask this address?", g->shown, "X: fetch  " DOT "  Circle: back"))\n\t\treturn;', '"Ask this address?", g->shown, "X: fetch  " DOT "  Circle: back"))\n\t\t;'),
 ("all asked without a yes", C, 'a.host, "X: fetch  " DOT "  Circle: back"))\n\t\treturn;', 'a.host, "X: fetch  " DOT "  Circle: back"))\n\t\t;'),
 ("a serial asked twice", C, "if (k < todo)\n\t\t\tcontinue;", ""),
 ("all: fetched ones asked again", C, "\tif (!again)", "\tif (0)"),
 ("all again does not", C, "had == todo || sel == 1", "had == todo"),
 ("all: a dead site asked to the end", C, "row == 3 || ", ""),
 ("all: Circle does nothing", C, "pad_buttons() & PAD_CIRCLE)", "0)"),
 ("all: no end", C, "if (left <= 0)", "if (0)"),
 ("all: 40 s for one", C, "left < 20 ? left : 20", "left < 40 ? left : 40"),
 ("one: no network check", C, "\t\tpu_message(g, title[kind], m);\n\t\treturn;\n\t}\n\tpu_wait(g, title[kind], kind == FS_PATCH ?", "\t\tpu_message(g, title[kind], m);\n\t}\n\tpu_wait(g, title[kind], kind == FS_PATCH ?"),
 ("all: no network check", C, "\t\tpu_message(&none, title[kind], m);\n\t\treturn;\n\t}\n\tif (!again)", "\t\tpu_message(&none, title[kind], m);\n\t}\n\tif (!again)"),
 ("redirect as any answer", C, "st >= 300 && st < 400", "0"),
 ("a server's game listed for patch files", C, "if (kind == FS_PATCH && g->where == WHERE_NET)\n\t\t\tcontinue;", "if (kind == FS_PATCH && g->where == WHERE_NET)\n\t\t\t;"),
 ("drive listed", C, "!= NE_ROUTE_NE)\n\t\t\tcontinue;", "!= NE_ROUTE_NE)\n\t\t\t;"),
 ("a game that cannot be read is asked for", C, "if (kind == FS_PATCH && patches_game_crc(g, &crc))", "if (kind == FS_PATCH && patches_game_crc(g, &crc) && 0)"),
 ("the game does not remember its patch file", C, "&& kind == FS_PATCH && gs_game_set(g, FS_KEY_PATCH, file))", "&& 0)"),
 ("a setting that fails is called saved", C, "\t\tr = ASK_NOT_KEPT;\n\tnote(a", "\t\t(void)0;\n\tnote(a"),
 ("remove keeps the setting", C, "gs_game_set(g, FS_KEY_PATCH, NULL);", "(void)0;"),
 ("cheat files into the patch folder", C, "{ FS_DIR_PATCH, FS_DIR_CHEAT }", "{ FS_DIR_PATCH, FS_DIR_PATCH }"),
 ("the two address files swapped", C, "{ FS_ADDR_PATCH, FS_ADDR_CHEAT }", "{ FS_ADDR_CHEAT, FS_ADDR_PATCH }"),
 ("a cheat judged as a patch", C, "what = fs_accept(kind, (const char *)body, (int)len);", "what = fs_accept(!kind, (const char *)body, (int)len);"),
 ("an address file that cannot be used reads Not set", C, 't[0] ? "Not usable" : "Not set"', '"Not set"'),
 ("the row counts wrong", C, '"%d of 3 set", k);', '"%d of 3 set", k + 1);'),
 ("an empty address removes nothing", C, 'gs_console.unlink(addr_file[kind]) ? "Could not remove the address."', '0 ? "Could not remove the address."'),
 ("not on the site counted as a failure", C, "r = st == 404 ? ASK_NONE :", "r = st == 404 ? ASK_FAILED :"),
 ("list not read again", C, "for (i = 2; i < n; i++)\t/* all of them", "for (i = n; i < n; i++)\t/* all of them"),
 ("all: no serial not said", C, "no_id, 0);", "0, 0);"),
 ("all: games not read are not counted", C, '"Game could not be read", cnt[ASK_NOREAD], 0', '"Game could not be read", 0, 0'),
 ("all: the same bytes are not told", C, '"Same as on the console", cnt[ASK_SAME], 0', '"Same as on the console", 0, 0'),
 ("all: had one not said", C, '"Had one already", again ? 0 : had, 0', '"Had one already", 0, 0'),
 ("all: what was not asked is not said", C, '"Not asked", todo - done, 0', '"Not asked", 0, 0'),
 ("all: nothing usable is not said", C, '"Nothing Prism can use", cnt[ASK_EMPTY], 0', '"Nothing Prism can use", 0, 0'),
 ("all: in use is not said", C, '"In use, not asked", cnt[ASK_INUSE], 0', '"In use, not asked", 0, 0'),
 ("a game without a serial is asked for", C, "\t\tpu_message(g, title[kind], \"This game's serial is not known, so no file can be asked for.\");\n\t\treturn;\n\t}\n\taddress(kind", "\t\tpu_message(g, title[kind], \"This game's serial is not known, so no file can be asked for.\");\n\t}\n\taddress(kind"),
 ("nothing said after a fetch that saved", C, 'if (x == ASK_SAVED)\n\t\tsnprintf(m, sizeof m, "Saved. Nothing is on yet', 'if (0)\n\t\tsnprintf(m, sizeof m, "Saved. Nothing is on yet'),
 ("one: a file whose entries are on is asked for again", C, "\tif (patches_file_in_use(file))\t/* other bytes", "\tif (0)\t/* other bytes"),
 ("all: a file whose entries are on is asked for again", C, "patches_file_in_use(file) ? ASK_INUSE : ask(", "0 ? ASK_INUSE : ask("),
 ("a file whose entries are on is removed", C, "if (patches_file_in_use(strrchr(p, '/') + 1))", "if (0)"),
 ("the keyboard never starts from another address", C, "\tif (!had)\t/* none yet", "\tif (0)\t/* none yet"),
 ("the keyboard starts from another address though one is set", C, "\tif (!had)\t/* none yet", "\tif (1)\t/* none yet"),
 ("the config address is never offered", C, "\t\t\taddress_in(CS_FILE, t, sizeof t);", "\t\t\tt[0] = 0;"),
 ("an address that cannot be used is offered", C, "\t\tif (cs_parse(t, &a))\n\t\t\tt[0] = 0;", ""),
 ("a removal is told where nothing was set", C, "\t\t\tif (had)\n\t\t\t\tpu_message(&none, title[kind], gs_console.unlink", "\t\t\tif (1)\n\t\t\t\tpu_message(&none, title[kind], gs_console.unlink"),
]
T = ("filesrc_test.sh", "filesrc_screen_test.sh")
for s in T:	# a red suite would "catch" everything
    if subprocess.run(["bash", H + "/" + s], env={**os.environ, "CA_SRC": S}, capture_output=True, timeout=300).returncode: sys.exit("UNCHANGED CODE FAILS " + s)
missed = 0
if sys.argv[1:]: M = [m for m in M if any(w in m[0] for w in sys.argv[1:])]
for n, f, a, b in M:
    shutil.rmtree(W, ignore_errors=True); shutil.copytree(S, W); p = W + "/" + f; t = open(p).read()
    if t.count(a) != 1: print("NOT PLANTED", t.count(a), n); missed += 1; continue
    open(p, "w").write(t.replace(a, b))
    r = [subprocess.run(["bash", H + "/" + s], env={**os.environ, "CA_SRC": W}, capture_output=True, text=True, timeout=300) for s in T]
    bad = "BUILD BROKEN" if any("BUILD-BROKEN" in x.stdout for x in r) else "MISSED" if all(x.returncode == 0 for x in r) else ""
    print(bad or "caught", n); missed += bool(bad)
print(len(M) - missed, "of", len(M), "caught"); sys.exit(missed)
