"""0.98 items 23 / 24: planted mistakes in the staged sources, each run against host/i2324_test.sh. Run INSIDE WSL from
the tree's root:   python3 host/i2324_mut.py [ID ...]
The clean tree first: abort unless it passes. A KILL needs a test's own FAIL line and no BROKEN line; a plant that does
not build is BROKEN and counts as a miss. The output goes to a file and is read from there."""
import glob
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HOST = os.path.join(ROOT, "host")
SRC = os.path.join(ROOT, "src")
WORK = os.path.expanduser("~/prism_i23_mut")
BASE = os.path.join(WORK, "base")
CFILES = ["cardpop.c", "main.c", "cardpick.c", "screens.c", "launch.c"]

SCR = "\treturn chosen && text_px > room_px;"
MQ = "\t\t\tmarquee(F_SMALL, INFO_R - INFO_W, y + 3, INFO_W, 0, ic, e->info, mt);"
GS = "\t*quiet = (now & mask) ? 0 : *quiet + 1;"
GR = "\treturn *quiet >= CANCEL_GUARD_MS / LAUNCH_CANCEL_STEP_MS || *n >= CANCEL_GUARD_MAX_MS / LAUNCH_CANCEL_STEP_MS;"
TK = "\tint good = p->have && game && !strcmp(p->game, game) && p->sel >= 0 && p->sel < rows && (int)strlen(p->want) < n;"
WIN = "\tif (r == 0 && launch_cancel_window(g, &cancel_last, cancel_seen, cancel_mnt))\n\t\treturn 0;\t/* 0.98: Circle */\n"
BASEL = "\tcancel_was = buttons();\t/* 0.98 final: after the card step, before the mount: a Circle that goes down from here on cancels */\n"
MNT = "\tprogress(g, \"STARTING\", g->shown, 0.3f, g->kind == 4 ? \"The disc in the drive. Circle: cancel\" : \"Mounting the game. Circle: cancel\");\n"
ARM = "\tcancel_mnt[1] = (unsigned)busy_watch_start(cancel_was);\t/* and the mount is watched (busy.c): a tap inside it counts */\n\tt_mount = tb();\n"
STOP = "\tcancel_seen = busy_watch_stop(&cancel_last, &cancel_mnt[2]);\t/* on every way out of the mount, before anything else reads the pad */\n"
HIT = "\t\tif (cancel_win_seen(seen, PAD_CIRCLE) || cancel_win_step(was, now, PAD_CIRCLE))"
SLP = "\t\tusleep(cancel_win_sleep_us((tb() - t0) * 1000000ULL / TB_HZ, t));"
PREP = "\tr = launch_prepare(plat, g, &spawn, why, sizeof(why));\n"
PICK = "\tif (plat == P_PS2 && (chk.nonbc || g->kind != 4 || chk.ps2_ok) && card_pick(g) != 0)\n"
WFOR = "\tfor (t = 0; t < cancel_win_steps(); t++)\n\t{\n\t\tunsigned now;\n"
OPENW = "\tif (!cancel_win_open(cancel_ask, spawn.ps2, spawn.self[0] != 0))\n"
ASKM = "\tif (cancel_ask)\n\t\tprogress("
ASKL = "\tcancel_ask = launch_own(plat, g);"
ASKF = ASKL + "\t/* final5: asked once, here: the mount's screen and the window both go by it */\n"
MNTB = ("\tif (cancel_ask)\n\t" + MNT + "\telse\n\t\tprogress(g, \"STARTING\", g->shown, 0.3f, g->kind == 4 ? \"The disc in the drive\" : \"Mounting the game\");"
        "\t/* final5: handed over inside the mount: no cancel is offered (cancel_win.h) */\n")
OWN1 = "\tif (plat != P_PS2 && plat != P_PS1)\n\t\treturn 0;\n"
OWN2 = "\t\treturn ne_direct_ready();\n"
OWN3 = "\t\treturn plat == P_PS2 ? chk.ps2_ok != 0 : sysFsStat(PS1EMU, &st) == 0;\n"
COM = "\tif (r == 0)\n\t\tcard_pick_commit(g);\t/* 0.98 item 24: the card's network writes, only now that the start is not cancelled */\n"
NOTE = "\tif (cp[sel].file[0] && cp[sel].ok)\n\t\tcardpend_set(&cp_pend, g->path, sel, want);\n"
QC = "\tif (circle)\n\t{\n\t\tq->open = 0;\n\t\treturn 0;\n\t}\n"
QX = "\tif (cross)\n\t{\n\t\tq->open = 0;\n\t\treturn q->quit;\n\t}\n"

# (id, file, old, new, why). Each old must occur exactly once.
MUTANTS = [
    # ---- item 23 ----
    ("A1", "cardpop.h", SCR, "\treturn 0 && chosen && text_px > room_px;", "23: the info never scrolls (as 1b)"),
    ("A2", "cardpop.h", SCR, "\treturn text_px > room_px;", "23: rows that are not chosen scroll too"),
    ("A3", "cardpop.h", SCR, "\treturn chosen && text_px + room_px > 0;", "23: text that fits is scrolled"),
    ("A4", "cardpop.h", SCR, "\treturn chosen && text_px >= room_px;", "23: text exactly as wide as the column scrolls"),
    ("A5", "cardpop.c", MQ, MQ.replace("y + 3, INFO_W,", "y + 3, NAME_W,"), "23: the info scrolls in a window as wide as the name column"),
    ("A6", "cardpop.c", MQ, MQ.replace("INFO_R - INFO_W, y", "NAME_X, y"), "23: the info scrolls on top of the name"),
    ("A7", "cardpop.c", MQ, MQ.replace("marquee(F_SMALL,", "marquee(F_BODY,"), "23: the scrolling info in the big font"),
    ("A8", "cardpop.c", MQ, MQ.replace("e->info, mt);", "e->info, 0);"), "23: the info's marquee never moves"),
    ("A9", "cardpop.c", MQ, MQ.replace("y + 3, INFO_W", "y, INFO_W"), "23: the scrolling info 3 px too high"),
    ("A10", "cardpop.c", "\t\tif (cardpop_info_scrolls(on, text_w(F_SMALL, e->info, 0), INFO_W))",
     "\t\tif (cardpop_info_scrolls(on, text_w(F_BODY, e->info, 0), INFO_W))", "23: measured in the wrong font"),
    ("A11", "cardpop.c", MQ, MQ.replace("0, ic, e->info", "0, DIM, e->info"), "23: the scrolling info loses its colour"),
    ("A12", "cardpop.c", "e->grey ? DIM : INK, e->name, mt);", "e->grey ? DIM : INK, e->name, 0);", "23: the name's marquee stops moving"),
    ("A13", "cardpop.c", "\t\tunsigned mt = on ? marquee_t(2, (unsigned)i, frame) : 0;", "\t\tunsigned mt = on ? marquee_t(2, 0u, frame) : 0;",
     "23: the clock does not start again when another row is chosen"),
    ("A14", "cardpop.c", "\t\t\ttext(F_SMALL, INFO_R - text_w(F_SMALL, t, 0), y + 3, ic, t);", "\t\t\ttext(F_SMALL, INFO_R - INFO_W, y + 3, ic, t);",
     "23: a short info is no longer right-aligned"),
    ("A15", "cardpop.h", "#define CARDPOP_INFO_W\t150", "#define CARDPOP_INFO_W\t170", "23: the info column runs under the name column"),
    # ---- item 24 (a) ----
    ("B1", "cancel_win.h", GS, "\t*quiet = *quiet + 1 + (int)((now & mask) & 0);", "24a: taps do not keep the guard up"),
    ("B2", "cancel_win.h", GS, "\t*quiet = (now | (mask & 0)) ? 0 : *quiet + 1;", "24a: any button keeps the guard up"),
    ("B3", "cancel_win.h", GS, "\t*quiet = (now & mask) ? *quiet + 1 : 0;", "24a: the guard counts while Circle is DOWN"),
    ("B4", "cancel_win.h", GR, "\treturn *quiet >= CANCEL_GUARD_MS / LAUNCH_CANCEL_STEP_MS || *n < 0;", "24a: no cap: a stuck Circle hangs Prism"),
    ("B5", "cancel_win.h", "#define CANCEL_GUARD_MS\t\t1000", "#define CANCEL_GUARD_MS\t\t0", "24a: no guard at all"),
    ("B6", "cancel_win.h", "#define CANCEL_GUARD_MS\t\t1000", "#define CANCEL_GUARD_MS\t\t250", "24a: a quarter second of quiet is enough"),
    ("B7", "cancel_win.h", "#define CANCEL_GUARD_MAX_MS\t6000", "#define CANCEL_GUARD_MAX_MS\t60000", "24a: the cap is a minute"),
    ("B8", "cancel_win.h", "\t*n += 1;", "\t*n += 0;", "24a: the looks are not counted (no cap)"),
    ("B9", "cancel_win.h", GR, GR.replace("*quiet >= CANCEL_GUARD_MS", "*quiet > CANCEL_GUARD_MS"), "24a: one look late"),
    ("B10", "main.c", "\t\t\t\t} while (!cancel_guard_step(&quiet, &looks, buttons(), PAD_CIRCLE));", "\t\t\t\t} while (0);", "24a: the guard is not run"),
    ("B11", "main.c", "} while (!cancel_guard_step(&quiet, &looks, buttons(), PAD_CIRCLE));", "} while (!cancel_guard_step(&quiet, &looks, buttons(), PAD_CROSS));",
     "24a: the guard watches Cross"),
    # ---- item 24 (b) ----
    ("C1", "cardpend.h", "\tcardpend_clear(p);\n\treturn good;", "\treturn good;", "24b: a note is used twice / kept for another game"),
    ("C2", "cardpend.h", TK, TK.replace("&& !strcmp(p->game, game) ", ""), "24b: the note is used for another game"),
    ("C3", "cardpend.h", TK, TK.replace("p->sel < rows", "p->sel <= rows"), "24b: a row past the end of the list is used"),
    ("C4", "cardpend.h", "\tcardpend_clear(p);\n\tif (!game", "\tif (!game", "24b: a note that could not be made leaves the old one"),
    ("C5", "cardpend.h", "strlen(game) >= sizeof p->game", "strlen(game) > sizeof p->game + 4096", "24b: a long path is not refused"),
    ("C6", "cardpend.h", TK, TK.replace("!strcmp(p->game, game)", "!strncmp(p->game, game, strlen(p->game))"), "24b: a game whose path starts the same gets the note"),
    ("C7", "cardpend.h", TK, TK.replace("(int)strlen(p->want) < n", "(int)strlen(p->want) < n + 4096"), "24b: the choice is copied into a buffer too small"),
    ("C8", "cardpend.h", "\tp->have = 1;", "\tp->have = 0;", "24b: nothing is ever noted: the card never gets its settings"),
    ("C9", "main.c", WIN + COM, COM + WIN, "24b: the card is written BEFORE the Circle window (as 1b)"),
    ("C10", "main.c", COM, "", "24b: the card is never written in a normal start"),
    ("C11", "main.c", "\t\t\tcard_pick_drop();\t/* 0.98 item 24: the card's network writes waited for this window: none now */\n", "",
     "24b: a cancel leaves the note"),
    ("C12", "main.c", "\tif (r != 0)\n\t\tcard_pick_drop();\t/* 0.98 item 24: not started: the card stays as it was */\n", "", "24b: a failed start leaves the note"),
    ("C13", "main.c", "\tcard_pick_commit(g);\t/* 0.98 item 24: OPL's start has no Circle window: written at once, as before */\n", "",
     "24b: OPL's start never writes the card"),
    ("C14", "cardpick.c", NOTE, "\tif (cp[sel].file[0] && cp[sel].ok)\n\t\tserver_to_card(g, sel);\n" + NOTE, "24b: card_pick still writes the server setting itself"),
    ("C15", "cardpick.c", NOTE, "\tcardpend_set(&cp_pend, g->path, sel, want);\n", "24b: a card that cannot be used is noted too"),
    ("C16", "cardpick.c", "\tcard_pick_drop();\t/* 0.98 item 24: a note from a start that did not happen is never used for this one */\n", "",
     "24b: card_pick does not forget an old note"),
    ("C17", "cardpick.c", "\tcardpend_clear(&cp_pend);\n}", "\t(void)cp_pend;\n}", "24b: card_pick_drop drops nothing"),
    # ---- 0.98 final (12-23): the Circle window starts from the buttons before the mount (the slim's D5) ----
    ("E1", "main.c", BASEL + ASKF + ARM + MNTB + PREP, ASKF + ARM + MNTB + PREP + BASEL, "D5: the buttons are taken after the mount again (a Circle pressed during the mount starts the game)"),
    ("E2", "main.c", WFOR, "\t*was = buttons();\n" + WFOR, "D5: the window takes its own start at its opening (as the build that failed)"),
    ("E3", "main.c", PICK, BASEL + PICK, "D5: taken before the card step too (twice)"),
    ("E4", "main.c", BASEL, "\tcancel_was = 0;\n", "D7: nothing is 'down from before': a Circle held from the list cancels"),
    ("E5", "main.c", HIT, HIT.replace("cancel_win_step(was, now,", "cancel_win_step(&now, now,"),
     "D5: the step never sees start()'s buttons: nothing cancels"),
    ("E6", "cancel_win.h", "#define LAUNCH_CANCEL_MS\t2500", "#define LAUNCH_CANCEL_MS\t1500", "D5: the window is 1.5 s again"),
    ("E7", "main.c", PICK + "\t\treturn 0;\t/* 0.97 test: which part of a 32 MB card the game sees (cardpick.h); Circle = not started */\n" + BASEL,
     BASEL + PICK + "\t\treturn 0;\t/* 0.97 test: which part of a 32 MB card the game sees (cardpick.h); Circle = not started */\n",
     "D5: taken before the card step (a Circle let go in the card sheet counts as held)"),
    # ---- 0.98 final (12-23): the mount is watched, the window is on the clock ----
    ("F1", "main.c", STOP, "\tcancel_last = cancel_was;\n\tcancel_seen = 0;\n\tcancel_mnt[2] = 0;\n", "D5: the watch is never read out: a tap in the mount starts the game"),
    ("F2", "main.c", ARM, ARM.replace("busy_watch_start(cancel_was)", "busy_watch_start(0)"), "D7: the watch starts with nothing down: a Circle held from the list cancels"),
    ("F3", "main.c", HIT, HIT.replace("cancel_win_seen(seen, PAD_CIRCLE) || ", ""), "D5: what the watch saw is not used"),
    ("F4", "main.c", PREP + STOP, PREP + "\tif (r != 0)\n\t\treturn 0;\n" + STOP, "D5: a failed mount leaves the watch on (the ticker keeps reading the pad)"),
    ("F5", "main.c", ARM + MNTB + PREP + STOP, MNTB + PREP + ARM + STOP, "D5: the watch starts after the mount"),
    ("F6", "main.c", SLP, "\t\tusleep(LAUNCH_CANCEL_STEP_MS * 1000);", "the window is counted in looks again: 3.3 s and more"),
    ("F7", "cancel_win.h", "\t*seen |= now & ~*was;", "\t*seen |= now;", "D7: the watch counts a held button as a press"),
    ("F8", "cancel_win.h", "\treturn (seen & mask) != 0;", "\treturn (seen | (mask & 0)) != 0;", "D5: X let go and pressed in the mount cancels"),
    ("F9", "cancel_win.h", "(unsigned)(due - elapsed_us);", "(unsigned)step;", "the sleep is a whole step after every look"),
    ("F10", "main.c", "\tcancel_log(mnt, last, seen, first, -1, t0);\n", "", "a start that was not cancelled leaves no log line"),
    ("F11", "main.c", MNT, MNT.replace(". Circle: cancel", ""), "the mount's screen does not say that Circle cancels"),
    ("F12", "main.c", "\tcancel_mnt[4] = cancel_was;\n", "\tcancel_mnt[4] = cancel_last;\n", "the log's 'before' is the mount's last look, not the look before the mount"),
    # ---- 0.98 final5: the cancel only where it is true ----
    ("G1", "main.c", OPENW, "\tif (0)\n", "the window opens for every start again (a PSP or PS3 start gets a false Cancelled)"),
    ("G2", "main.c", OPENW, OPENW.replace("spawn.ps2, spawn.self[0] != 0", "1, spawn.self[0] != 0"), "the window does not ask whether the PS2 hand-over is still to come"),
    ("G3", "main.c", OPENW, OPENW.replace("cancel_ask,", "1,"), "the window opens where the mount's screen did not offer the cancel"),
    ("G4", "main.c", ASKM, "\tif (1)\n\t\tprogress(", "the mount's screen offers the cancel on every start"),
    ("G5", "main.c", '"The disc in the drive" : "Mounting the game");', '"The disc in the drive. Circle: cancel" : "Mounting the game. Circle: cancel");', "the other mount screen offers the cancel too"),
    ("G6", "main.c", ASKL, "\tcancel_ask = plat == P_PS2 || plat == P_PS1;", "the offer goes by the platform alone (a start through the XMB is offered a cancel)"),
    ("G7", "main.c", ASKF, "", "the offer is never asked for (the last start's answer stands)"),
    ("G8", "cancel_win.h", "\treturn ask && (ps2 || self);", "\treturn ask && (ps2 || self || 1);", "cancel_win_open says yes after a hand-over"),
    ("G13", "main.c", "\t\tcancel_log_none(mnt, seen);\n", "", "a start with no window leaves no line"),
    ("G14", "main.c", "\tFILE *f = cancel_log_open();\n\n\tif (!f)\n\t\treturn;\n\tfprintf(f, \"v%s  pre %u ms  mount %u ms  watch %u looks %u  seen %04x  no window", "\tFILE *f = fopen(CANCEL_LOG, \"ab\");\n\n\tif (!f)\n\t\treturn;\n\tfprintf(f, \"v%s  pre %u ms  mount %u ms  watch %u looks %u  seen %04x  no window", "the no-window line grows the log without end"),
    ("G9", "launch.c", OWN1, "", "launch_own: a PSP or PS3 start is called Prism's own"),
    ("G10", "launch.c", OWN2, "\t\treturn 1;\n", "launch_own: a PS2 start through the XMB is called Prism's own"),
    ("G11", "launch.c", OWN3, "\t\treturn 1;\n", "launch_own: a disc the XMB starts is called Prism's own"),
    ("G12", "launch.c", OWN3, OWN3.replace("chk.ps2_ok != 0 : sysFsStat(PS1EMU, &st) == 0", "sysFsStat(PS1EMU, &st) == 0 : chk.ps2_ok != 0"), "launch_own: the two disc questions are swapped"),
    # ---- item 24 (c) ----
    ("D1", "home_quit.h", QC, QC.replace("\t\treturn 0;", "\t\treturn q->quit;"), "24c: Circle on the question quits Prism"),
    ("D2", "home_quit.h", QX, QX.replace("\t\treturn q->quit;", "\t\treturn 1;"), "24c: X on Stay quits"),
    ("D3", "home_quit.h", QX, QX.replace("\t\tq->open = 0;\n", ""), "24c: X does not close the question"),
    ("D4", "home_quit.h", QC, QC.replace("\t\tq->open = 0;\n", ""), "24c: Circle does not close the question"),
    ("D5", "home_quit.h", "\tq->quit = 1;\n}", "\tq->quit = 0;\n}", "24c: the question opens on Stay"),
    ("D6", "home_quit.h", "\tif (left_right)\n\t\tq->quit ^= 1;\n", "\tif (left_right & 0)\n\t\tq->quit ^= 1;\n", "24c: Left / Right do nothing"),
    ("D7", "home_quit.h", "\tif (!q->open)\n\t\treturn 0;\n", "", "24c: X quits with no question on the screen"),
    ("D8", "home_quit.h", QC + QX, QX + QC, "24c: X wins over Circle in the same frame"),
    ("D9", "home_quit.h", "\tq->open = 1;\n\tq->quit = 1;", "\tq->open = 0;\n\tq->quit = 1;", "24c: Circle on the home screen does nothing at all"),
    ("D10", "screens.c", "\t\t\thome_quit_ask(&home_quit);\t/* 0.98 item 24 (c): asked first; Circle alone never quits (home_quit.h) */\n\t\t\treturn DO_NOTHING;",
     "\t\t\treturn DO_QUIT;", "24c: Circle on the home screen quits at once (as 1b)"),
    ("D11", "screens.c", "\tif (screen != SCR_HOME)\n\t\thome_quit.open = 0;\t/* 0.98 item 24 (c): the question never follows to another screen */\n", "",
     "24c: the question follows to another screen"),
    ("D12", "screens.c", "return screen == SCR_HOME && !cont_open && !home_ask && !home_quit.open;", "return screen == SCR_HOME && !cont_open && !home_ask;",
     "24c: the face's bar thinks the home screen is free while the question is up"),
    ("D13", "screens.c", "\th = h * 131u + (unsigned)(home_quit.open * 2 + home_quit.quit);\t/* 0.98 item 24 (c) */\n", "", "24c: the screen is not drawn again when the question changes"),
]


def run_tests(src, tag):
    out = os.path.join(WORK, tag + ".txt")
    with open(out, "w") as f:
        subprocess.run(["bash", os.path.join(HOST, "i2324_test.sh"), src], stdout=f, stderr=subprocess.STDOUT)
    text = open(out, errors="replace").read().splitlines()
    fails = [x for x in text if x.startswith("FAIL")]
    # A genuine gcc build failure (the harness prints "BROKEN <name> build") means the plant never ran -> BROKEN, a miss.
    # A plant that BUILT and RAN and then aborted on a sanitizer error (ASan / UBSan / "runtime error" / SEGV) IS
    # detected: that is a kill (killed-by-crash), the standard mutation semantics (assertion-fail OR crash OR timeout =
    # killed), not BROKEN. Only a build failure is a miss now.
    build_broken = [x for x in text if "BROKEN" in x and "build" in x]
    crash = [x for x in text if "AddressSanitizer" in x or "UndefinedBehaviorSanitizer" in x or "runtime error" in x or "Segmentation" in x]
    if build_broken:
        return "BROKEN", build_broken
    if fails:
        return "KILLED", fails
    if crash:
        return "KILLED", crash
    return "SURVIVED", []


def main():
    want = sys.argv[1:]
    shutil.rmtree(WORK, ignore_errors=True)
    os.makedirs(BASE)
    for p in glob.glob(os.path.join(SRC, "*.h")) + [os.path.join(SRC, x) for x in CFILES]:
        shutil.copy(p, BASE)
    state, lines = run_tests(BASE, "clean")
    if state != "SURVIVED":
        print("ABORT: the clean tree does not pass:", state, lines[:5])
        return 2
    print("clean tree: passes (no FAIL, no BROKEN)")
    miss = n = 0
    for mid, fn, old, new, why in MUTANTS:
        if want and mid not in want:
            continue
        n += 1
        d = os.path.join(WORK, mid)
        shutil.copytree(BASE, d)
        p = os.path.join(d, fn)
        s = open(p, newline="", encoding="utf-8", errors="surrogateescape").read()
        crlf = "\r\n" in s
        if crlf:
            s = s.replace("\r\n", "\n")
        if s.count(old) != 1:
            print("%s BAD PLANT: pattern found %d times in %s" % (mid, s.count(old), fn))
            miss += 1
            continue
        s = s.replace(old, new)
        open(p, "w", newline="", encoding="utf-8", errors="surrogateescape").write(s.replace("\n", "\r\n") if crlf else s)
        state, lines = run_tests(d, mid)
        if state != "KILLED":
            miss += 1
        print("%s %s: %s | %d FAIL lines%s" % (mid, state, why, len(lines) if state == "KILLED" else 0, ": " + lines[0][:100] if lines else ""))
        shutil.rmtree(d, ignore_errors=True)
    print("items 23/24 plants: %d planted, %d killed, %d MISSED" % (n, n - miss, miss))
    return 1 if miss else 0


if __name__ == "__main__":
    sys.exit(main())
