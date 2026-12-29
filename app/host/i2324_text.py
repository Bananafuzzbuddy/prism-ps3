"""0.98 items 23 / 24: what the host programs cannot run (main.c, cardpick.c and screens.c need the console): the ORDER of
the calls, read from the source text. python3 host/i2324_text.py <src dir>. Prints FAIL lines; exit 1 on any."""
import os
import sys

S = sys.argv[1]
checks = fails = 0


def src(n):
    return open(os.path.join(S, n), encoding="utf-8", errors="replace", newline="").read().replace("\r\n", "\n")


def ok(what, good):
    global checks, fails
    checks += 1
    if not good:
        fails += 1
        print("FAIL " + what)


def body(text, head):
    """the function that starts with head: its text up to the closing brace in column 0"""
    a = text.find(head)
    if a < 0:
        return ""
    b = text.find("\n}\n", a)
    return text[a:b + 3] if b > 0 else ""


def at(text, s, start=0):
    return text.find(s, start)


m = src("main.c")
c = src("cardpick.c")
sc = src("screens.c")

# ---- item 24 (b): the card's network writes come after the Circle window ----
pick = at(m, "card_pick(g) != 0)\n\t\treturn 0;\t/* 0.97 test: which part")
prep = at(m, "r = launch_prepare(plat, g, &spawn, why, sizeof(why));")
drop = at(m, "\tif (r != 0)\n\t\tcard_pick_drop();")
win = at(m, "\tif (r == 0 && launch_cancel_window(g, &cancel_last, cancel_seen, cancel_mnt))\n\t\treturn 0;")
com = at(m, "\tif (r == 0)\n\t\tcard_pick_commit(g);")
go = at(m, "r = ne_direct_go();")
hand = at(m, "r = launch_ps2_now();", win if win > 0 else 0)
ok("X01 start(): card step, mount, drop on a failed start, Circle window, THEN the card's writes, then the hand-over",
   0 < pick < prep < drop < win < com < go and com < hand)
ok("X02 main.c calls card_pick_commit twice (start and OPL's start) and card_pick twice", m.count("card_pick_commit(g)") == 2 and m.count("card_pick(g)") == 2)
ok("X03 OPL's start writes right after its card step (it has no Circle window)",
   "\tif (card_pick(g) != 0)\n\t\treturn 0;\t/* 0.97 test: as in start() */\n\tcard_pick_commit(g);" in m)
w = body(m, "static int launch_cancel_window(const game_t *g, unsigned *was, unsigned seen, const unsigned *mnt)")
hit = at(w, "if (cancel_win_seen(seen, PAD_CIRCLE) || cancel_win_step(was, now, PAD_CIRCLE))")
ret1 = at(w, "return 1;")
un = at(w, 'wm_get("/mount_ps3/unmount"')
dr = at(w, "card_pick_drop();")
say = at(w, 'ui_say("Cancelled: nothing was started.");')
gd = at(w, "while (!cancel_guard_step(&quiet, &looks, buttons(), PAD_CIRCLE));")
ok("X04 a cancel drops the card's writes: card_pick_drop in the cancel branch, before it returns", 0 < hit < dr < ret1)
# ---- item 24 (a): the guard after a cancel ----
ok("X05 the guard runs after the undo and the message, and before the return to the list", 0 < hit < un < say < gd < ret1)
ok("X06 the guard starts from zero and sleeps one step a look", "int quiet = 0, looks = 0;" in w and w.count("usleep(LAUNCH_CANCEL_STEP_MS * 1000);") == 1)
ok("X07 nothing in the window can commit the card's writes", "card_pick_commit" not in w)
# ---- 0.98 final (12-23, the slim, D5): the buttons the window starts from are taken BEFORE the mount ----
base = at(m, "\tcancel_was = buttons();")
mount = at(m, '\tprogress(g, "STARTING", g->shown, 0.3f, g->kind == 4 ? "The disc in the drive. Circle: cancel" : "Mounting the game. Circle: cancel");')
arm = at(m, "\tcancel_mnt[1] = (unsigned)busy_watch_start(cancel_was);")
stop = at(m, "\tcancel_seen = busy_watch_stop(&cancel_last, &cancel_mnt[2]);")
ok("X20 start() takes the buttons after the card step and before the mount (not at the window's opening: a Circle pressed during the mount cancels)",
   0 < pick < base < mount < prep < win)
ok("X21 they are taken once, from the pad, and nothing else writes them", m.count("cancel_was = buttons();") == 1 and m.count("cancel_was") == 4
   and "\tunsigned cancel_was, cancel_last, cancel_seen, cancel_mnt[5];" in m and m.count("cancel_last") == 3)
ok("X22 the window looks at the pad only in its step and in the guard: it does not take its own start", w.count("buttons()") == 2 and "unsigned was" not in w
   and "*was =" not in w and "was = " not in w.replace("unsigned *was", ""))
ok("X23 the window is called once, with start()'s buttons", m.count("launch_cancel_window(") == 2 and m.count("launch_cancel_window(g, &cancel_last, cancel_seen, cancel_mnt)") == 1)
# ---- 0.98 final: the mount is watched (busy.c), the window is on the clock, one log line per start ----
ok("X24 the watch starts from start()'s own buttons, after they are taken and before the mount's screen", 0 < base < arm < mount < prep
   and m.count("busy_watch_start(") == 1)
ok("X25 the watch ends in the statement after the mount, whatever the mount returned, and nothing returns in between",
   "\tr = launch_prepare(plat, g, &spawn, why, sizeof(why));\n\tcancel_seen = busy_watch_stop(&cancel_last, &cancel_mnt[2]);" in m
   and m.count("busy_watch_stop(") == 1 and 0 < arm < stop < drop < win and "return" not in m[arm:stop] and "buttons()" not in m[arm:stop])
ok("X26 a Circle seen in the mount cancels at the window's first look, through the same undo as a press in the window",
   w.count("cancel_win_seen(seen, PAD_CIRCLE) || cancel_win_step(was, now, PAD_CIRCLE)") == 1 and 0 < at(w, "now = buttons();") < hit
   and "seen =" not in w and "seen |=" not in w)
ok("X27 the looks are spaced by the clock, and the sleep comes after the look", 0 < hit < ret1 < at(w, "usleep(cancel_win_sleep_us((tb() - t0) * 1000000ULL / TB_HZ, t));")
   and at(w, "const u64 t0 = tb();") > 0)
lg = body(m, "static void cancel_log(const unsigned *mnt, unsigned last, unsigned seen, unsigned first, int by, u64 t0)")
ok("X28 every start that reaches the window leaves one log line, cancelled or not, with the build's version and no address",
   w.count("cancel_log(") == 2 and 0 < hit < at(w, "cancel_log(") < at(w, "played_undo();") and at(w, "cancel_log(mnt, last, seen, first, -1, t0);\n\treturn 0;") > 0
   and "APP_VERSION" in lg and "g->" not in lg and "%s  pre %u ms  mount" in lg and "before %04x  last %04x" in lg
   and "\tcancel_mnt[4] = cancel_was;" in m and "\tcancel_mnt[3] = (unsigned)((t_mount - t_entry) * 1000ULL / TB_HZ);" in m)
ok("X29 the mount's screen says Circle cancels (it does, from there on)", '? "The disc in the drive. Circle: cancel" : "Mounting the game. Circle: cancel");' in m
   and w.count('"Circle: cancel"') == 1)
# ---- cardpick.c ----
p = body(c, "\nint card_pick(const game_t *g)\n{")
ok("X08 card_pick writes nothing to a card itself any more", p != "" and "server_to_card(" not in p and "net_to_part(" not in p and "dp_apply(" not in p)
ok("X09 card_pick forgets an old note first and notes this start's", 0 < at(p, "card_pick_drop();") < at(p, 'ps2cap_card_set("");')
   and "cardpend_set(&cp_pend, g->path, sel, want);" in p and p.count("cardpend_set(") == 1)
ok("X10 the note is only made for a card that can be used (as the writes were)", "\tif (cp[sel].file[0] && cp[sel].ok)\n\t\tcardpend_set(&cp_pend, g->path, sel, want);" in p)
k = body(c, "\nvoid card_pick_commit(const game_t *g)\n{")
tk = at(k, "if (!cardpend_take(&cp_pend, g->path, cp_n, &sel, want, (int)sizeof want))\n\t\treturn;")
nt = at(k, "\tif (cp[sel].file[0] && cp[sel].ok && cp_part[sel])\n\t\tnet_to_part(g, want, cp_xmb1, cp[sel].file, cp_part[sel]);")
sv = at(k, "\tif (cp[sel].file[0] && cp[sel].ok)\n\t\tserver_to_card(g, sel);")
ok("X11 card_pick_commit: the note first, then the network copy, then the server setting, under the old conditions", 0 < tk < nt < sv)
ok("X12 each write is called from one place only", c.count("server_to_card(g, sel);") == 1 and c.count("net_to_part(g, want, cp_xmb1") == 1)
d = body(c, "\nvoid card_pick_drop(void)\n{")
ok("X13 card_pick_drop clears the note", "cardpend_clear(&cp_pend);" in d)
# ---- item 24 (c): the home screen's Circle asks ----
ok("X14 screens.c can only quit Prism through the question", sc.count("DO_QUIT") == 1 and
   "return home_quit_pad(&home_quit, (pressed & PAD_CIRCLE) != 0, (pressed & PAD_CROSS) != 0, (pressed & (PAD_LEFT | PAD_RIGHT)) != 0)\n\t\t\t? DO_QUIT : DO_NOTHING;" in sc)
ok("X15 Circle on the home screen opens the question and does nothing else",
   "\t\tif (pressed & PAD_CIRCLE)\n\t\t{\n\t\t\thome_quit_ask(&home_quit);" in sc and sc.count("home_quit_ask(") == 1)
u = body(sc, "\nint ui_pad(unsigned pressed, unsigned held)\n{")
ok("X16 the question is handled before every other home screen input, and never follows to another screen",
   0 < at(u, "\tif (screen != SCR_HOME)\n\t\thome_quit.open = 0;") < at(u, "if (screen == SCR_HOME && home_quit.open)") < at(u, "if (screen == SCR_HOME && home_ask)"))
ok("X17 the question is drawn, with Stay and Quit, and says how to leave it",
   '\tif (home_quit.open)\n\t{' in sc and 'text_centre(F_BOLD, 320, 168, 0, INK, "Quit Prism?");' in sc
   and 'two_buttons(236, home_quit.quit, "Stay", "Quit", INK);' in sc and "Circle: back to Prism." in sc)
ok("X18 the screen is drawn again when the question changes, and the face's bar knows the home screen is busy",
   "(unsigned)(home_quit.open * 2 + home_quit.quit)" in sc and "return screen == SCR_HOME && !cont_open && !home_ask && !home_quit.open;" in sc)
# ---- 0.98 final5: the cancel only where it is true (launch.c launch_own, cancel_win.h cancel_win_open) ----
OPEN = "if (!cancel_win_open(cancel_ask, spawn.ps2, spawn.self[0] != 0))\n\t{\n\t\tcancel_log_none(mnt, seen);\n\t\treturn 0;"
ASK = "\tcancel_ask = launch_own(plat, g);"
ok("X30 the window asks first whether the cancel was offered and the start is still Prism's own, before its first look, its log line and any undo",
   0 < at(w, OPEN) < at(w, "for (t = 0; t < cancel_win_steps(); t++)") and at(w, OPEN) < at(w, "cancel_log(") and w.count("cancel_win_open(") == 1)
ok("X31 the mount's screen offers Circle only when the start will be Prism's own; the other form is 0.97's line",
   '\tif (cancel_ask)\n\t\tprogress(g, "STARTING", g->shown, 0.3f, g->kind == 4 ? "The disc in the drive. Circle: cancel" : "Mounting the game. Circle: cancel");\n'
   '\telse\n\t\tprogress(g, "STARTING", g->shown, 0.3f, g->kind == 4 ? "The disc in the drive" : "Mounting the game");' in m)
ok("X32 that is asked once per start, of launch.c, after the card step and before the mount's screen; nothing else sets it",
   m.count("launch_own(") == 1 and m.count("cancel_ask = ") == 1 and m.count("cancel_ask") == 5 and 0 < base < at(m, ASK) < mount < prep)
ln = body(m, "static void cancel_log_none(const unsigned *mnt, unsigned seen)")
ok("X34 a start with no window leaves one line too: the build's version, which no it was, no name and no path; both writers keep the file small",
   m.count("cancel_log_none(") == 2 and "APP_VERSION" in ln and "no window: %s (platform %d, hand-over %d, program %d)" in ln and "g->" not in ln and "path" not in ln
   and "FILE *f = cancel_log_open();" in ln and "FILE *f = cancel_log_open();" in lg and m.count("fopen(CANCEL_LOG") == 2)
la = src("launch.c")
lo = body(la, "int launch_own(int plat, const game_t *g)")
ok("X33 launch_own asks launch_prepare's own questions and touches nothing: no mount, no request, no exec, no file written",
   "if (plat != P_PS2 && plat != P_PS1)\n\t\treturn 0;" in lo
   and "if (plat == P_PS2 && chk.nonbc && ne_route(model_family(chk.model), chk.ne == NE_INSTALLED, g->kind, g->where, NULL) == NE_ROUTE_NE)\n\t\treturn ne_direct_ready();" in lo
   and la.count("if (plat == P_PS2 && chk.nonbc && ne_route(model_family(chk.model), chk.ne == NE_INSTALLED, g->kind, g->where, NULL) == NE_ROUTE_NE)") == 2
   and 'return plat == P_PS2 ? chk.ps2_ok != 0 : sysFsStat(PS1EMU, &st) == 0;' in lo
   and not any(x in lo for x in ("mount(", "request_play", "wm_poke", "_exec(", "fopen", "Unlink", "arm(", "ne_direct_prepare")))
# ---- item 23 ----
cp = src("cardpop.c")
ok("X19 cardpop.c takes its columns from cardpop.h", "#define INFO_W\tCARDPOP_INFO_W" in cp and "#define INFO_R\tCARDPOP_INFO_R" in cp
   and "#define NAME_W\tCARDPOP_NAME_W" in cp and "#define NAME_X\tCARDPOP_NAME_X" in cp)
print("i2324_text: %d checks, %d FAILED" % (checks, fails))
sys.exit(1 if fails else 0)
