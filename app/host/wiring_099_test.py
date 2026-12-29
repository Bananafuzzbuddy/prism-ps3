#!/usr/bin/env python3
"""0.99: three calls in console code that no host suite runs (src/main.c, src/manage.c, src/rip.c). Each has its own
tests for what it does (cfg_place_test, exfcopy_test); what is checked HERE is that the call is still made, with the
right argument, at the right place. A text check of the source: it proves the lines are there and in order, not that a
console runs them.

    python3 host/wiring_099_test.py [SRC_DIR]            exit code = failed checks
    python3 host/wiring_099_test.py --plants             every planted mistake must fail at least one check
"""
import os, sys, tempfile, shutil
HERE = os.path.dirname(os.path.abspath(__file__))
FILES = ('main.c', 'manage.c', 'rip.c')

def rd(src, n):
    return open(os.path.join(src, n), encoding='utf-8', errors='replace', newline='').read().replace('\r\n', '\n')

def run(src, quiet=False):
    M, G, R = (rd(src, n) for n in FILES)
    fails = [0]; n = [0]
    def ok(what, good):
        n[0] += 1
        if not good:
            fails[0] += 1
            if not quiet: print('FAIL', what)
    def at(text, piece, start=0):
        return text.find(piece, start)

    # 1. main.c: the config Prism placed beside the launcher image goes when Prism opens
    call = '#ifdef PRISM_CONFIG_APPLY\n'
    t = at(M, '\tcfg_place_tidy(NE_CARRIER);\n#endif\n')
    ok('main.c calls cfg_place_tidy exactly once', M.count('cfg_place_tidy(') == 1)
    ok('main.c: the call is cfg_place_tidy(NE_CARRIER), the launcher image, closed by its #endif', t >= 0)
    ok('main.c: the call stands under #ifdef PRISM_CONFIG_APPLY and nothing else', t >= 0 and M.rfind('#if', 0, t) == M.rfind(call, 0, t) >= 0
       and '#endif' not in M[M.rfind(call, 0, t):t])
    ok('main.c: the call is made at open, before the lists are loaded and the first screen', t >= 0 and 0 <= t < at(M, '\tplayed_load();'))
    ok('main.c includes cfg_place.h', '#include "cfg_place.h"' in M)

    # 2. manage.c: a config Prism placed is not copied along with its image
    loop = at(G, '\tfor (i = del_split; i < n_del && k < max; i++)\n\t{\n')
    skip = at(G, '\t\tif (cfg_place_is_ours(del_list[i]))\n\t\t\tcontinue;\n', loop if loop >= 0 else 0)
    take = at(G, '\t\tsnprintf(out[k++], 256, "%s", del_list[i]);\n', loop if loop >= 0 else 0)
    ok('manage.c: the copy list skips a file cfg_place_is_ours names, inside the loop over the side files', 0 <= loop < skip)
    ok('manage.c: the skip comes before the file is put on the list, in the same loop', 0 <= skip < take and G.count('\n\t}\n', loop, take) == 0)
    ok('manage.c asks cfg_place_is_ours exactly once', G.count('cfg_place_is_ours(') == 1)
    ok('manage.c: the skip stands under #ifdef PRISM_CONFIG_APPLY', skip >= 0 and G.rfind('#ifdef PRISM_CONFIG_APPLY\n', 0, skip) > G.rfind('#endif', 0, skip))

    # 3. rip.c: what a cut-off copy left is taken away, after "already there" and before the room is measured
    there = at(R, '\tif (exfc_there(&io, &set, cd_to.dir))\n')
    sweep = at(R, '\texfc_sweep(&io, &set, cd_to.dir);\n')
    room = at(R, '(u64)bs * freeb < set.total + (64ull << 20))')
    buf = at(R, '\tbuf = (u8 *)malloc(BUF_SZ);', sweep if sweep >= 0 else 0)
    ok('rip.c calls exfc_sweep exactly once, on the target folder', R.count('exfc_sweep(') == 1 and sweep >= 0)
    ok('rip.c: a game that is already there is answered before anything is deleted', 0 <= there < sweep)
    ok('rip.c: the sweep comes before the room is measured', 0 <= sweep < room)
    ok('rip.c: all three come before the copy takes its buffer', 0 <= room < buf)
    ok('rip.c: "already there" returns without a copy', there >= 0 and 'return 0;' in R[there:sweep] if sweep > there >= 0 else False)

    if not quiet:
        print('wiring_099_test: %d checks, %d failed' % (n[0], fails[0]))
    return fails[0]

PLANTS = [
    ('main.c', 'the tidy at open is gone', '\tcfg_place_tidy(NE_CARRIER);\n', ''),
    ('main.c', 'the tidy is given the start file, not the launcher image', 'cfg_place_tidy(NE_CARRIER);', 'cfg_place_tidy(NE_CFG_FILE);'),
    ('main.c', 'the tidy comes after the lists are loaded', '\tcfg_place_tidy(NE_CARRIER);\n#endif\n\tplayed_load();', '#endif\n\tplayed_load();\n#ifdef PRISM_CONFIG_APPLY\n\tcfg_place_tidy(NE_CARRIER);\n#endif\n#if 0'),
    ('main.c', 'the tidy is made twice', '\tcfg_place_tidy(NE_CARRIER);\n', '\tcfg_place_tidy(NE_CARRIER);\n\tcfg_place_tidy(NE_CARRIER);\n'),
    ('manage.c', 'a placed config is copied along', '\t\tif (cfg_place_is_ours(del_list[i]))\n\t\t\tcontinue;\n', ''),
    ('manage.c', 'only a placed config is copied along', 'if (cfg_place_is_ours(del_list[i]))', 'if (!cfg_place_is_ours(del_list[i]))'),
    ('manage.c', 'the skip asks about the image, not the side file', 'cfg_place_is_ours(del_list[i])', 'cfg_place_is_ours(g->path)'),
    ('manage.c', 'the skip comes after the file is on the list',
     '\t\tif (cfg_place_is_ours(del_list[i]))\n\t\t\tcontinue;\n#endif\n\t\tsnprintf(out[k++], 256, "%s", del_list[i]);\n',
     '#endif\n\t\tsnprintf(out[k++], 256, "%s", del_list[i]);\n#ifdef PRISM_CONFIG_APPLY\n\t\tif (cfg_place_is_ours(del_list[i]))\n\t\t\tcontinue;\n#endif\n'),
    ('rip.c', 'nothing is swept', '\texfc_sweep(&io, &set, cd_to.dir);\n', ''),
    ('rip.c', 'the sweep comes before "already there"', '\tif (exfc_there(&io, &set, cd_to.dir))\n', '\texfc_sweep(&io, &set, cd_to.dir);\n\tif (exfc_there(&io, &set, cd_to.dir))\n'),
    ('rip.c', 'the sweep is given the drive, not the folder', 'exfc_sweep(&io, &set, cd_to.dir);', 'exfc_sweep(&io, &set, cd_to.root);'),
    ('rip.c', 'the room is measured before the sweep',
     '\texfc_sweep(&io, &set, cd_to.dir);\n\tif (sysFsGetFreeSize(cd_to.root, &bs, &freeb) == 0 && (u64)bs * freeb < set.total + (64ull << 20))',
     '\tif (sysFsGetFreeSize(cd_to.root, &bs, &freeb) == 0 && (u64)bs * freeb < set.total + (64ull << 20) && (exfc_sweep(&io, &set, cd_to.dir), 1))'),
]

def plants(src):
    if run(src, quiet=True):
        print('the unchanged source fails: no mistakes planted'); return 1
    missed = broken = 0
    for f, name, old, new in PLANTS:
        d = tempfile.mkdtemp(prefix='wiring099_')
        try:
            for n in FILES:
                shutil.copy(os.path.join(src, n), d)
            s = rd(d, f)
            if s.count(old) != 1:
                broken += 1; print('NOT PLANTED  %s (text found %d times)' % (name, s.count(old))); continue
            open(os.path.join(d, f), 'w', encoding='utf-8', newline='').write(s.replace(old, new))
            if run(d, quiet=True):
                print('caught       ' + name)
            else:
                missed += 1; print('NOT CAUGHT   ' + name)
        finally:
            shutil.rmtree(d, ignore_errors=True)
    print('wiring_099 planted mistakes: %d, not caught: %d, not planted: %d' % (len(PLANTS), missed, broken))
    return missed + broken

if __name__ == '__main__':
    a = [x for x in sys.argv[1:] if x != '--plants']
    src = a[0] if a else os.path.join(HERE, '..', 'src')
    sys.exit(plants(src) if '--plants' in sys.argv else run(src))
