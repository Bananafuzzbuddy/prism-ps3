#!/usr/bin/env python3
"""Mistakes planted in src/lagfix_core.c, lagfix_core.h, lagfix.c and in ne_cfg.c's fix line, one at a time, in a
temporary copy: host/lagfix_test.sh must fail on each. Run from the tree's top folder inside WSL: python3 host/lagfix_mut.py"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, '..', 'src')
FIT = '\n\n\t\tif (v < 0 || v >= n - k || k + v > NE_CFG_MAX)\n\t\t{\n\t\t\tout[0] = 0;\n\t\t\treturn -1;\n\t\t}\n\t\tk += v;\n\t}\n'
FIX = '\t\tconst int v = snprintf(out + k, (size_t)(n - k), "fix=3\\n");'
PLANTS = [
    ('lagfix_core.c', 'off is matched by its start', '\treturn !strcmp(w, LAG_OFF_WORD);', '\treturn !strncmp(w, LAG_OFF_WORD, 3);'),
    ('lagfix_core.c', 'off is matched without its case', '\treturn !strcmp(w, LAG_OFF_WORD);', '\treturn !strcmp(w, LAG_OFF_WORD) || !strcmp(w, "Off") || !strcmp(w, "OFF");'),
    ('lagfix_core.c', 'no word is off', '\tif (!w)\n\t\treturn 0;', '\tif (!w)\n\t\treturn 1;'),
    ('lagfix_core.c', 'any word is off', '\treturn !strcmp(w, LAG_OFF_WORD);', '\treturn w[0] != 0;'),
    ('lagfix_core.c', 'off is never read', '\treturn !strcmp(w, LAG_OFF_WORD);', '\treturn 0;'),
    ('lagfix_core.c', 'the state is not asked', '\tif (!state_ok || !game_ok)', '\tif (!game_ok)'),
    ('lagfix_core.c', 'the game is not asked', '\tif (!state_ok || !game_ok)', '\tif (!state_ok)'),
    ('lagfix_core.c', 'both must be wrong for no line', '\tif (!state_ok || !game_ok)', '\tif (!state_ok && !game_ok)'),
    ('lagfix_core.c', 'off writes the line too', '\treturn lag_word_off(game_word) ? 0 : LAG_FIX_ON;', '\treturn LAG_FIX_ON;'),
    ('lagfix_core.c', 'on and off swapped', '\treturn lag_word_off(game_word) ? 0 : LAG_FIX_ON;', '\treturn lag_word_off(game_word) ? LAG_FIX_ON : 0;'),
    ('lagfix_core.c', 'only half of the fix (1)', '\treturn lag_word_off(game_word) ? 0 : LAG_FIX_ON;', '\treturn lag_word_off(game_word) ? 0 : 1;'),
    ('lagfix_core.c', 'the labels swapped', '\treturn off ? "Off" : "On";', '\treturn off ? "On" : "Off";'),
    ('lagfix_core.c', 'the build switch is not asked', '\treturn vid_rule(build, nonbc, hen, installed, older, exact);', '\treturn vid_rule(1, nonbc, hen, installed, older, exact);'),
    ('lagfix_core.c', 'exact is not asked', '\treturn vid_rule(build, nonbc, hen, installed, older, exact);', '\treturn vid_rule(build, nonbc, hen, installed, older, 1);'),
    ('lagfix_core.c', 'HEN is not asked', '\treturn vid_rule(build, nonbc, hen, installed, older, exact);', '\treturn vid_rule(build, nonbc, 0, installed, older, exact);'),
    ('lagfix_core.c', 'older is not asked', '\treturn vid_rule(build, nonbc, hen, installed, older, exact);', '\treturn vid_rule(build, nonbc, hen, installed || older, 0, exact);'),
    ('lagfix_core.c', 'older and missing share a sentence', '"Less input delay needs the new PS2 netemu: Settings, PS2 netemu, Update."', '"Less input delay needs Prism\'s PS2 netemu: Settings, PS2 netemu, Install."'),
    ('lagfix_core.c', 'cannot-tell sends the player to the netemu row', '"Prism cannot tell which PS2 netemu is installed: install the Prism .pkg again."', '"Prism cannot tell which PS2 netemu is installed: Settings, PS2 netemu, Install again."'),
    ('lagfix_core.c', 'a missing netemu sends the player to Update', 'Settings, PS2 netemu, Install."', 'Settings, PS2 netemu, Update again."'),
    ('lagfix_core.c', 'OK has a reason', '\treturn st == VID_ST_OK ? NULL\n', '\treturn st == VID_ST_OK ? ""\n'),
    ('lagfix_core.h', 'the number moves to 1', '#define LAG_FIX_ON\t3', '#define LAG_FIX_ON\t1'),
    ('lagfix_core.h', 'the number moves to 2', '#define LAG_FIX_ON\t3', '#define LAG_FIX_ON\t2'),
    ('lagfix_core.h', 'another word in the file', '#define LAG_OFF_WORD\t"off"', '#define LAG_OFF_WORD\t"Off"'),
    ('lagfix_core.h', 'the picture size key is used', '#define LAG_KEY\t\t"delay"', '#define LAG_KEY\t\t"video"'),
    ('lagfix_core.h', 'another key', '#define LAG_KEY\t\t"delay"', '#define LAG_KEY\t\t"lag"'),
    ('lagfix.c', 'the switch is on in every package', '\tconst int build = 0;', '\tconst int build = 1;'),
    ('lagfix.c', 'the switch is off in every package', '\tconst int build = 1;', '\tconst int build = 0;'),
    ('lagfix.c', 'Cobra is not asked', 'chk.nonbc && chk.cobra, chk.hen,', 'chk.nonbc, chk.hen,'),
    ('lagfix.c', 'HEN is not asked on the console', 'chk.nonbc && chk.cobra, chk.hen,', 'chk.nonbc && chk.cobra, 0,'),
    ('lagfix.c', 'an older netemu counts as installed', 'chk.ne == NE_INSTALLED, chk.ne == NE_OLDER,', 'chk.ne == NE_INSTALLED || chk.ne == NE_OLDER, 0,'),
    ('lagfix.c', 'any file in flash counts as installed', 'chk.ne == NE_INSTALLED, chk.ne == NE_OLDER,', 'chk.ne != NE_MISSING && chk.ne != NE_OLDER, chk.ne == NE_OLDER,'),
    ('lagfix.c', 'exact is not asked on the console', 'chk.ne == NE_OLDER, ne_prism_exact());', 'chk.ne == NE_OLDER, 1);'),
    ('lagfix.c', 'the page reads the picture size key', '\treturn gs_game_get(g, LAG_KEY, w, sizeof w) ? lag_word_off(w) : 0;', '\treturn gs_game_get(g, VID_KEY, w, sizeof w) ? lag_word_off(w) : 0;'),
    ('lagfix.c', 'the page says off for any word', '\treturn gs_game_get(g, LAG_KEY, w, sizeof w) ? lag_word_off(w) : 0;', '\treturn gs_game_get(g, LAG_KEY, w, sizeof w) ? 1 : 0;'),
    ('lagfix.c', 'the page never says off', '\treturn gs_game_get(g, LAG_KEY, w, sizeof w) ? lag_word_off(w) : 0;', '\treturn 0;'),
    ('lagfix.c', 'a value of 2 is taken', '\tif (off != 0 && off != 1)\n\t\treturn -1;\n', ''),
    ('lagfix.c', 'On writes the word, off takes it away', 'off ? LAG_OFF_WORD : NULL', 'off ? NULL : LAG_OFF_WORD'),
    ('lagfix.c', 'On leaves the word in the file', 'off ? LAG_OFF_WORD : NULL', 'off ? LAG_OFF_WORD : "on"'),
    ('lagfix.c', 'a failed save is called saved', 'off ? LAG_OFF_WORD : NULL) ? -1 : 0;', 'off ? LAG_OFF_WORD : NULL) ? 0 : 0;'),
    ('lagfix.c', 'a good save is called failed', 'off ? LAG_OFF_WORD : NULL) ? -1 : 0;', 'off ? LAG_OFF_WORD : NULL) ? -1 : -1;'),
    ('lagfix.c', 'the game\'s word is not read at a start', 'vid_game_can(g), gs_game_get(g, LAG_KEY, w, sizeof w) ? w : NULL);', 'vid_game_can(g), NULL);'),
    ('lagfix.c', 'a start reads the picture size word', 'vid_game_can(g), gs_game_get(g, LAG_KEY, w, sizeof w) ? w : NULL);', 'vid_game_can(g), gs_game_get(g, VID_KEY, w, sizeof w) ? w : NULL);'),
    ('lagfix.c', 'a start asks the picture size\'s switch', '\treturn lag_value(lag_state() == VID_ST_OK,', '\treturn lag_value(vid_state() == VID_ST_OK,'),
    ('lagfix.c', 'a start does not ask which game it is', 'VID_ST_OK, vid_game_can(g),', 'VID_ST_OK, 1,'),
    ('lagfix.c', 'a start takes "cannot tell" as fine', '\treturn lag_value(lag_state() == VID_ST_OK,', '\treturn lag_value(lag_state() == VID_ST_OK || lag_state() == VID_ST_UNSURE,'),
    ('ne_cfg.c', 'a line for any number but 0', '\tif (l->fix == 3)', '\tif (l->fix)'),
    ('ne_cfg.c', 'a line for 0', '\tif (l->fix == 3)', '\tif (l->fix == 0)'),
    ('ne_cfg.c', 'never a line', '\tif (l->fix == 3)', '\tif (l->fix == 7)'),
    ('ne_cfg.c', 'a line for 1 to 3', '\tif (l->fix == 3)', '\tif (l->fix >= 1 && l->fix <= 3)'),
    ('ne_cfg.c', 'a line for 3 and more', '\tif (l->fix == 3)', '\tif (l->fix >= 3)'),
    ('ne_cfg.c', 'a line when the low bits are 3', '\tif (l->fix == 3)', '\tif ((l->fix & 3) == 3)'),
    ('ne_cfg.c', 'the line says 1', '"fix=3\\n");', '"fix=1\\n");'),
    ('ne_cfg.c', 'the line without its line end', '"fix=3\\n");', '"fix=3");'),
    ('ne_cfg.c', 'another key', '"fix=3\\n");', '"fx=3\\n");'),
    ('ne_cfg.c', 'the recorder\'s key', '"fix=3\\n");', '"lat=3\\n");'),
    ('ne_cfg.c', 'a line that does not fit is cut, not refused', FIX + FIT, FIX + '\n\n\t\tif (v > 0)\n\t\t\tk += v < n - k ? v : n - k - 1;\n\t}\n'),
    ('ne_cfg.c', 'the 1,023 bytes are not counted', FIX + '\n\n\t\tif (v < 0 || v >= n - k || k + v > NE_CFG_MAX)', FIX + '\n\n\t\tif (v < 0 || v >= n - k)'),
    ('ne_cfg.c', 'the length does not count the line', FIX + FIT, FIX + FIT.replace('\t\tk += v;\n', '')),
    ('ne_cfg.c', 'the line goes over the start of the file', 'snprintf(out + k, (size_t)(n - k), "fix=3\\n");', 'snprintf(out, (size_t)(n - k), "fix=3\\n");'),
    ('ne_cfg.c', 'the line comes after video=', '\tif (l->fix == 3)\n\t{\n' + FIX + FIT + '\t/* 0.99: the picture size, last in the file', '\t/* 0.99: the picture size, last in the file'),
]
FILES = ('lagfix_core.c', 'lagfix_core.h', 'lagfix.c', 'lagfix.h', 'ne_cfg.c', 'ne_cfg.h')
AFTER_VIDEO = '\tif (l->fix == 3)\n\t{\n' + FIX + FIT


def main():
    missed = broken = 0
    for fn, name, a, b in PLANTS:
        text = open(os.path.join(SRC, fn), encoding='utf-8', newline='').read()
        if text.count(a) != 1:
            print('BROKEN PLANT (found %d times): %s' % (text.count(a), name))
            broken += 1
            continue
        new = text.replace(a, b)
        if name == 'the line comes after video=':     # the block taken out above is put back just before the end
            if new.count('\treturn k;\n}') != 1:
                print('BROKEN PLANT (no end of the function): %s' % name)
                broken += 1
                continue
            new = new.replace('\treturn k;\n}', AFTER_VIDEO + '\treturn k;\n}')
        d = tempfile.mkdtemp()
        try:
            for f in FILES:
                shutil.copy(os.path.join(SRC, f), d)
            open(os.path.join(d, fn), 'w', encoding='utf-8', newline='').write(new)
            r = subprocess.run(['bash', os.path.join(HERE, 'lagfix_test.sh')], env=dict(os.environ, SRC=d, OUT=''), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=600)
            out = r.stdout
            bad = [l for l in out.splitlines() if l.startswith('FAIL') or 'Sanitizer' in l or 'runtime error' in l]
            counted = [l for l in out.splitlines() if 'checks' in l and (' 0 FAILED' not in l and ' 0 failed' not in l)]
            if 'BROKEN' in out:
                print('BROKEN (does not build): %s | %s' % (name, out.strip().splitlines()[-1][:120] if out.strip() else ''))
                broken += 1
            elif r.returncode == 0 and not bad and not counted:
                print('NOT CAUGHT: %s' % name)
                missed += 1
            else:
                print('caught: %s | %s' % (name, (bad[0] if bad else counted[0] if counted else 'exit %d' % r.returncode)[:100]))
        finally:
            shutil.rmtree(d, ignore_errors=True)
    print('lagfix planted mistakes: %d, not caught: %d, broken: %d' % (len(PLANTS), missed, broken))
    return 1 if missed or broken else 0


if __name__ == '__main__':
    sys.exit(main())
