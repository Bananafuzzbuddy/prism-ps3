#!/usr/bin/env python3
# 0.99: planted mistakes in the icon row (src/screens.c, src/settings.c) and the server list (src/dnsfind.c);
# host/ui_shots.inc's ui_bar_test / ui_dns_test must fail on
# every one. WSL: python3 host/ui_bar_mutants.py   (works on a copy of src in $HOME; the tree is not changed)
import os, shutil, subprocess, sys
H = os.path.dirname(os.path.abspath(__file__)); SRC = os.path.join(H, "..", "src")
W = os.path.expanduser("~/ui_bar_mut"); M = os.path.join(W, "src")
MUT = [
 ("Up does not light the row", "screens.c", "\t\t\tbar_on = 1;\n\t\t\treturn DO_NOTHING;", "\t\t\tbar_on = 0;\n\t\t\treturn DO_NOTHING;"),
 ("Left does not come round", "screens.c", "bar_sel = bar_sel ? bar_sel - 1 : BAR_N - 1;", "bar_sel = bar_sel ? bar_sel - 1 : 0;"),
 ("Right does not come round", "screens.c", "bar_sel = bar_sel < BAR_N - 1 ? bar_sel + 1 : 0;", "bar_sel = bar_sel < BAR_N - 1 ? bar_sel + 1 : BAR_N - 1;"),
 ("Circle on the row does not go back", "screens.c", "if (pressed & (PAD_DOWN | PAD_CIRCLE))\n\t\t\t\tbar_on = 0;", "if (pressed & PAD_DOWN)\n\t\t\t\tbar_on = 0;"),
 ("Down on the row does not go back", "screens.c", "if (pressed & (PAD_DOWN | PAD_CIRCLE))\n\t\t\t\tbar_on = 0;", "if (pressed & PAD_CIRCLE)\n\t\t\t\tbar_on = 0;"),
 ("Circle on the row goes on to the quit question", "screens.c", "if (pressed & (PAD_DOWN | PAD_CIRCLE))\n\t\t\t\tbar_on = 0;", "if (pressed & PAD_CIRCLE)\n\t\t\t{\n\t\t\t\tbar_on = 0;\n\t\t\t\thome_quit_ask(&home_quit);\n\t\t\t}\n\t\t\tif (pressed & PAD_DOWN)\n\t\t\t\tbar_on = 0;"),
 ("the other buttons act while the row is lit", "screens.c", "\t\t\t\t}\n\t\t\t}\n\t\t\treturn DO_NOTHING;\n\t\t}\n\t\tif (pressed & PAD_UP)", "\t\t\t\t}\n\t\t\t}\n\t\t\tif (!(pressed & (PAD_SELECT | PAD_SQUARE)))\n\t\t\t\treturn DO_NOTHING;\n\t\t}\n\t\tif (pressed & PAD_UP)"),
 ("the network icon opens the controllers page", "screens.c", "bar_sel == BAR_NET ? SET_GROUP_NET : SET_GROUP_PAD", "bar_sel == BAR_NET ? SET_GROUP_PAD : SET_GROUP_NET"),
 ("the card icon opens the settings", "screens.c", "\t\t\t\tif (bar_sel == BAR_CARD)\n\t\t\t\t{\n\t\t\t\t\tscreen = SCR_MC;", "\t\t\t\tif (0)\n\t\t\t\t{\n\t\t\t\t\tscreen = SCR_MC;"),
 ("the gear opens a short page", "screens.c", "\t\t\t\telse if (bar_sel == BAR_GEAR)\n\t\t\t\t\tui_open_settings();", "\t\t\t\telse if (0)\n\t\t\t\t\tui_open_settings();"),
 ("the nav number does not see the row", "screens.c", "h = h * 131u + (unsigned)(bar_on * 8 + bar_sel);", "h = h * 131u;"),
 ("the old way to the card tile lights nothing", "screens.c", "bar_on = tile == 4 || tile == 5;", "bar_on = 0;"),
 ("the old way to the settings tile lights the card", "screens.c", "bar_sel = tile == 4 ? BAR_CARD : BAR_GEAR;", "bar_sel = BAR_CARD;"),
 ("Up lights the first icon, not the one left last", "screens.c", "\t\t\tbar_on = 1;\n\t\t\treturn DO_NOTHING;", "\t\t\tbar_on = 1;\n\t\t\tbar_sel = 0;\n\t\t\treturn DO_NOTHING;"),
 ("the whole SETTINGS keeps the last short page", "settings.c", "#ifdef PRISM_HOME_BAR\n\tst_group = SET_GROUP_ALL;\n#endif\n\tst_sel = 0;", "\tst_sel = 0;"),
 ("NETWORK has the help row too", "settings.c", "return a == ACT_NETG || a == ACT_PATCH", "return a == ACT_HELP || a == ACT_NETG || a == ACT_PATCH"),
 ("NETWORK lacks the patch row", "settings.c", "return a == ACT_NETG || a == ACT_PATCH", "return a == ACT_NETG"),
 ("the webMAN row is on NETWORK with PS2 hardware", "settings.c", "(a == ACT_WMSC && chk.nonbc)", "(a == ACT_WMSC)"),
 ("the gear repeats every row", "settings.c", "\treturn !act_net(a) && !act_pad(a);", "\treturn 1;"),
 ("the gear repeats the controller rows", "settings.c", "\treturn !act_net(a) && !act_pad(a);", "\treturn !act_net(a);"),
 ("the gear repeats the network rows", "settings.c", "\treturn !act_net(a) && !act_pad(a);", "\treturn !act_pad(a);"),
 ("the gear's page shows only the short pages' rows", "settings.c", "\treturn !act_net(a) && !act_pad(a);", "\treturn act_net(a) || act_pad(a);"),
 ("CONTROLLERS lacks the picture size", "settings.c", "\t\t\t|| a == ACT_VIDEO\n", "\t\t\t|| 0\n"),
 ("CONTROLLERS lacks the pad fix", "settings.c", "a == ACT_USBHS || a == ACT_BT || a == ACT_CTLFIX", "a == ACT_USBHS || a == ACT_BT"),
 ("a short page opens on a row it does not show", "settings.c", "\tst_group = g == SET_GROUP_NET || g == SET_GROUP_PAD ? g : SET_GROUP_ALL;\n\tst_sel = act_of(0);", "\tst_group = g == SET_GROUP_NET || g == SET_GROUP_PAD ? g : SET_GROUP_ALL;\n\tst_sel = 0;"),
 ("Up and Down walk rows the page does not show", "settings.c", "\t\tif (act_shown(a))\n\t\t\tbreak;\n\t}\n\treturn a;", "\t\tbreak;\n\t}\n\treturn a;"),
 ("any group number is taken", "settings.c", "st_group = g == SET_GROUP_NET || g == SET_GROUP_PAD ? g : SET_GROUP_ALL;", "st_group = g == SET_GROUP_NET ? g : SET_GROUP_ALL;"),
 ("HOME has six tiles again", "screens.c", "int ui_home_tiles = 4;", "int ui_home_tiles = 6;"),
 # the NETWORK page's server list (src/dnsfind.c; ui_dns_test)
 ("NETWORK lacks the config row", "settings.c", "|| a == ACT_CFG\n", "|| a == -1\n"),
 ("NETWORK lacks the config address row", "settings.c", "|| a == ACT_CFGSRC", "|| a == -1"),
 ("X toggles the config setting with PS2 hardware", "settings.c", "if (!chk.nonbc)\n\t\t\t\tui_say(\"PS2 game configs work under netemu: PS3 models without PS2 hardware only.\");\n\t\t\telse if (chk.hen)\n\t\t\t\tui_say(\"PS2 game configs work under netemu: PS2 disc images do not start on HEN.\");\n\t\t\telse if (cfg_apply_set(on) != 0)", "if (0)\n\t\t\t\tui_say(\"PS2 game configs work under netemu: PS3 models without PS2 hardware only.\");\n\t\t\telse if (chk.hen)\n\t\t\t\tui_say(\"PS2 game configs work under netemu: PS2 disc images do not start on HEN.\");\n\t\t\telse if (cfg_apply_set(on) != 0)"),
 ("X opens the config address screen with PS2 hardware", "settings.c", "if (!chk.nonbc)\n\t\t\t\tui_say(CFGSRC_FOR \": PS3 models without PS2 hardware only.\");", "if (0)\n\t\t\t\tui_say(CFGSRC_FOR \": PS3 models without PS2 hardware only.\");"),
 ("X toggles the config setting on HEN", "settings.c", "else if (chk.hen)\n\t\t\t\tui_say(\"PS2 game configs work under netemu: PS2 disc images do not start on HEN.\");\n\t\t\telse if (cfg_apply_set(on) != 0)", "else if (0)\n\t\t\t\tui_say(\"PS2 game configs work under netemu: PS2 disc images do not start on HEN.\");\n\t\t\telse if (cfg_apply_set(on) != 0)"),
 ("X opens the config address screen on HEN", "settings.c", "else if (chk.hen)\n\t\t\t\tui_say(CFGSRC_FOR \": PS2 disc images do not start on HEN.\");", "else if (0)\n\t\t\t\tui_say(CFGSRC_FOR \": PS2 disc images do not start on HEN.\");"),
 ("the HEN refusal of the config setting names the hardware", "settings.c", "ui_say(\"PS2 game configs work under netemu: PS2 disc images do not start on HEN.\");\n\t\t\telse if (cfg_apply_set(on) != 0)", "ui_say(\"PS2 game configs work under netemu: PS3 models without PS2 hardware only.\");\n\t\t\telse if (cfg_apply_set(on) != 0)"),
 ("NETWORK lacks the server search", "settings.c", "|| a == ACT_DNS || (a == ACT_WMSC", "|| (a == ACT_WMSC"),
 ("a game with no known server is listed", "dnsfind.c", "\treturn dp_suggest(g->id) >= 0;", "\treturn 1;"),
 ("no game is listed", "dnsfind.c", "\treturn dp_suggest(g->id) >= 0;", "\treturn 0;"),
 ("the games are not in title order", "dnsfind.c", "strcasecmp(df_g[at - 1]->shown, games[P_PS2][k].shown) > 0", "strcasecmp(df_g[at - 1]->shown, games[P_PS2][k].shown) < 0"),
 ("every server shows the first one's answer", "dnsfind.c", "df_state_text(df_st[ref], df_ms[ref], r->info, sizeof r->info);", "df_state_text(df_st[1], df_ms[1], r->info, sizeof r->info);"),
 ("a server's time is another server's", "dnsfind.c", "df_state_text(df_st[ref], df_ms[ref], r->info, sizeof r->info);", "df_state_text(df_st[ref], df_ms[1], r->info, sizeof r->info);"),
 ("the game rows keep their Auto: and run out of their column", "dnsfind.c", '!strncmp(v, "Auto: ", 6) ? v + 6 : v', "v"),
 ("the router's entry is asked as a server", "dnsfind.c", "has[k] = dp_get(k)->dns1[0] != 0;", "has[k] = 1;"),
 ("a game row shows the server's name as its title", "dnsfind.c", 'snprintf(r->name, sizeof r->name, "%.95s", df_g[ref]->shown);', 'snprintf(r->name, sizeof r->name, "%.95s", r->info);'),
 ("the heading has another name", "dnsfind.c", 'ref ? "YOUR GAMES" : "YOUR GAMES: none yet"', 'ref ? "YOUR GAMES: none yet" : "YOUR GAMES"'),
]
def run():
    e = dict(os.environ, SET_SRC=M, UI_TEST_ONLY="1")
    return subprocess.run(["bash", H + "/ui_render.sh", W + "/out"], capture_output=True, text=True, env=e)
shutil.rmtree(W, ignore_errors=True); shutil.copytree(SRC, M)
r = run()
# judged by the test's own lines: with UI_TEST_ONLY the script makes no pictures and its last count ends it with 1
if "ui_bar_test: " not in r.stdout or ", 0 failed" not in r.stdout or "\nFAIL" in r.stdout:
    print("BROKEN: the unchanged copy does not pass"); print(r.stdout[-600:]); sys.exit(2)
print("the unchanged copy passes:", [l for l in r.stdout.splitlines() if l.startswith("ui_bar_test")][0])
caught = missed = unplanted = nobuild = 0
ONLY = os.environ.get("UI_MUT_ONLY", "")	# run only the faults whose name holds this
for name, f, old, new in MUT:
    if ONLY and ONLY not in name:
        continue
    p = os.path.join(M, f); raw = open(os.path.join(SRC, f), "rb").read(); t = raw.decode("utf-8")
    crlf = "\r\n" in t
    o, n = (old.replace("\n", "\r\n"), new.replace("\n", "\r\n")) if crlf else (old, new)
    if t.count(o) != 1:
        print("NOT PLANTED  %s (found %d times)" % (name, t.count(o))); unplanted += 1; continue
    open(p, "wb").write(t.replace(o, n).encode("utf-8"))
    r = run()
    open(p, "wb").write(raw)
    fails = [l for l in r.stdout.splitlines() if l.startswith("FAIL")]
    if "ui_bar_test: " not in r.stdout:
        print("did not build  %s: %s" % (name, (r.stdout + r.stderr)[-200:].replace("\n", " "))); nobuild += 1
    elif fails:
        print("caught       %-52s %s" % (name, fails[0][:70])); caught += 1
    else:
        print("NOT CAUGHT   %s" % name); missed += 1
print("RESULT: %d planted, %d caught, %d not caught, %d did not build, %d not planted" % (len(MUT), caught, missed, nobuild, unplanted))
sys.exit(0 if not (missed or nobuild or unplanted) else 1)
