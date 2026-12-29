#!/usr/bin/env python3
"""0.99 test 9: the places where console code that no host suite runs calls the patch / cheat address fetch (src/filesrc.c):
the rows on a game's "Patches and cheats" list (src/patchpick.c), the Network row (src/settings.c), and the build's switch
(build_app.sh). The fetch itself has filesrc_test and filesrc_screen_test. A text check of the source: it proves the lines
are there and in order, not that a console runs them. It also looks that no file of the fetch names a site.

    python3 host/filesrc_wiring_test.py [SRC_DIR]        exit code = failed checks
    python3 host/filesrc_wiring_test.py --plants         every planted mistake must fail at least one check
"""
import os, re, sys, tempfile, shutil
HERE = os.path.dirname(os.path.abspath(__file__))
OURS = ('filesrc.c', 'filesrc.h', 'filesrc_core.c', 'filesrc_core.h')
FILES = ('patchpick.c', 'settings.c') + OURS

def rd(p):
    return open(p, encoding='utf-8', errors='replace', newline='').read().replace('\r\n', '\n')

def run(src, build, quiet=False):
    P, S = (rd(os.path.join(src, n)) for n in FILES[:2])
    C0 = rd(os.path.join(src, 'filesrc.c'))
    B = rd(build)
    fails = [0]; n = [0]
    def ok(what, good):
        n[0] += 1
        if not good:
            fails[0] += 1
            if not quiet: print('FAIL', what)

    # 1. patchpick.c: a row only when its address is set; a patch file only for a game whose program can be read
    a = P.find('#ifdef PRISM_FILE_FETCH\n\t\t/* 0.99 test 9')
    e = P.find('#endif\n', a)
    rows = P[a:e] if a >= 0 and e > a else ''
    ok('the rows are there, under the switch', bool(rows))
    ok('the patch row: not for a server\'s game, and only with an address', 'ask_p = g->where != WHERE_NET && files_can_search(FS_PATCH) ? n : -1;' in rows)
    ok('the cheat row: only with an address', 'ask_c = files_can_search(FS_CHEAT) ? n : -1;' in rows)
    ok('each row is added only when it is offered', rows.count('if (ask_p >= 0)\n\t\t{') == 1 and rows.count('if (ask_c >= 0)\n\t\t{') == 1 and rows.count('rows[n++].info') == 2)
    ok('the rows come after the files and before the empty-list message', 0 < P.find('rows[n].glow = cur;') < a < P.find('\t\tif (!n)\n'))
    ok('the rows say where the file would come from', rows.count('"Your address"') == 2 and 'Download' not in rows)
    # the press
    press = 'if (sel - (off >= 0) < sc.n)\n\t\t\tentries(g, &sc.o[sel - (off >= 0)]);\n#ifdef PRISM_FILE_FETCH\n\t\telse if (sel == ask_p || sel == ask_c)\n\t\t\tfiles_search(g, sel == ask_p ? FS_PATCH : FS_CHEAT);\n#endif\n'
    ok('a press on a file is still the file; a press on a row asks for that kind', P.count(press) == 1)
    ok('the list is made again after a press (the fetched file then stands in it)', 0 < P.find('\tfor (;;)\n\t{\n\t\tpu_wait(g, TITLE, "Looking for files...");') < P.find(press))
    ok('the checksum for the file\'s name is the pick screen\'s own', 'int patches_game_crc(const game_t *g, unsigned *crc)\n{\n\tcht_u32 c = 0;\n\tint r = program(g, &c, NULL, NULL);\n\n\t*crc = (unsigned)c;\n\treturn r;\n}' in P)

    # 2. settings.c: the Network row
    ok('the row\'s text counts the three addresses', '#ifdef PRISM_FILE_FETCH\n\tfiles_row_text(v, sizeof v);' in S and '\tsnprintf(b, sizeof b, "Game file addresses: %.12s", v);' in S and '\n#else\n\tconfigs_row_text(v, sizeof v);' in S)
    g = S.find('\t\tif (st_sel == ACT_CFGSRC)\n')
    blk = S[g:S.find('\t\t\treturn DO_NOTHING;', g)] if g >= 0 else ''
    # the NETWORK page cuts a row that is too wide (seen 12-28 with a 41 letter text); 37 letters are known to fit
    ok('the row\'s longest text fits the page', len('Game file addresses: ') + len('3 of 3 set') <= 33 and '"%d of 3 set"' in C0 and '"None set"' in C0)
    ok('the row opens the three kinds', '\t\t\telse\n\t\t\t{\n#ifdef PRISM_FILE_FETCH\n\t\t\t\tfiles_browse();\n#else\n\t\t\t\tconfigs_browse();\n#endif\n\t\t\t\tcs_age = 1000;\n' in blk)
    ok('and only where PS2 games start under netemu', 0 <= blk.find('if (!chk.nonbc)') < blk.find('else if (chk.hen)') < blk.find('files_browse();'))
    ok('where PS2 games do not start under netemu the row says so for all three kinds', S.count('#define CFGSRC_FOR\t"Game files from an address work under netemu"') == 1 and S.count('ui_say(CFGSRC_FOR ": ') == 2)
    ok('the row is still greyed with the config row\'s rule', '(i != ACT_CFGSRC || (chk.nonbc && !chk.hen))' in S)

    # 3. build_app.sh: the switch
    ok('the switch needs the address box and the pick screen', '[ "$PRISM_CONFIG_FETCH" = 1 ] && [ "${PRISM_PATCH_APPLY:-0}" = 1 ] || { echo "PRISM_FILE_FETCH=1 needs' in B)
    ok('it is a compile switch', 'CFLAGS+=(-DPRISM_FILE_FETCH=1); echo "PRISM_FILE_FETCH=1: a patch or cheat file can be fetched from an https address the player types"' in B)

    # 4. Prism names no site: nothing in the fetch's files is an address or a site's name
    for f in OURS:
        t = rd(os.path.join(src, f))
        lit = re.findall(r'"((?:[^"\\\n]|\\.)*)"', t)
        ok(f + ': no site is named', not re.search(r'pcsx2|github|raw\.|aldos|www\.', t, re.I))
        ok(f + ': the only address text is the https:// in front', all('://' not in s or s == 'https://' for s in lit) and not any(re.search(r'[a-z0-9-]+\.(com|org|net|io)\b', s, re.I) for s in lit))
    c = rd(os.path.join(src, 'filesrc.c'))
    ok('every screen and every .c file of the fetch is under the switch', all(rd(os.path.join(src, f)).split('\n')[1] == '#ifdef PRISM_FILE_FETCH' for f in ('filesrc.c', 'filesrc_core.c')))
    ok('the fetch never names a file by what a site sent', 'fs_file_name(kind, g->id, crc, file, fn)' in c and c.count('snprintf(p, sizeof p, "%s/%s", dir[kind], file);') == 1)
    if not quiet:
        print('filesrc wiring: %d checks, %d failed' % (n[0], fails[0]))
    return fails[0]

PLANTS = [
    ('patchpick.c', 'a patch file is offered for a server\'s game', 'ask_p = g->where != WHERE_NET && files_can_search(FS_PATCH) ? n : -1;', 'ask_p = files_can_search(FS_PATCH) ? n : -1;'),
    ('patchpick.c', 'the patch row is there without an address', 'g->where != WHERE_NET && files_can_search(FS_PATCH) ? n : -1;', 'g->where != WHERE_NET ? n : -1;'),
    ('patchpick.c', 'the cheat row is there without an address', 'ask_c = files_can_search(FS_CHEAT) ? n : -1;', 'ask_c = n;'),
    ('patchpick.c', 'the cheat row asks for a patch file', 'files_search(g, sel == ask_p ? FS_PATCH : FS_CHEAT);', 'files_search(g, FS_PATCH);'),
    ('patchpick.c', 'a press on a row does nothing', '\t\telse if (sel == ask_p || sel == ask_c)\n\t\t\tfiles_search(g, sel == ask_p ? FS_PATCH : FS_CHEAT);\n', ''),
    ('patchpick.c', 'a press on a file asks the address', 'if (sel - (off >= 0) < sc.n)\n\t\t\tentries(g, &sc.o[sel - (off >= 0)]);\n#ifdef PRISM_FILE_FETCH', 'if (0)\n\t\t\tentries(g, &sc.o[sel - (off >= 0)]);\n#ifdef PRISM_FILE_FETCH'),
    ('patchpick.c', 'the checksum is not read', 'int r = program(g, &c, NULL, NULL);\n\n\t*crc', 'int r = 0;\n\n\t*crc'),
    ('patchpick.c', 'the rows are in a build without the switch', '#ifdef PRISM_FILE_FETCH\n\t\t/* 0.99 test 9', '#if 1\n\t\t/* 0.99 test 9'),
    ('settings.c', 'the row opens the config page only', '#ifdef PRISM_FILE_FETCH\n\t\t\t\tfiles_browse();\n#else\n\t\t\t\tconfigs_browse();\n#endif\n', '\t\t\t\tconfigs_browse();\n'),
    ('settings.c', 'the row opens on a console with PS2 hardware', '\t\t\tif (!chk.nonbc)\n\t\t\t\tui_say(CFGSRC_FOR ": PS3 models', '\t\t\tif (0)\n\t\t\t\tui_say(CFGSRC_FOR ": PS3 models'),
    ('settings.c', 'the row\'s text is the config site alone', '\tfiles_row_text(v, sizeof v);', '\tconfigs_row_text(v, sizeof v);'),
    ('filesrc.c', 'a site is named', '#define NO_ADDRESS', '#define A_SITE "https://raw.example.org/p/"\n#define NO_ADDRESS'),
    ('filesrc_core.c', 'a site is named in the rules', 'static int serial_ok(', 'static const char *const site = "patches.example.com";\nstatic int serial_ok('),
    ('filesrc.c', 'the file is not under the switch', '#ifdef PRISM_FILE_FETCH\n#include <stdio.h>', '#if 1\n#include <stdio.h>'),
    ('build', 'the switch goes on without the address box', '[ "$PRISM_CONFIG_FETCH" = 1 ] && [ "${PRISM_PATCH_APPLY:-0}" = 1 ] || { echo "PRISM_FILE_FETCH=1 needs', 'true || { echo "PRISM_FILE_FETCH=1 needs'),
]

def plants(src, build):
    if run(src, build, quiet=True):
        print('the unchanged source fails: no mistakes planted'); return 1
    missed = broken = 0
    for f, name, old, new in PLANTS:
        d = tempfile.mkdtemp(prefix='fswiring_')
        try:
            for n in FILES:
                shutil.copy(os.path.join(src, n), d)
            b2 = os.path.join(d, 'build_app.sh'); shutil.copy(build, b2)
            p = b2 if f == 'build' else os.path.join(d, f)
            s = open(p, encoding='utf-8', errors='replace', newline='').read()
            crlf = '\r\n' in s
            s = s.replace('\r\n', '\n')
            if s.count(old) != 1:
                broken += 1; print('NOT PLANTED  %s (text found %d times)' % (name, s.count(old))); continue
            s = s.replace(old, new)
            open(p, 'w', encoding='utf-8', newline='').write(s.replace('\n', '\r\n') if crlf else s)
            if run(d, b2, quiet=True):
                print('caught       ' + name)
            else:
                missed += 1; print('NOT CAUGHT   ' + name)
        finally:
            shutil.rmtree(d, ignore_errors=True)
    print('filesrc wiring planted mistakes: %d, not caught: %d, not planted: %d' % (len(PLANTS), missed, broken))
    return missed + broken

if __name__ == '__main__':
    a = [x for x in sys.argv[1:] if x != '--plants']
    src = a[0] if a else os.path.join(HERE, '..', 'src')
    build = os.path.join(src, '..', 'build_app.sh') if os.path.exists(os.path.join(src, '..', 'build_app.sh')) else os.path.join(HERE, '..', 'build_app.sh')
    sys.exit(plants(src, build) if '--plants' in sys.argv else run(src, build))
