#!/usr/bin/env python3
"""The next update (Bananafuzzbuddy 12-24): the keys kept on the console. What host/ne_keep_test.c cannot see, because it lies in
console code (src/ne_prism.c, src/settings.c, src/logcopy.c): WHERE the kept keys are used, kept and deleted.
A text check of the source: it proves the lines are there and in order, not that a console runs them.

    python3 host/ne_keep_wiring_test.py [SRC_DIR]            exit code = failed checks
    python3 host/ne_keep_wiring_test.py --plants             every planted mistake must fail at least one check
"""
import os, re, sys, tempfile, shutil
HERE = os.path.dirname(os.path.abspath(__file__))

def body(text, head):
    """the text of the function whose first line starts with `head`, from its { to the matching }"""
    a = text.index(head)
    i = text.index('{', a)
    depth, j = 0, i
    while True:
        if text[j] == '{': depth += 1
        elif text[j] == '}':
            depth -= 1
            if depth == 0: return text[i:j + 1]
        j += 1

def run(src, quiet=False):
    rd = lambda n: open(os.path.join(src, n), encoding='utf-8', newline='').read().replace('\r\n', '\n')
    P, S, L, K, KH = rd('ne_prism.c'), rd('settings.c'), rd('logcopy.c'), rd('ne_keep.c'), rd('ne_keep.h')
    fails = [0]; n = [0]
    def ok(what, good):
        n[0] += 1
        if not good:
            fails[0] += 1
            if not quiet: print('FAIL', what)
    oi = body(P, 'static int own_install(')
    dry = body(P, 'static int own_dry(')
    rc = body(P, 'static int remove_core(')
    rm = body(P, 'int ne_prism_remove(')
    kf = body(P, 'int ne_prism_keys_forget(')
    # 1. where the keys come from
    ok('own_install takes the keys from ne_keys_get only (twice: Update check, Install)', oi.count('ne_keys_get(&ops, &K)') == 2 and 'PRISM_KEYS/' not in P)
    ok('no key path is built outside ne_keep.c', 'PRISM_KEYS/keys' in K and all('PRISM_KEYS/' not in t for t in (P, S, L)))
    # 2. kept only after an Install that worked, and only here
    ok('ne_keep_after is called once, in own_install', P.count('ne_keep_after(') == 1 and oi.count('ne_keep_after(&ops, &K, keep)') == 1)
    i_inst, i_fail, i_after = oi.find('r = ne_install(&ops, cand, on, msg, n);'), oi.find('if (r < 0)', oi.find('r = ne_install(&ops, cand')), oi.find('ne_keep_after(')
    ok('ne_keep_after comes after ne_install and after its failure return', 0 < i_inst < i_fail < i_after)
    fail_block = oi[i_fail:oi.index('}', i_fail) + 1]
    ok('a failed ne_install returns before any keeping', 'return r;' in fail_block and 'ne_keys_wipe(&K);' in fail_block and 'ne_keep' not in fail_block)
    ok('ne_keep_store is called by ne_keep_after only', P.count('ne_keep_store') == 0 and S.count('ne_keep_store') == 0 and K.count('ne_keep_store(o, K)') == 1)
    # 3. the player's choice: read once, back to "keep" at once
    ok('own_install reads the choice once and sets it back', 'const int keep = keep_want;' in oi and 'keep_want = 1;' in oi and oi.index('const int keep = keep_want;') < oi.index('keep_want = 1;') < oi.index('if ('))
    ok('the choice starts as keep', 'static int keep_want = 1;' in P and 'static int st_keep = 1, st_kept;' in S)
    ok('the box sets keep again each time it opens, and looks the kept copy up once', re.search(r'st_ask = 1;\s*st_yes = 0;\s*st_keep = 1;[^\n]*\n\s*st_kept = ne_prism_keys_kept\(\);', S) is not None and S.count('ne_prism_keys_kept()') == 1)
    ok('Triangle flips the choice only in the netemu Install box', S.count('st_keep ^= 1;') == 1 and re.search(r'else if \(\(pressed & PAD_TRIANGLE\) && chk\.nonbc && ne_ship_own\(\)\s*&& ne_row\(chk\.cobra, chk\.ne, ne_ship, chk\.hen\) != NE_ROW_REMOVE\)\s*st_keep \^= 1;', S) is not None)
    ok('the choice is handed over only with Install, on a console without PS2 hardware', S.count('ne_prism_keep_set(') == 1 and re.search(r'if \(chk\.nonbc && setup\)\s*ne_prism_keep_set\(st_keep\);', S) is not None)
    ok('the box shows the line of ne_keep.c', S.count('ne_keep_line(st_kept, st_keep)') == 1)
    # 4. deleted: by the player's Remove, never by the Remove inside an Update
    ok('remove_core deletes no keys', 'ne_keep' not in rc and 'NE_KEEP' not in rc)
    ok("the player's Remove deletes whatever is kept after a Remove that worked, with no test of which files are there",
       re.search(r'int r = remove_core\(msg, n\);\s*if \(r >= 0\)\s*\{[^{}]*const int f = ne_keep_forget\(&ops\);', rm) is not None and 'p_exists' not in rm)
    ok('"deleted" is said only when the delete step looked and found nothing left', re.search(r'if \(f > 0\)\s*\{[^{}]*were deleted[^{}]*\}\s*else if \(f < 0\)[^;]*could not be deleted', rm) is not None
       and re.search(r'if \(f > 0\)\s*\{[^{}]*were deleted[^{}]*\}\s*else if \(f < 0\)[^;]*could not be deleted', kf) is not None
       and re.search(r'else if \(kr == -2\)\s*snprintf\(msg, n, "PS2 netemu installed\. The keys kept here could not be deleted', oi) is not None)
    ok('the keys-only delete touches no flash and no netemu file', all(w not in kf for w in ('remove_core', 'ne_remove', 'ne_install', 'p_write', 'p_blind', 'NE_FLASH', 'sysFsUnlink', 'p_rename')) and kf.count('ne_keep_forget(&ops)') == 1)
    ok('the Remove box offers it only with a kept copy, closes the box and returns nothing to do', re.search(r'else if \(\(pressed & PAD_TRIANGLE\) && chk\.nonbc && ne_ship_own\(\) && st_kept\)\s*\{[^{}]*st_ask = 0;\s*ne_prism_keys_forget\(m, sizeof m\);\s*ui_say\(m\);\s*\}\s*return DO_NOTHING;', S) is not None and S.count('ne_prism_keys_forget(') == 1)
    ok('the Update inside own_install uses remove_core', oi.count('remove_core(msg, n)') == 1 and 'ne_prism_remove(' not in oi)
    ok('ne_keep_forget: only the Remove and the keys-only delete here, and ne_keep.c', P.count('ne_keep_forget(') == 2 and S.count('ne_keep_forget') == 0)
    # 5. the Update checks the keys BEFORE the older netemu comes out
    i_dry, i_rm = oi.find('r = own_dry(&K, msg, n);'), oi.find('remove_core(msg, n)')
    ok('own_dry runs before remove_core, and its failure returns', 0 < i_dry < i_rm and re.search(r'r = own_dry\(&K, msg, n\);\s*if \(r\)\s*\{\s*ne_keys_wipe\(&K\);\s*return r;\s*\}', oi) is not None)
    # the keys that passed the check are the keys that install: not wiped and not read again in between
    upd = oi[i_dry:oi.index('ne_own_prepare(')]
    ok('an Update holds the keys from the check to the install', re.search(r'ne_keys_wipe\(&K\);(?!\s*(return|snprintf|free))', upd) is None
       and 'if (K.from == NE_KEYS_NONE && ne_keys_get(&ops, &K) == NE_KEYS_NONE)' in upd)
    ok('own_dry builds from Prism\'s copy of the original, checked against the record', 'p_read(NE_BACKUP, &stock, &sn)' in dry and 'strcmp(sh, own_stock)' in dry and 'ne_own_prepare(' in dry and 'free(cand);' in dry)
    ok('own_dry writes nothing', all(w not in dry for w in ('p_write', 'ne_install', 'ne_remove', 'p_rename', 'p_blind', 'sysFsUnlink')))
    # 6. the keys leave memory on every way out of own_install
    rets = [m.start() for m in re.finditer(r'\breturn\b', oi)]
    first_get = oi.index('ne_keys_get(&ops, &K)')
    bad, prev = [], first_get
    for r_ in rets:
        if r_ < first_get: continue
        seg = oi[prev:r_]       # what runs between the return before and this one
        prev = r_
        # a way out without a wipe is right only where none were found
        if 'ne_keys_wipe(&K);' not in seg and 'ne_keys_get(&ops, &K) == NE_KEYS_NONE' not in seg:
            bad.append(oi[r_:r_ + 20])
    ok('every return of own_install after the keys were read wipes them (%s)' % bad, not bad)
    ok('the keys are never part of a log line or a message', not re.search(r'(p_log|snprintf|fprintf|printf)\([^;]*\bK(\.|->)(k|c)\b', P + K) and 'o->log(' in K and not re.search(r'o->log\([^;]*%', K))
    ok('ne_own_prepare gets the keys from K', oi.count('(const char *)K.k, (size_t)K.kn, K.c, (size_t)K.cn') == 1)
    # 7. nothing else touches the kept copy
    ok('the logs to USB never read the backup folder or the keys', all(w not in L for w in ('prism_backup', 'NE_KEEP', 'NE_BACKUP', 'PRISM_KEYS', 'ne_keep')))
    others = [f for f in sorted(os.listdir(src)) if f.endswith(('.c', '.h')) and f not in ('ne_keep.c', 'ne_keep.h', 'ne_prism.c', 'settings.c')]
    hit = [f for f in others if re.search(r'NE_KEEP_|ne_keep_|ne_keys_', open(os.path.join(src, f), encoding='utf-8', errors='replace').read())]
    ok('no other source file names the kept keys (%s)' % hit, not hit)
    ok('the kept copy lies under the backup folder, never under /dev_hdd0/tmp', '#define NE_KEEP_DIR\tNE_BACKUP_DIR "/keys"' in KH and '/dev_hdd0/tmp' not in K + KH)
    if not quiet:
        print('ne_keep_wiring_test: %d checks, %d failed' % (n[0], fails[0]))
    return fails[0]

PLANTS = [  # (what, file, old, new)
    ('kept before the Install is known to have worked', 'ne_prism.c', '	r = ne_install(&ops, cand, on, msg, n);\n', '	kr = ne_keep_after(&ops, &K, keep);\n	r = ne_install(&ops, cand, on, msg, n);\n'),
    ('kept whatever the player chose', 'ne_prism.c', 'ne_keep_after(&ops, &K, keep)', 'ne_keep_after(&ops, &K, 1)'),
    ('the choice is not set back after an Install', 'ne_prism.c', '	keep_want = 1;	/* one Install long */\n', ''),
    ('the Update removes with the player\'s Remove (deletes the kept keys mid-way)', 'ne_prism.c', '		r = remove_core(msg, n);', '		r = ne_prism_remove(msg, n);'),
    ('the Update does not check the keys first', 'ne_prism.c', '		r = own_dry(&K, msg, n);\n', '		r = 0;\n'),
    ('the check comes after the Remove', 'ne_prism.c', '		r = own_dry(&K, msg, n);\n		if (r)\n		{\n			ne_keys_wipe(&K);\n			return r;\n		}\n',
     '		r = remove_core(msg, n);\n		if (r < 0)\n		{\n			ne_keys_wipe(&K);\n			return r;\n		}\n		r = own_dry(&K, msg, n);\n		if (r)\n		{\n			ne_keys_wipe(&K);\n			return r;\n		}\n'),
    ('the keys are read a second time for the install (a pulled stick changes them)', 'ne_prism.c', '		p_log("own patch: Update: the older Prism netemu comes out first");\n', '		ne_keys_wipe(&K);\n		p_log("own patch: Update: the older Prism netemu comes out first");\n'),
    ('the install always reads the keys again', 'ne_prism.c', '	if (K.from == NE_KEYS_NONE && ne_keys_get(&ops, &K) == NE_KEYS_NONE)', '	if (ne_keys_get(&ops, &K) == NE_KEYS_NONE)'),
    ('the keys stay in memory when the Remove of an Update fails', 'ne_prism.c', '		if (r < 0)\n		{\n			ne_keys_wipe(&K);\n			return r;\n		}\n		pins_refresh();', '		if (r < 0)\n			return r;\n		pins_refresh();'),
    ('the Remove deletes only when the pair is there (half-made files stay)', 'ne_prism.c', '	if (r >= 0)\n	{\n		/* whatever is there', '	if (r >= 0 && (p_exists(NE_KEEP_KEYS) || p_exists(NE_KEEP_CURVES)))\n	{\n		/* whatever is there'),
    ('the Remove says "deleted" whatever the delete step found', 'ne_prism.c', '		if (f > 0)\n		{\n			p_log("keys: the copy kept on this console was deleted with the Remove");', '		if (f != 0)\n		{\n			p_log("keys: the copy kept on this console was deleted with the Remove");'),
    ('the keys-only delete also removes the netemu', 'ne_prism.c', "	const int f = ne_keep_forget(&ops);\n\n	if (f > 0)\n	{\n		p_log(\"keys: the copy kept on this console was deleted (the player's choice, SETTINGS)\");", "	const int f = remove_core(msg, n) < 0 ? -1 : ne_keep_forget(&ops);\n\n	if (f > 0)\n	{\n		p_log(\"keys: the copy kept on this console was deleted (the player's choice, SETTINGS)\");"),
    ('Triangle in the Remove box starts the Remove', 'settings.c', '			ne_prism_keys_forget(m, sizeof m);\n			ui_say(m);\n		}\n', '			ne_prism_keys_forget(m, sizeof m);\n			ui_say(m);\n			return DO_UNSETUP;\n		}\n'),
    ('Triangle deletes keys in the Remove box without a kept copy shown', 'settings.c', 'else if ((pressed & PAD_TRIANGLE) && chk.nonbc && ne_ship_own() && st_kept)', 'else if ((pressed & PAD_TRIANGLE) && chk.nonbc && ne_ship_own())'),
    ('the Remove keeps the keys', 'ne_prism.c', '		const int f = ne_keep_forget(&ops);\n\n		if (f > 0)\n		{\n			p_log("keys: the copy kept on this console was deleted with the Remove");', '		const int f = 1;\n\n		if (f > 0)\n		{\n			p_log("keys: the copy kept on this console was deleted with the Remove");'),
    ('the keys stay in memory when prepare fails', 'ne_prism.c', '			snprintf(msg, n, MSG_KEPT_BAD);\n		ne_keys_wipe(&K);\n		free(stock);', '			snprintf(msg, n, MSG_KEPT_BAD);\n		free(stock);'),
    ('the keys stay in memory when the flash write fails', 'ne_prism.c', '		ne_keys_wipe(&K);\n		sysFsUnlink(NE_OWN_RECORD ".new");', '		sysFsUnlink(NE_OWN_RECORD ".new");'),
    ('a key byte in the log', 'ne_prism.c', '	p_log(K.from == NE_KEYS_KEPT ?', '	snprintf(line, sizeof line, "%.8s", (const char *)K.k);\n	p_log(K.from == NE_KEYS_KEPT ?'),
    ('the choice starts as do-not-keep', 'settings.c', 'static int st_keep = 1, st_kept;', 'static int st_keep = 0, st_kept;'),
    ('the box does not set keep again when it opens', 'settings.c', '				st_keep = 1;	/* keeping the keys is the default (Bananafuzzbuddy 12-24); Triangle in the box says no */\n', ''),
    ('Triangle flips the choice in the Remove box too', 'settings.c', '			 && ne_row(chk.cobra, chk.ne, ne_ship, chk.hen) != NE_ROW_REMOVE)\n			st_keep ^= 1;', ')\n			st_keep ^= 1;'),
    ('the choice is never handed over', 'settings.c', '					ne_prism_keep_set(st_keep);', '					;'),
    ('the box shows a fixed line', 'settings.c', 'ne_keep_line(st_kept, st_keep)', 'ne_keep_line(0, 1)'),
    ('the logs to USB take the kept keys', 'logcopy.c', '#define DST_NAME', '#define KEYS_TOO "/dev_hdd0/prism_backup/keys/keys"\n#define DST_NAME'),
    ('the kept copy lies with the logs', 'ne_keep.h', '#define NE_KEEP_DIR\tNE_BACKUP_DIR "/keys"', '#define NE_KEEP_DIR\t"/dev_hdd0/tmp/prism_keys"'),
]

def plants(src):
    missed = broken = 0
    for what, fn, old, new in PLANTS:
        d = tempfile.mkdtemp(prefix='ne_keep_wiring_')
        try:
            for f in os.listdir(src):
                if f.endswith(('.c', '.h')): shutil.copy(os.path.join(src, f), d)
            p = os.path.join(d, fn)
            t = open(p, encoding='utf-8', newline='').read()
            crlf = '\r\n' in t
            t = t.replace('\r\n', '\n')
            if t.count(old) != 1:
                print('BROKEN (text found %d times): %s' % (t.count(old), what)); broken += 1; continue
            t = t.replace(old, new)
            open(p, 'w', encoding='utf-8', newline='').write(t.replace('\n', '\r\n') if crlf else t)
            try:
                f = run(d, quiet=True)
            except Exception as e:      # a check that cannot find its function is a catch too
                f = 1
            if f == 0:
                print('NOT CAUGHT:', what); missed += 1
        finally:
            shutil.rmtree(d, ignore_errors=True)
    print('ne_keep_wiring planted mistakes: %d, not caught: %d, broken: %d' % (len(PLANTS), missed, broken))
    return missed + broken

if __name__ == '__main__':
    src = os.path.join(HERE, '..', 'src')
    if len(sys.argv) > 1 and sys.argv[1] == '--plants':
        if run(src, quiet=True): sys.exit('the unchanged source fails: run without --plants first')
        sys.exit(1 if plants(src) else 0)
    if len(sys.argv) > 1: src = sys.argv[1]
    sys.exit(1 if run(src) else 0)
