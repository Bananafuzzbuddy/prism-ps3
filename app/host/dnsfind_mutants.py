#!/usr/bin/env python3
# 0.99: planted mistakes in src/dnsfind_core.c; host/dnsfind_test.sh must fail on every one.
# WSL: python3 host/dnsfind_mutants.py   (works on a copy of src in $HOME; the tree is not changed)
import os, shutil, subprocess, sys
H = os.path.dirname(os.path.abspath(__file__)); SRC = os.path.join(H, "..", "src")
W = os.path.expanduser("~/dnsfind_mut"); M = os.path.join(W, "src"); F = "dnsfind_core.c"
MUT = [
 # the question and the wait (df_ask_core)
 ("a question that could not be sent is waited for", "if (n < 0 || o->send(ctx, q, n) != 0)\n\t\treturn DF_ST_NONET;", "if (n < 0)\n\t\treturn DF_ST_NONET;\n\to->send(ctx, q, n);"),
 ("a send that failed is called no answer", "if (n < 0 || o->send(ctx, q, n) != 0)\n\t\treturn DF_ST_NONET;", "if (n < 0 || o->send(ctx, q, n) != 0)\n\t\treturn DF_ST_DOWN;"),
 ("the wait is twice as long", "while (o->now_ms(ctx) - t0 < DF_WAIT_MS)", "while (o->now_ms(ctx) - t0 < 2 * DF_WAIT_MS)"),
 ("the wait is cut short", "while (o->now_ms(ctx) - t0 < DF_WAIT_MS)", "while (o->now_ms(ctx) - t0 < DF_WAIT_MS - 100)"),
 ("the wait is counted from zero, not by difference", "while (o->now_ms(ctx) - t0 < DF_WAIT_MS)", "while (o->now_ms(ctx) < t0 + DF_WAIT_MS)"),
 ("a stranger's reply counts", "\t\tif (memcmp(from, ip, 4))\n\t\t\tcontinue;\t/* somebody else's packet */\n", "\t\tif (memcmp(from, ip, 4) && 0)\n\t\t\tcontinue;\n"),
 ("a stranger's packet ends the wait", "\t\tif (memcmp(from, ip, 4))\n\t\t\tcontinue;", "\t\tif (memcmp(from, ip, 4))\n\t\t\tbreak;"),
 ("only three bytes of the address are compared", "if (memcmp(from, ip, 4))", "if (memcmp(from, ip, 3))"),
 ("any packet from the server counts", "\t\tc = df_reply(b, r, id);\n\t\tif (c >= 0)", "\t\tc = df_reply(b, r, id);\n\t\tif (1)"),
 ("a reply is compared with another id", "c = df_reply(b, r, id);", "c = df_reply(b, r, id ^ 1);"),
 ("the answer does not end the wait", "\t\t\tst = DF_ST_UP;\n\t\t\tbreak;", "\t\t\tst = DF_ST_UP;"),
 ("the answer code is not given", "\t\t\t*code = c;\n", ""),
 ("the time is not given", "\t*ms = (int)(o->now_ms(ctx) - t0);\n\treturn st;", "\treturn st;"),
 ("nothing there does not rest", "\t\t\to->nap(ctx);\n\t\t\tcontinue;", "\t\t\tcontinue;"),
 ("the question is sent again after every empty look", "\t\t\to->nap(ctx);\n\t\t\tcontinue;", "\t\t\to->nap(ctx);\n\t\t\to->send(ctx, q, n);\n\t\t\tcontinue;"),
 ("the question is for another name", "df_query(q, sizeof q, id, DF_ASK);", "df_query(q, sizeof q, id, \"example.org\");"),
 ("256 is taken as a part of an address", "if (v > 255 || d >= 3)", "if (v > 256 || d >= 3)"),
 ("four digits are taken", "if (v > 255 || d >= 3)", "if (v > 255 || d >= 4)"),
 ("anything may follow an address", "\treturn *s == 0;", "\treturn 1;"),
 ("the dots are not asked for", "if (k < 3 && *s++ != '.')", "if (k < 3 && *s++ != '.' && 0)"),
 ("a part may be empty", "\t\tif (*s < '0' || *s > '9')\n\t\t\treturn 0;\n", ""),
 ("the question does not ask for recursion", "out[2] = 0x01;", "out[2] = 0x00;"),
 ("the question count is in the wrong byte", "out[5] = 1;\t/* one question */", "out[4] = 1;\t/* one question */"),
 ("a label of 64 is taken", "len > 63", "len > 64"),
 ("an empty label is taken", "if (len < 1 || len > 63 ||", "if (len > 63 ||"),
 ("the question's end is written one byte past the room", "if (k + 5 > size)", "if (k + 4 > size)"),
 ("the id's bytes are swapped", "out[0] = (unsigned char)(id >> 8);\n\tout[1] = (unsigned char)id;", "out[1] = (unsigned char)(id >> 8);\n\tout[0] = (unsigned char)id;"),
 ("a dot at the end is taken", "if (*name == '.' && !*++name)\n\t\t\treturn -1;", "if (*name == '.')\n\t\t\tname++;"),
 ("the type is not A", "out[k++] = 1;\t/* type A */", "out[k++] = 2;\t/* type A */"),
 ("the class is not IN", "out[k++] = 1;\t/* class IN */", "out[k++] = 3;\t/* class IN */"),
 ("a label's room is not checked", "|| k + 1 + len > size)", ")"),
 ("twelve bytes are not enough", "if (n < 12 ||", "if (n < 13 ||"),
 ("eleven bytes are enough", "if (n < 12 ||", "if (n < 11 ||"),
 ("the id's low byte is not compared", " || b[1] != (unsigned char)id)", ")"),
 ("the id's high byte is not compared", "b[0] != (unsigned char)(id >> 8) || ", ""),
 ("a question counts as a reply", "if (!(b[2] & 0x80) || (b[2] & 0x78))", "if (b[2] & 0x78)"),
 ("another kind of message counts as a reply", "if (!(b[2] & 0x80) || (b[2] & 0x78))", "if (!(b[2] & 0x80))"),
 ("the whole byte is given as the code", "return b[3] & 15;", "return b[3];"),
 ("a time is not capped", "ms > 9999 ? 9999 : ms", "ms > 99999 ? 9999 : ms"),
 ("a time below zero is shown", "ms < 0 ? 0 : ", ""),
 ("no answer and no network change places", 'st == DF_ST_DOWN ? "no answer" : st == DF_ST_NONET ? "no network"', 'st == DF_ST_DOWN ? "no network" : st == DF_ST_NONET ? "no answer"'),
 ("asking is shown as not asked", 'st == DF_ST_BUSY ? "asking..." : ', ""),
 ("a bad address is shown as not asked", '\n\t\t\t: st == DF_ST_BADIP ? "bad address" : "not asked"', '\n\t\t\t: "not asked"'),
 ("an answer is shown without its time", 'if (st == DF_ST_UP)', 'if (st == DF_ST_UP && 0)'),
 ("the preset without an address is listed", "\t\tif (has_dns[k])\n", "\t\tif (has_dns[k] || 1)\n"),
 ("the servers overrun a short list", "for (k = 0; k < npresets && n < max; k++)", "for (k = 0; k < npresets; k++)"),
 ("the heading overruns a short list", "\tif (n < max)\n\t{\n\t\tout[n].kind = DF_L_HEAD;", "\tif (1)\n\t{\n\t\tout[n].kind = DF_L_HEAD;"),
 ("the heading counts more games than follow", "ngames > DF_GAMES ? DF_GAMES :", "ngames > DF_GAMES ? ngames :"),
 ("the heading takes a count below zero", " : ngames < 0 ? 0 : ngames);", " : ngames);"),
 ("more games than the list takes are listed", "k < ngames && k < DF_GAMES && n < max", "k < ngames && n < max"),
 ("the games overrun a short list", "k < ngames && k < DF_GAMES && n < max", "k < ngames && k < DF_GAMES"),
 ("a game's number is one off", "out[n].kind = DF_L_GAME;\n\t\tout[n++].ref = (short)k;", "out[n].kind = DF_L_GAME;\n\t\tout[n++].ref = (short)(k + 1);"),
 ("a step ends on the heading", "% n;\n\t\tif (l[at].kind != DF_L_HEAD)", "% n;\n\t\tif (l[at].kind != DF_L_HEAD || 1)"),
 ("Up and Down change places", "dir < 0 ? n - 1 : 1", "dir < 0 ? 1 : n - 1"),
 ("a step does not come round", "at = (at + (dir < 0 ? n - 1 : 1)) % n;", "at = at + (dir < 0 ? -1 : 1);\n\t\tif (at < 0 || at >= n)\n\t\t\treturn sel;"),
 ("the list opens on the heading", "for (k = 0; k < n; k++)\n\t\tif (l[k].kind != DF_L_HEAD)\n\t\t\treturn k;", "for (k = 0; k < n; k++)\n\t\tif (l[k].kind != DF_L_HEAD || 1)\n\t\t\treturn k;"),
]
def run():
    e = dict(os.environ, SET_SRC=M, DNSFIND_W=W + "/bin")
    return subprocess.run(["bash", H + "/dnsfind_test.sh"], capture_output=True, text=True, env=e)
shutil.rmtree(W, ignore_errors=True); shutil.copytree(SRC, M)
r = run()
if "dnsfind_test: " not in r.stdout or ", 0 failed" not in r.stdout:
    print("BROKEN: the unchanged copy does not pass"); print((r.stdout + r.stderr)[-600:]); sys.exit(2)
print("the unchanged copy passes:", r.stdout.strip().splitlines()[-1])
raw = open(os.path.join(SRC, F), "rb").read(); t = raw.decode("utf-8")
caught = missed = unplanted = nobuild = 0
for name, old, new in MUT:
    if t.count(old) != 1:
        print("NOT PLANTED  %s (found %d times)" % (name, t.count(old))); unplanted += 1; continue
    open(os.path.join(M, F), "wb").write(t.replace(old, new).encode("utf-8"))
    r = run()
    open(os.path.join(M, F), "wb").write(raw)
    fails = [l for l in r.stdout.splitlines() if l.startswith("FAIL")]
    if "dnsfind_test: " not in r.stdout:
        if "error:" in r.stderr and "Werror" not in r.stderr.split("error:")[1][:0]:
            print("did not build  %s: %s" % (name, r.stderr[-160:].replace("\n", " "))); nobuild += 1
        else:
            print("caught (it crashed)  %s" % name); caught += 1
    elif fails:
        print("caught       %-52s %s" % (name, fails[0][:70])); caught += 1
    else:
        print("NOT CAUGHT   %s" % name); missed += 1
print("RESULT: %d planted, %d caught, %d not caught, %d did not build, %d not planted" % (len(MUT), caught, missed, nobuild, unplanted))
sys.exit(0 if not (missed or nobuild or unplanted) else 1)
