#!/usr/bin/env python3
"""Mistakes planted in src/vidset_core.c and in ne_cfg.c's video line, one at a time, in a temporary copy:
host/vidset_test.sh must fail on each. Run from the tree's top folder inside WSL: python3 host/vidset_mut.py"""
import os, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, '..', 'src')
PLANTS = [
    ('vidset_core.c', '720p and 1080i swapped in the files', '{ "auto", "native", "720p", "1080i", "1080p" };', '{ "auto", "native", "1080i", "720p", "1080p" };'),
    ('vidset_core.c', 'two labels the same', '{ "Auto", "Native", "720p", "1080i", "1080p" };', '{ "Auto", "Native", "720p", "1080p", "1080p" };'),
    ('vidset_core.c', 'a word for 5', '	return v >= 0 && v < VID_N ? word[v] : NULL;', '	return v >= 0 && v <= VID_N ? word[v % VID_N] : NULL;'),
    ('vidset_core.c', 'a word is matched by its start', '		if (!strcmp(s, word[i]))', '		if (!strncmp(s, word[i], strlen(word[i])))'),
    ('vidset_core.c', 'an unknown word is auto, not "none"', '			return i;\n	return -1;', '			return i;\n	return 0;'),
    ('vidset_core.c', 'NULL is auto', '	if (!s)\n		return -1;', '	if (!s)\n		return 0;'),
    ('vidset_core.c', 'the default wins over the game', '	if (g >= 0)\n		return g;', '	if (g >= 0 && !(dflt >= 0 && dflt < VID_N))\n		return g;'),
    ('vidset_core.c', 'a game set to auto follows the default', '	if (g >= 0)\n		return g;', '	if (g > 0)\n		return g;'),
    ('vidset_core.c', 'a broken default is passed on', '	return dflt >= 0 && dflt < VID_N ? dflt : VID_AUTO;', '	return dflt;'),
    ('vidset_core.c', 'the game row never reaches 1080p', '	return now < -1 || now >= VID_N - 1 ? -1 : now + 1;', '	return now < -1 || now >= VID_N - 2 ? -1 : now + 1;'),
    ('vidset_core.c', 'the game row never comes back to "default"', '	return now < -1 || now >= VID_N - 1 ? -1 : now + 1;', '	return now < -1 || now >= VID_N - 1 ? 0 : now + 1;'),
    ('vidset_core.c', 'the SETTINGS row can show "default"', '	return now < 0 || now >= VID_N - 1 ? 0 : now + 1;', '	return now < 0 || now >= VID_N - 1 ? -1 : now + 1;'),
    ('vidset_core.c', 'Left from "default" does not reach 1080p', "	return now < 0 || now >= VID_N ? (now == -1 ? VID_N - 1 : -1) : now - 1;", "	return now < 0 || now >= VID_N ? -1 : now - 1;"),
    ('vidset_core.c', 'Left from auto wraps to 1080p instead of "default"', "	return now < 0 || now >= VID_N ? (now == -1 ? VID_N - 1 : -1) : now - 1;", "	return now <= 0 || now >= VID_N ? (now == -1 || now == 0 ? VID_N - 1 : -1) : now - 1;"),
    ('vidset_core.c', 'the build switch is not asked', "	if (!build)\n		return VID_ST_NO_BUILD;", "	(void)build;"),
    ('vidset_core.c', 'a console with PS2 hardware gets it', "	if (!nonbc || hen)", "	(void)nonbc;\n	if (hen)"),
    ('vidset_core.c', 'HEN gets it', "	if (!nonbc || hen)", "	(void)hen;\n	if (!nonbc)"),
    ('vidset_core.c', 'an older netemu is OK', "	if (older)\n		return VID_ST_OLD_NETEMU;\n", "	(void)older;\n"),
    ('vidset_core.c', 'no netemu is OK', "	if (!installed)\n		return VID_ST_NO_NETEMU;\n", "	(void)installed;\n"),
    ('vidset_core.c', 'every game is said to read the size', '\treturn ne_route(family, 1, kind, where, NULL) == NE_ROUTE_NE;', '\t(void)family; (void)kind; (void)where;\n\treturn 1;'),
    ('vidset_core.c', 'the kind is not asked (a disc, OPL)', '\treturn ne_route(family, 1, kind, where, NULL) == NE_ROUTE_NE;', '\treturn ne_route(family, 1, kind > 2 ? 0 : kind, where, NULL) == NE_ROUTE_NE;'),
    ('vidset_core.c', 'the place is not asked (a card, the drive)', '\treturn ne_route(family, 1, kind, where, NULL) == NE_ROUTE_NE;', '\treturn ne_route(family, 1, kind, 2 + 0 * where, NULL) == NE_ROUTE_NE;'),
    ('vidset_core.c', 'the model is not asked', '\treturn ne_route(family, 1, kind, where, NULL) == NE_ROUTE_NE;', '\treturn ne_route(3 + 0 * family, 1, kind, where, NULL) == NE_ROUTE_NE;'),
    ('vidset_core.c', 'asked as if no netemu were installed', '\treturn ne_route(family, 1, kind, where, NULL) == NE_ROUTE_NE;', '\treturn ne_route(family, 0, kind, where, NULL) == NE_ROUTE_NE;'),
    ('vidset_core.c', 'exact is not asked', "	return exact ? VID_ST_OK : VID_ST_UNSURE;", "	(void)exact;\n	return VID_ST_OK;"),
    ('vidset_core.c', 'exact the wrong way round', "	return exact ? VID_ST_OK : VID_ST_UNSURE;", "	return exact ? VID_ST_UNSURE : VID_ST_OK;"),
    ('vidset_core.c', 'not installed is told before older', "	if (older)\n		return VID_ST_OLD_NETEMU;\n	if (!installed)\n		return VID_ST_NO_NETEMU;", "	if (!installed)\n		return VID_ST_NO_NETEMU;\n	if (older)\n		return VID_ST_OLD_NETEMU;"),
    ('vidset_core.c', 'cannot-tell sends the player to the netemu row', '"Prism cannot tell which PS2 netemu is installed: install the Prism .pkg again."', '"Prism cannot tell which PS2 netemu is installed: Settings, PS2 netemu, Update."'),
    ('vidset_core.c', 'older and missing share a sentence', '"The picture size needs the new PS2 netemu: Settings, PS2 netemu, Update."', '"The picture size needs Prism\'s PS2 netemu: Settings, PS2 netemu, Install."'),
    ('vidset_core.c', 'OK has a reason', "	return st == VID_ST_OK ? NULL\n", "	return st == VID_ST_OK ? \"\"\n"),
    ('vidset_core.h', 'the numbers move (native and 720p swapped)', 'VID_NATIVE = 1, VID_720P = 2,', 'VID_NATIVE = 2, VID_720P = 1,'),
    ('ne_cfg.c', 'a line for 0', '	if (l->video >= 1 && l->video <= 4)', '	if (l->video >= 0 && l->video <= 4)'),
    ('ne_cfg.c', 'a line for 5', '	if (l->video >= 1 && l->video <= 4)', '	if (l->video >= 1 && l->video <= 5)'),
    ('ne_cfg.c', 'no line for 4', '	if (l->video >= 1 && l->video <= 4)', '	if (l->video >= 1 && l->video < 4)'),
    ('ne_cfg.c', 'the line without its line end', '"video=%d\\n", l->video);', '"video=%d", l->video);'),
    ('ne_cfg.c', 'the value one off', '"video=%d\\n", l->video);', '"video=%d\\n", l->video - 1);'),
    ('ne_cfg.c', 'a line that does not fit is cut, not refused', 'l->video);\n\n		if (v < 0 || v >= n - k || k + v > NE_CFG_MAX)\n		{\n			out[0] = 0;\n			return -1;\n		}\n		k += v;', 'l->video);\n\n		if (v < 0 || v >= n - k || k + v > NE_CFG_MAX)\n			return k;\n		k += v;'),
    ('ne_cfg.c', 'the length does not count the line', '		k += v;\n	}\n	return k;', '	}\n	return k;'),	# the video block's (the cheats block above it has the same lines)
    ('ne_cfg.c', 'the line goes over the start of the file', 'snprintf(out + k, (size_t)(n - k), "video=%d\\n"', 'snprintf(out, (size_t)(n - k), "video=%d\\n"'),
]
FILES = ('vidset_core.c', 'vidset_core.h', 'ne_cfg.c', 'ne_cfg.h')


def main():
    missed = broken = 0
    for fn, name, a, b in PLANTS:
        text = open(os.path.join(SRC, fn), encoding='utf-8', newline='').read()
        if text.count(a) != 1:
            print('BROKEN PLANT (found %d times): %s' % (text.count(a), name))
            broken += 1
            continue
        d = tempfile.mkdtemp()
        try:
            for f in FILES:
                shutil.copy(os.path.join(SRC, f), d)
            open(os.path.join(d, fn), 'w', encoding='utf-8', newline='').write(text.replace(a, b))
            r = subprocess.run(['bash', os.path.join(HERE, 'vidset_test.sh')], env=dict(os.environ, SRC=d, OUT=''), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=600)
            out = r.stdout
            bad = [l for l in out.splitlines() if l.startswith('FAIL') or 'Sanitizer' in l or 'runtime error' in l]
            counted = [l for l in out.splitlines() if 'checks' in l and (' 0 FAILED' not in l and ' 0 failed' not in l)]
            if 'BROKEN' in out:
                print('BROKEN (does not build): %s' % name)
                broken += 1
            elif r.returncode == 0 and not bad and not counted:
                print('NOT CAUGHT: %s' % name)
                missed += 1
            else:
                print('caught: %s | %s' % (name, (bad[0] if bad else counted[0] if counted else 'exit %d' % r.returncode)[:100]))
        finally:
            shutil.rmtree(d, ignore_errors=True)
    print('vidset planted mistakes: %d, not caught: %d, broken: %d' % (len(PLANTS), missed, broken))
    return 1 if missed or broken else 0


if __name__ == '__main__':
    sys.exit(main())
