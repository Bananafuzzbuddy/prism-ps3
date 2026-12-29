#!/usr/bin/env python3
"""0.99, the PS2's second card slot: do the tests notice a mistake? Two halves.

1. Text checks of the wiring no host program runs (src/screens.c, src/screens.h, src/main.c: the game page's row, its
   two buttons, what main.c does with them) and of three places the run tests cannot hold from outside (card_pick
   readies slot 2 before EVERY "go on" return, ps2cap.c's apply has no early return left, the 32 MB rule is asked with
   the same call as slot 1's list). A text check proves the lines are there and in order, not that a console runs them.
2. Planted mistakes: each is put into a copy of src; card2_test.sh (the run tests) or the text checks must then fail.

    python3 host/card2_mutants.py [SRC_DIR]          the text checks; exit code = failed checks
    python3 host/card2_mutants.py --plants           every planted mistake must be caught; exit code = not caught
"""
import os, sys, tempfile, shutil, subprocess
HERE = os.path.dirname(os.path.abspath(__file__))
FILES = ('screens.c', 'screens.h', 'main.c', 'cardpick.c', 'ps2cap.c', 'card2.h', 'ne_direct.c')


def rd(src, n):
    return open(os.path.join(src, n), encoding='utf-8', errors='replace', newline='').read().replace('\r\n', '\n')


def body(text, head):
    """a function's text from its head line to the first line that is only a closing brace"""
    a = text.find(head)
    if a < 0:
        return ''
    b = text.find('\n}\n', a)
    return text[a:b + 3] if b >= 0 else ''


def run(src, quiet=False):
    SC, SH, M, C, P, H, ND = (rd(src, n) for n in FILES)
    fails = [0]; n = [0]

    def ok(what, good):
        n[0] += 1
        if not good:
            fails[0] += 1
            if not quiet:
                print('FAIL', what)

    # the game page (screens.c)
    row1 = SC.find('pg_add(PR_CARD, "MEMORY CARD", "Card, slot 1", v, gs_game_get(g, "card", w, sizeof w), NULL);')
    txt2 = SC.find('const int own = card2_row_text(g, v, sizeof v);')
    row2 = SC.find('pg_add(PR_CARD2, "MEMORY CARD", "Card, slot 2", v, own, NULL);')
    srv = SC.find('pg_add(PR_SERVER, "ONLINE", "Server"')
    ok('screens.c: the slot 2 row is added once, with the text card2_row_text gives and its "chosen" answer', SC.count('pg_add(PR_CARD2,') == 1 and 0 <= txt2 < row2)
    ok('screens.c: it stands right under slot 1\'s row and above the Server row', 0 <= row1 < txt2 < row2 < srv)
    ok('screens.c: it is added only where slot 1\'s own row can be chosen (PS2 cards on the hard disk)',
       row2 >= 0 and SC.rfind('if (!card_have_32())', 0, row2) >= 0 and SC.rfind('\t\telse\n\t\t{\n', 0, row2) > SC.rfind('if (!card_have_32())', 0, row2)
       and SC.find('\n\t\t}\n', row1, row2) < 0)
    ok('screens.c: PR_CARD2 is a row type of its own (0.99 test 7: PR_LAG stands behind it)', 'PR_RESET, PR_PATCHES, PR_VIDEO, PR_CARD2, PR_LAG };' in SC)
    ok('screens.c: X on the row asks for the popup', '\tcase PR_CARD2:\n\t\treturn DO_CARD2_ROW;\n' in SC and SC.count('DO_CARD2_ROW') == 1)
    ok('screens.c: Triangle on the row asks for the default, and only on that row', 't == PR_CARD2 ? DO_CARD2_DEF :' in SC and SC.count('DO_CARD2_DEF') == 1)
    ok('screens.c: slot 1\'s row still answers with its own two actions',
       't == PR_CARD ? DO_CARD_DEF :' in SC and '\tcase PR_CARD:\n\t\treturn DO_CARD_ROW;\n' in SC)
    ok('screens.c: the line under the page says what the row does', ': t == PR_CARD2 ? "X chooses the card for the PS2\'s second slot. Triangle: the XMB\'s card again."' in SC)
    ok('screens.h: the two actions exist, after the old ones (no old number moves)', 'DO_SERVER_ROW, DO_SERVER_DEF,' in SH and 'DO_CARD2_ROW, DO_CARD2_DEF };' in SH
       and SH.find('DO_CARD2_ROW') > SH.find('DO_SERVER_DEF'))
    # main.c
    blk = M.find('act == DO_CARD_DEF || act == DO_SERVER_ROW || act == DO_SERVER_DEF\n\t\t\t|| act == DO_CARD2_ROW || act == DO_CARD2_DEF)')
    a_row = M.find('\t\t\t\telse if (act == DO_CARD2_ROW)\n\t\t\t\t{\n\t\t\t\t\tint r = card2_choose(g);')
    a_def = M.find('\t\t\t\telse if (act == DO_CARD2_DEF)\n\t\t\t\t\tsnprintf(m, sizeof m, gs_game_set(g, "card2", NULL) ?')
    rst = M.find('const int bad = gs_game_reset(g);')
    ok('main.c: both actions reach the game page\'s branch', blk >= 0)
    ok('main.c: X opens card2_choose for the chosen game', 0 <= blk < a_row and M.count('card2_choose(') == 1)
    ok('main.c: Triangle takes the game\'s card2 setting away, nothing else', 0 <= blk < a_def and M.count('gs_game_set(g, "card2", NULL)') == 1)
    ok('main.c: neither falls through to "Reset the game\'s settings"', 0 <= a_row < a_def < rst and M.count('else if (act == DO_CARD2_') == 2)
    ok('main.c: slot 1\'s Triangle still takes only "card" away', 'gs_game_set(g, "card", NULL) ? "Could not save the choice." : "The card is asked for at its next start."' in M)
    ok('card2.h: the key main.c writes is the key the start reads', '#define CARD2_KEY\t"card2"' in H and '#define CARD2_NONE\t"none"' in H)
    # cardpick.c: the start
    cp = body(C, '\nint card_pick(const game_t *g)\n{')
    ok('cardpick.c: card_pick is there', cp != '')
    ok('cardpick.c: slot 2 is set back to the XMB\'s right after slot 1 is, before anything can return',
       0 < cp.find('ps2cap_card_set("");') < cp.find('ps2cap_card2_set(C2_XMB, NULL);') < cp.find('return'))
    ok('cardpick.c: every "go on" return of card_pick readies slot 2 first (three of them)',
       cp.count('return 0;') == 3 and cp.count('card2_ready(g);') == 3
       and all(cp.rfind('card2_ready(g);', 0, i) > max(cp.rfind('return', 0, i), cp.rfind('ps2cap_card_set(', 0, i))
               for i in [j for j in range(len(cp)) if cp.startswith('return 0;', j)]))
    ok('cardpick.c: "not now" returns without touching slot 2 again', cp.count('return -1;') == 1 and 'card2_ready' not in cp[cp.find('sel = cp_sheet(g, sel);'):cp.find('return -1;')])
    ok('cardpick.c: slot 2 is readied after slot 1\'s card is handed over', 0 < cp.find('ps2cap_card_set(cp[sel].file);') < cp.rfind('card2_ready(g);'))
    rule = ('card32_for_start(chk.nonbc, chk.hen, chk.ne, ne_prism_exact(),\n'
            '\t\tne_route(model_family(chk.model), 1, g->kind, g->where, NULL) == NE_ROUTE_NE)')
    ok('cardpick.c: slot 2 asks the 32 MB rule with the same call as slot 1\'s list', C.replace('\t\t\t\tne_route', '\t\tne_route').count(rule) == 2)
    rdy = body(C, '\nstatic void card2_ready(const game_t *g)\n{')
    ok('cardpick.c: card2_ready writes nothing to the game\'s settings and nothing to a card',
       rdy != '' and 'gs_game_set' not in rdy and 'net_to_part' not in rdy and 'server_to_card' not in rdy and 'dp_apply' not in rdy)
    # ps2cap.c: the apply
    ap = body(P, '\nint ps2cap_card_apply(u8 *blk, const char *who, void (*say)(const char *fmt, ...))\n{')
    ok('ps2cap.c: the apply is there', ap != '')
    ok('ps2cap.c: the apply has one return, its last line (slot 2 is reached whatever slot 1 did)', ap.count('return') == 1 and ap.rstrip().endswith('return r;\n}'))
    ok('ps2cap.c: slot 2 is written after slot 1', 0 < ap.find('ps2cap_card_put(blk, card1)') < ap.find('ps2cap_card2_put(blk, NULL)') < ap.find('ps2cap_card2_put(blk, card2)'))
    ok('ps2cap.c: both sends still go through the one apply', P.count('ps2cap_card_apply(') == 3)
    # the slim's route (ne_direct.c): its own send, the same apply, on the block before the start buffer is built from it
    nd_load, nd_apply, nd_build = ND.find('if (!load("send", blk))'), ND.find('ps2cap_card_apply(blk, "send", dlog);'), ND.find('ne_direct_build(blk, sec, send_buf);')
    ok('ne_direct.c: the netemu send applies the cards once, after the block is read and before the buffer is built',
       ND.count('ps2cap_card_apply(') == 1 and 0 <= nd_load < nd_apply < nd_build)

    # the page after a row's list has closed (Bananafuzzbuddy 12-26: the card had to be selected twice before the row changed)
    act = M.find('\t\t\tconst game_t *g = (const game_t *)ui_chosen();', blk if blk >= 0 else 0)
    stale = M.find('\t\t\t\tui_page_stale();', act if act >= 0 else 0)
    last = M.find('\t\t\tlast = buttons();', act if act >= 0 else 0)
    ok('screens.c: ui_page_stale marks the game page\'s rows for building again', '\nvoid ui_page_stale(void)\n{\n\tpg_dirty = 1;\n}\n' in SC)
    ok('screens.h declares it', 'void ui_page_stale(void);' in SH)
    ok('main.c: after every action of the game page (the lists of both card rows and of the Server row among them) the page is marked, once',
       0 <= blk < act < a_row < a_def < rst < stale < last and M.count('ui_page_stale();') == 1)
    ok('main.c: the mark is not inside one action\'s branch', stale >= 0 and M[stale - 1] == '\n' and M.rfind('\n\t\t\t\t}\n', 0, stale) + len('\n\t\t\t\t}\n') == stale)
    pp = SC.find('\t\tpatches_pick(g);')
    ok('screens.c: the page is marked right after the patches list closes, before the row returns',
       pp >= 0 and SC[pp:].split('\n')[1].startswith('\t\tui_page_stale();') and SC[pp:].split('\n')[2] == '\t\treturn DO_NOTHING;')

    if not quiet:
        print('card2 wiring: %d checks, %d failed' % (n[0], fails[0]))
    return fails[0]


T = '\t'
PLANTS = [
    # ---- the start (cardpick.c) ----
    ('cardpick.c', 'slot 2 is not readied when slot 1 was chosen in Prism',
     '\tcard2_ready(g);\t/* 0.99: slot 2, now that slot 1\'s card is known */\n', ''),
    ('cardpick.c', 'slot 2 is not readied when slot 1 is left to the XMB',
     '\t\tcard2_ready(g);\t/* 0.99: slot 2 has its own choice, whatever slot 1\'s is */\n', ''),
    ('cardpick.c', 'slot 2 is not readied on the third way out', '\t\t\tcard2_ready(g);\t/* 0.99 */\n', ''),
    ('cardpick.c', 'the last start\'s slot 2 choice is not cleared',
     '\tps2cap_card2_set(C2_XMB, NULL);\t/* 0.99: slot 2 as the XMB set it until card2_ready says otherwise */\n', ''),
    ('cardpick.c', 'slot 2 is held only against a card Prism chose, not against the XMB\'s slot 1 card', 's1[0] ? s1 : cp_xmb1', 's1'),
    ('cardpick.c', 'slot 2 is held against the XMB\'s slot 1 card even when Prism chose another', 's1[0] ? s1 : cp_xmb1', 'cp_xmb1[0] ? cp_xmb1 : s1'),
    ('cardpick.c', 'the 32 MB rule is not asked for slot 2 at a start', 'i >= 0 && cp_big[i] ? c2_big_no(g) : 0);\n\tfile', '0);\n\tfile'),
    ('cardpick.c', 'the 32 MB rule is asked of 8 MB cards too at a start', 'i >= 0 && cp_big[i] ? c2_big_no(g) : 0);\n\tfile', 'i >= 0 ? c2_big_no(g) : 0);\n\tfile'),
    ('cardpick.c', 'a card that is gone is handed to the start block', 'why = card2_why(want, i >= 0,', 'why = card2_why(want, 1,'),
    ('cardpick.c', 'a choice that cannot be used is handed over all the same', 'ps2cap_card2_set(card2_fallback(why), file);', 'ps2cap_card2_set(C2_FILE, file);'),
    ('cardpick.c', 'the line about slot 2 is gone at once', '\tprogress(g, "STARTING", g->shown, 0.23f, say);\n\tusleep(2500000);', '\tprogress(g, "STARTING", g->shown, 0.23f, say);'),
    ('cardpick.c', 'nothing is said when slot 2\'s choice cannot be used', '\tprogress(g, "STARTING", g->shown, 0.23f, say);\n', ''),
    ('cardpick.c', 'a start says the wrong reason (gone for the same card)', 'why == C2_SAME ? "Slot 2 is empty: %s is slot 1\'s card"', 'why == C2_BIG ? "Slot 2 is empty: %s is slot 1\'s card"'),
    ('cardpick.c', 'the XMB\'s row is taken for a card file at a start', '\tif (i >= 0 && !cp[i].file[0])\n\t\ti = -1;', '\tif (0)\n\t\ti = -1;'),
    ('cardpick.c', 'a start changes the saved slot 2 choice', '\tps2cap_card2_set(card2_fallback(why), file);\n', '\tps2cap_card2_set(card2_fallback(why), file);\n\tif (why != C2_OK)\n\t\tgs_game_set(g, CARD2_KEY, NULL);\n'),
    ('cardpick.c', 'the saved spelling is handed over, not the file\'s own', 'file = i >= 0 ? cp[i].file : want;', 'file = want;'),
    ('cardpick.c', 'a saved "the XMB\'s card" is not found by the lookup',
     'if (cp[i].file[0] ? !strcmp(cp[i].file, want) : !strcmp(want, "-"))', 'if (cp[i].file[0] && !strcmp(cp[i].file, want))'),
    ('cardpick.c', 'of two cards that differ in case alone the first in the list is taken',
     'if (cp[i].file[0] ? !strcmp(cp[i].file, want) : !strcmp(want, "-"))', 'if (cp[i].file[0] ? !strcasecmp(cp[i].file, want) : !strcmp(want, "-"))'),
    ('cardpick.c', 'slot 2 is readied on the "not now" way out too', '\t\tif (sel < 0)\n\t\t\treturn -1;\n\t\tif (!ask)', '\t\tif (sel < 0)\n\t\t{\n\t\t\tcard2_ready(g);\n\t\t\treturn -1;\n\t\t}\n\t\tif (!ask)'),
    # ---- the popup (cardpick.c) ----
    ('cardpick.c', 'a grey row can be chosen', 'if ((hit & PAD_CROSS) && !c2_rows[sel].grey)', 'if (hit & PAD_CROSS)'),
    ('cardpick.c', 'X on the XMB\'s card saves a dash', 'sel == cp_n - 1 ? NULL : cp[sel].file', 'sel == cp_n - 1 ? "-" : cp[sel].file'),
    ('cardpick.c', 'X on No card saves nothing', 'sel == cp_n ? CARD2_NONE :', 'sel == cp_n ? NULL :'),
    ('cardpick.c', 'X on a card saves the row above', ': cp[sel].file) ? -2 : 0;', ': cp[sel ? sel - 1 : 0].file) ? -2 : 0;'),
    ('cardpick.c', 'slot 1\'s card is not grey in the popup',
     's1 = !strcmp(want1, "-") || (!want1[0] && !groups) ? cp_xmb1 : want1[0] && strcmp(want1, "ask") ? want1 : "";', 's1 = "";'),
    ('cardpick.c', 'the popup greys the XMB\'s slot 1 card while slot 1 is not decided',
     's1 = !strcmp(want1, "-") || (!want1[0] && !groups) ? cp_xmb1 :', 's1 = !strcmp(want1, "-") || !want1[0] ? cp_xmb1 :'),
    ('cardpick.c', 'the popup offers the XMB\'s slot 1 card when nothing is saved and no start will ask',
     's1 = !strcmp(want1, "-") || (!want1[0] && !groups) ? cp_xmb1 :', 's1 = !strcmp(want1, "-") ? cp_xmb1 :'),
    ('cardpick.c', 'the popup counts no four-part card', '\tgroups = cp_scan(g, 0);\n\tif (cp_n <= 1)\n\t\treturn 1;\t/* no PS2 card on the hard disk */\n\tn = cp_n + 1;',
     '\tgroups = 0;\n\tcp_scan(g, 0);\n\tif (cp_n <= 1)\n\t\treturn 1;\t/* no PS2 card on the hard disk */\n\tn = cp_n + 1;'),
    ('ne_direct.c', 'the netemu send does not apply the cards', 'ps2cap_card_apply(blk, "send", dlog);', ';'),
    ('ne_direct.c', 'the netemu send applies the cards after the buffer was built',
     '\tps2cap_card_apply(blk, "send", dlog);\t/* 0.97 test: the 32 MB card\'s part (ps2cap.h) */\n\tne_direct_build(blk, sec, send_buf);\n',
     '\tne_direct_build(blk, sec, send_buf);\n\tps2cap_card_apply(blk, "send", dlog);\n'),
    # (not planted: "ask" taken for a card's name in the popup. No card file is called "ask", a file's name always ends
    #  in .VM2, so no row could turn grey by it: the run tests cannot and need not tell the two apart.)
    ('cardpick.c', 'the popup greys no 32 MB card', 'const int why = card2_why(cp[i].file, 1, s1, cp_big[i] ? bigno : 0);', 'const int why = card2_why(cp[i].file, 1, s1, 0);'),
    ('cardpick.c', 'the popup judges 8 MB cards by the 32 MB rule', 'const int why = card2_why(cp[i].file, 1, s1, cp_big[i] ? bigno : 0);', 'const int why = card2_why(cp[i].file, 1, s1, bigno);'),
    ('cardpick.c', 'a grey row does not say why', 'why == C2_SAME ? "slot 1\'s card" : why == C2_BIG ? card32_why(bigno)', 'why == C2_SAME ? "8 MB card" : why == C2_BIG ? "32 MB card"'),
    ('cardpick.c', 'the popup opens on the first row', '\tsel = cp_n - 1;\n\tif (card2_mode(want) == C2_EMPTY)', '\tsel = 0;\n\tif (card2_mode(want) == C2_EMPTY)'),
    ('cardpick.c', 'the popup does not open on the saved card', '\telse if (card2_mode(want) == C2_FILE && (i = cp_find(want)) >= 0 && i < cp_n - 1)\n\t\tsel = i;\n', ''),
    ('cardpick.c', 'the popup has no "No card" row', '\tn = cp_n + 1;\t/* the cards', '\tn = cp_n;\t/* the cards'),
    ('cardpick.c', 'the XMB\'s row shows the XMB\'s slot 1 card', 'cp_xmb2[0] ? cp_xmb2 : "as set at the XMB");\n\tsnprintf(c2_rows[cp_n].name', 'cp_xmb1[0] ? cp_xmb1 : "as set at the XMB");\n\tsnprintf(c2_rows[cp_n].name'),
    ('cardpick.c', 'the popup carries slot 1\'s title', '"Memory card for slot 2", g->shown', '"Memory card for this game", g->shown'),
    ('cardpick.c', 'a failed save is reported as saved', ': cp[sel].file) ? -2 : 0;', ': cp[sel].file) ? 0 : 0;'),
    ('cardpick.c', 'the popup opens with no card on the hard disk', '\tgroups = cp_scan(g, 0);\n\tif (cp_n <= 1)\n\t\treturn 1;\t/* no PS2 card on the hard disk */\n\tn = cp_n + 1;', '\tgroups = cp_scan(g, 0);\n\tn = cp_n + 1;'),
    ('cardpick.c', 'the row always says the default', '\treturn card2_mode(want) != C2_XMB;\n', '\treturn 0;\n'),
    ('cardpick.c', 'the row shows the file name with .VM2', '\tif (strlen(nm) > 4 && !strcasecmp(nm + strlen(nm) - 4, ".VM2"))\n\t\tnm[strlen(nm) - 4] = 0;\n\tpart = vmc_bank_part(nm, base, sizeof base);\n\tif (part > 0)\n\t\tsnprintf(out, (size_t)n, "%s part %d", base, part);\n\telse\n\t\tsnprintf(out, (size_t)n, "%s", nm);\n}\n\n/* at a start',
     '\tpart = vmc_bank_part(nm, base, sizeof base);\n\tif (part > 0)\n\t\tsnprintf(out, (size_t)n, "%s part %d", base, part);\n\telse\n\t\tsnprintf(out, (size_t)n, "%s", nm);\n}\n\n/* at a start'),
    ('cardpick.c', 'the row says "No card" for the XMB\'s card', '\tif (card2_mode(want) == C2_XMB)\n\t\tsnprintf(out, (size_t)n, "The XMB\'s card");', '\tif (card2_mode(want) == C2_XMB)\n\t\tsnprintf(out, (size_t)n, "No card");'),
    # ---- the rules (card2.h) ----
    ('card2.h', '"none" is taken for a card file', '!strcmp(saved, CARD2_NONE) ? C2_EMPTY : C2_FILE', '!strcmp(saved, CARD2_NONE) ? C2_FILE : C2_FILE'),
    ('card2.h', 'any setting means no card', '!strcmp(saved, CARD2_NONE) ? C2_EMPTY : C2_FILE', '!strcmp(saved, CARD2_NONE) ? C2_EMPTY : C2_EMPTY'),
    ('card2.h', 'the same card in another case goes into both slots', '!strcasecmp(file, slot1)', '!strcmp(file, slot1)'),
    ('card2.h', 'a card whose name only begins like slot 1\'s is refused', '!strcasecmp(file, slot1)', '!strncasecmp(file, slot1, strlen(file))'),
    ('card2.h', 'slot 1\'s own card: slot 2 as the XMB set it', 'why == C2_SAME ? C2_EMPTY : C2_XMB', 'why == C2_SAME ? C2_XMB : C2_XMB'),
    ('card2.h', 'a card that is gone empties slot 2', 'why == C2_SAME ? C2_EMPTY : C2_XMB', 'why == C2_SAME ? C2_EMPTY : C2_EMPTY'),
    ('card2.h', 'a card that is gone is not noticed', '\tif (!there)\n\t\treturn C2_GONE;\n', ''),
    ('card2.h', 'the 32 MB rule is said before "the same card"',
     '\tif (slot1 && slot1[0] && !strcasecmp(file, slot1))\n\t\treturn C2_SAME;\n\treturn big_no ? C2_BIG : C2_OK;',
     '\tif (big_no)\n\t\treturn C2_BIG;\n\tif (slot1 && slot1[0] && !strcasecmp(file, slot1))\n\t\treturn C2_SAME;\n\treturn C2_OK;'),
    ('card2.h', 'the 32 MB rule is not kept', 'return big_no ? C2_BIG : C2_OK;', 'return C2_OK;'),
    ('card2.h', 'the key is slot 1\'s', '#define CARD2_KEY\t"card2"', '#define CARD2_KEY\t"card"'),
    # ---- the name in the block (ps2cap_core.c) ----
    ('ps2cap_core.c', 'slot 1\'s own card is written into slot 2', '\tif (s1[0] && !strcasecmp(s1, file))\n\t\treturn 1;\n\tmemcpy(blk + 0x19E, file, l);', '\tmemcpy(blk + 0x19E, file, l);'),
    ('ps2cap_core.c', 'slot 2\'s name is written into slot 1\'s field', '\tmemcpy(blk + 0x19E, file, l);\n\treturn 0;\n}', '\tmemcpy(blk + 0x11E, file, l);\n\treturn 0;\n}'),
    ('ps2cap_core.c', '"no card" leaves the XMB\'s card in slot 2', '\tif (!l)\n\t{\n\t\tmemset(blk + 0x19E, 0, 0x80);\n\t\treturn 0;\n\t}', '\tif (!l)\n\t\treturn 0;'),
    ('ps2cap_core.c', 'slot 1\'s own card: the old slot 2 name stays', '\tmemset(blk + 0x19E, 0, 0x80);\n\tif (s1[0] && !strcasecmp(s1, file))\n\t\treturn 1;', '\tif (s1[0] && !strcasecmp(s1, file))\n\t\treturn 1;\n\tmemset(blk + 0x19E, 0, 0x80);'),
    ('ps2cap_core.c', 'a new name is written over the old one without clearing it', '\tmemset(blk + 0x19E, 0, 0x80);\n\tif (s1[0] && !strcasecmp(s1, file))\n\t\treturn 1;', '\tif (s1[0] && !strcasecmp(s1, file))\n\t{\n\t\tmemset(blk + 0x19E, 0, 0x80);\n\t\treturn 1;\n\t}'),
    ('ps2cap_core.c', 'a name with a slash is taken for slot 2',
     '\tif (l >= 0x80 || strchr(file, \'/\') || !strcmp(file, ".") || !strcmp(file, ".."))\n\t\treturn -1;\n\tfor (i = 0; i < l; i++)\n\t\tif ((u8)file[i] < 0x20 || (u8)file[i] > 0x7E)\n\t\t\treturn -1;\n\tmemcpy(s1,',
     '\tif (l >= 0x80 || !strcmp(file, ".") || !strcmp(file, ".."))\n\t\treturn -1;\n\tfor (i = 0; i < l; i++)\n\t\tif ((u8)file[i] < 0x20 || (u8)file[i] > 0x7E)\n\t\t\treturn -1;\n\tmemcpy(s1,'),
    ('ps2cap_core.c', 'a name that fills the whole field is taken for slot 2',
     '\tif (l >= 0x80 || strchr(file, \'/\') || !strcmp(file, ".") || !strcmp(file, ".."))\n\t\treturn -1;\n\tfor (i = 0; i < l; i++)\n\t\tif ((u8)file[i] < 0x20 || (u8)file[i] > 0x7E)\n\t\t\treturn -1;\n\tmemcpy(s1,',
     '\tif (l > 0x80 || strchr(file, \'/\') || !strcmp(file, ".") || !strcmp(file, ".."))\n\t\treturn -1;\n\tfor (i = 0; i < l; i++)\n\t\tif ((u8)file[i] < 0x20 || (u8)file[i] > 0x7E)\n\t\t\treturn -1;\n\tmemcpy(s1,'),
    ('ps2cap_core.c', 'a control character is taken for slot 2',
     '\t\tif ((u8)file[i] < 0x20 || (u8)file[i] > 0x7E)\n\t\t\treturn -1;\n\tmemcpy(s1,', '\t\tif ((u8)file[i] > 0x7E)\n\t\t\treturn -1;\n\tmemcpy(s1,'),
    ('ps2cap_core.c', 'slot 1\'s put no longer empties a slot 2 that holds the same card', '\tif (s2[0] && !strcasecmp(s2, file))\n\t{\n\t\tmemset(blk + 0x19E, 0, 0x80);\n\t\treturn 1;\n\t}', '\tif (s2[0] && !strcasecmp(s2, file))\n\t\treturn 1;'),
    # ---- the apply (ps2cap.c) ----
    ('ps2cap.c', 'slot 2 is skipped when slot 1 was not chosen in Prism', '\tif (!card1[0])\n\t\tr = 0;\n\telse if (!vmc_has(card1))', '\tif (!card1[0])\n\t\treturn 0;\n\telse if (!vmc_has(card1))'),
    ('ps2cap.c', 'slot 2 is skipped when slot 1\'s card is gone', 'slot 1 left as the XMB set it", who, card1);\n\t\tr = -1;', 'slot 1 left as the XMB set it", who, card1);\n\t\treturn -1;'),
    ('ps2cap.c', '"no card" is not written to the block', '\t\tps2cap_card2_put(blk, NULL);\n', ''),
    ('ps2cap.c', 'a card that is gone is written into slot 2', '\telse if (card2_do == C2_FILE && !vmc_has(card2))', '\telse if (0)'),
    ('ps2cap.c', 'slot 2\'s file is never written', '\t\tconst int r2 = ps2cap_card2_put(blk, card2);', '\t\tconst int r2 = 0;'),
    ('ps2cap.c', 'slot 2 is written before slot 1',
     '\tif (!card1[0])\n\t\tr = 0;\n\telse if (!vmc_has(card1))', '\tif (card2_do == C2_FILE && vmc_has(card2))\n\t\tps2cap_card2_put(blk, card2);\n\tcard2_do = C2_XMB;\n\tif (!card1[0])\n\t\tr = 0;\n\telse if (!vmc_has(card1))'),
    ('ps2cap.c', 'a file choice without a name is kept as one', 'card2_do = mode == C2_FILE && (!file || !file[0]) ? C2_XMB : mode;', 'card2_do = mode == C2_FILE && !file ? C2_XMB : mode;'),
    ('ps2cap.c', '"no card" keeps the name of the choice before', 'snprintf(card2, sizeof card2, "%s", card2_do == C2_FILE ? file : "");', 'if (card2_do == C2_FILE)\n\t\tsnprintf(card2, sizeof card2, "%s", file);\n\tcard2_do = card2[0] && mode != C2_XMB ? C2_FILE : mode;'),
    ('ps2cap.c', 'the log does not say that slot 2 was left empty', 'say("%s: slot 2: %s is slot 1\'s card too: slot 2 left EMPTY", who, card2);', 'say("%s: slot 2 = %s (the card chosen in Prism)", who, card2);'),
    ('ps2cap.c', 'the apply returns slot 2\'s answer', '\t\tconst int r2 = ps2cap_card2_put(blk, card2);\n', '\t\tconst int r2 = ps2cap_card2_put(blk, card2);\n\n\t\tr = r2;\n'),
    # ---- the page and main.c (text checks) ----
    ('screens.c', 'the slot 2 row is not on the page', '\t\t\t\tpg_add(PR_CARD2, "MEMORY CARD", "Card, slot 2", v, own, NULL);\n', '\t\t\t\t(void)own;\n'),
    ('screens.c', 'the slot 2 row shows slot 1\'s text', 'const int own = card2_row_text(g, v, sizeof v);', 'const int own = (card_row_text(g, v, sizeof v), 0);'),
    ('screens.c', 'the slot 2 row is added as a slot 1 row', 'pg_add(PR_CARD2, "MEMORY CARD", "Card, slot 2"', 'pg_add(PR_CARD, "MEMORY CARD", "Card, slot 2"'),
    ('screens.c', 'X on the slot 2 row opens slot 1\'s popup', '\tcase PR_CARD2:\n\t\treturn DO_CARD2_ROW;\n', '\tcase PR_CARD2:\n\t\treturn DO_CARD_ROW;\n'),
    ('screens.c', 'X on the slot 2 row does nothing', '\tcase PR_CARD2:\n\t\treturn DO_CARD2_ROW;\n', ''),
    ('screens.c', 'Triangle on the slot 2 row resets slot 1', 't == PR_CARD2 ? DO_CARD2_DEF :', 't == PR_CARD2 ? DO_CARD_DEF :'),
    ('screens.c', 'Triangle on slot 1\'s row resets slot 2', 't == PR_CARD ? DO_CARD_DEF : t == PR_CARD2', 't == PR_CARD ? DO_CARD2_DEF : t == PR_CARD2'),
    ('screens.c', 'the line under the page is slot 1\'s', '\t\t: t == PR_CARD2 ? "X chooses the card for the PS2\'s second slot. Triangle: the XMB\'s card again."\n', ''),
    ('screens.c', 'PR_CARD2 has the number of another row', 'PR_RESET, PR_PATCHES, PR_VIDEO, PR_CARD2, PR_LAG };', 'PR_RESET, PR_PATCHES, PR_VIDEO, PR_CARD2 = PR_CARD, PR_LAG = 13 };'),
    ('screens.h', 'the new actions push the old ones to other numbers',
     '\tDO_PSPL_DEF, DO_CARD_ROW, DO_GS_RESET, DO_CARD_DEF, DO_SERVER_ROW, DO_SERVER_DEF,', '\tDO_CARD2_ROW_, DO_PSPL_DEF, DO_CARD_ROW, DO_GS_RESET, DO_CARD_DEF, DO_SERVER_ROW, DO_SERVER_DEF,'),
    ('main.c', 'the page is not marked after a list has closed (the row keeps the old value)', '\t\t\t\tui_page_stale();\t/* 0.99: a list drew', '\t\t\t\t/* 0.99: a list drew'),
    ('main.c', 'the page is marked only when there is something to say', '\t\t\t\tif (m[0])\n\t\t\t\t\tui_say(m);\n\t\t\t}\n\t\t\tlast = buttons();\n\t\t}\n\t\telse if (act == DO_COV_DEL',
     '\t\t\t\tif (m[0])\n\t\t\t\t{\n\t\t\t\t\tui_page_stale();\n\t\t\t\t\tui_say(m);\n\t\t\t\t}\n\t\t\t}\n\t\t\tlast = buttons();\n\t\t}\n\t\telse if (act == DO_COV_DEL'),
    ('main.c', 'the page is marked only after a Reset', 'snprintf(m, sizeof m, bad ? "Could not remove its settings." : "Its settings are back to the defaults.");\n\t\t\t\t}\n\t\t\t\tui_page_stale();',
     'snprintf(m, sizeof m, bad ? "Could not remove its settings." : "Its settings are back to the defaults.");\n\t\t\t\t\tui_page_stale();\n\t\t\t\t}\n\t\t\t\t(void)0;'),
    ('screens.c', 'marking the page does nothing', 'void ui_page_stale(void)\n{\n\tpg_dirty = 1;\n}', 'void ui_page_stale(void)\n{\n\tpg_dirty = 0;\n}'),
    ('screens.c', 'the patches row is not built again after its list', '\t\tui_page_stale();\t/* 0.99: the row is built again now that the list is closed */\n', ''),
    ('screens.c', 'the patches row is marked before its list opens', '\t\tpatches_pick(g);\t/* its own popup loop, which draws this page under itself */\n\t\tui_page_stale();\t/* 0.99: the row is built again now that the list is closed */\n',
     '\t\tui_page_stale();\n\t\tpatches_pick(g);\t/* its own popup loop, which draws this page under itself */\n'),
    ('main.c', 'the two actions never reach the game page\'s branch', '\n\t\t\t|| act == DO_CARD2_ROW || act == DO_CARD2_DEF)', ')'),
    ('main.c', 'X on the row opens slot 1\'s popup', 'int r = card2_choose(g);', 'int r = card_choose(g);'),
    ('main.c', 'Triangle on the row takes slot 1\'s choice away', 'gs_game_set(g, "card2", NULL) ?', 'gs_game_set(g, "card", NULL) ?'),
    ('main.c', 'Triangle on the row resets all of the game\'s settings',
     '\t\t\t\telse if (act == DO_CARD2_DEF)\n\t\t\t\t\tsnprintf(m, sizeof m, gs_game_set(g, "card2", NULL) ? "Could not save the choice." : "Slot 2: the card the XMB set.");\n', ''),
]


def plants(src):
    sh = os.path.join(HERE, 'card2_test.sh')
    env = dict(os.environ)
    if run(src, quiet=True):
        print('the unchanged source fails the text checks: no mistakes planted'); return 1
    if subprocess.run(['bash', sh], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode:
        print('the unchanged source fails card2_test.sh: no mistakes planted'); return 1
    missed = broken = 0
    for f, name, old, new in PLANTS:
        d = tempfile.mkdtemp(prefix='card2mut_')
        try:
            shutil.rmtree(d)
            shutil.copytree(src, d, ignore=shutil.ignore_patterns('*.o', '*.d', '*.elf', '*.self'))
            p = os.path.join(d, f)
            raw = open(p, 'rb').read()
            crlf = b'\r\n' in raw
            s = raw.decode('utf-8', errors='surrogateescape').replace('\r\n', '\n')
            if s.count(old) != 1:
                broken += 1; print('NOT PLANTED  %s (text found %d times)' % (name, s.count(old))); continue
            s = s.replace(old, new)
            if crlf:
                s = s.replace('\n', '\r\n')
            open(p, 'wb').write(s.encode('utf-8', errors='surrogateescape'))
            text = run(d, quiet=True)
            env['CARD2_SRC'] = d
            env['CARD2_PB'] = os.path.join(d, '_b')
            rc = subprocess.run(['bash', sh], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode
            if rc == 99 and not text:
                broken += 1; print('DID NOT BUILD  ' + name)
            elif rc or text:
                print('caught (%s)  %s' % ('run and text' if rc and rc != 99 and text else 'run' if rc and rc != 99 else 'text', name))
            else:
                missed += 1; print('NOT CAUGHT   ' + name)
        finally:
            shutil.rmtree(d, ignore_errors=True)
    print('card2 planted mistakes: %d, not caught: %d, not planted or not built: %d' % (len(PLANTS), missed, broken))
    return missed + broken


if __name__ == '__main__':
    a = [x for x in sys.argv[1:] if x != '--plants']
    src = a[0] if a else os.path.join(HERE, '..', 'src')
    sys.exit(plants(src) if '--plants' in sys.argv else run(src))
