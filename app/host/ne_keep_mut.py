#!/usr/bin/env python3
"""The next update (Bananafuzzbuddy 12-24): planted mistakes in a COPY of src/ne_keep.c, each run through host/ne_keep_test.sh.
Caught = the test fails on its own FAIL lines (or a sanitizer stops it). A plant whose text is not found exactly once,
or that does not compile, is BROKEN. The unchanged file must pass first.

    python3 host/ne_keep_mut.py
"""
import os, shutil, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, '..', 'src')
PLANTS = [
    ('one kept file counts as kept', 'return o->exists(NE_KEEP_KEYS) && o->exists(NE_KEEP_CURVES);', 'return o->exists(NE_KEEP_KEYS) || o->exists(NE_KEEP_CURVES);'),
    ('an empty file is taken as keys', ' && K->kn && K->cn)\n		return 0;', ')\n		return 0;'),
    ('half a pair stays held', '	ne_keys_wipe(K);\n	return -1;\n}\n\nint ne_keys_get', '	return -1;\n}\n\nint ne_keys_get'),
    ('the kept copy wins over the stick', '	memset(K, 0, sizeof *K);\n	for (i = 0; i < 8; i++)', '	memset(K, 0, sizeof *K);\n	if (ne_keep_have(o) && !pair_read(o, NE_KEEP_KEYS, NE_KEEP_CURVES, K))\n	{\n		K->from = NE_KEYS_KEPT;\n		return K->from;\n	}\n	for (i = 0; i < 8; i++)'),
    ('only four USB ports are looked at', 'for (i = 0; i < 8; i++)', 'for (i = 0; i < 4; i++)'),
    ('a stick is reported as the kept copy', '			K->from = NE_KEYS_STICK;', '			K->from = NE_KEYS_KEPT;'),
    ('an unreadable stick ends the search', '		break;	/* as before 12-24', '		return NE_KEYS_NONE;	/* as before 12-24'),
    ('no log line for an unreadable stick', '		o->log("keys: a PRISM_KEYS stick is in a port but could not be read");\n', ''),
    ('the read-back compares the length only', 'bn == n && !memcmp(b, d, (size_t)n);', 'bn == n;'),
    ('deleted without zeros', '		memset(b, 0, (size_t)bn);\n		o->write(path, b, bn);', '		;'),
    ('zeros written, file not deleted', '	free(b);\n	o->unlink(path);', '	free(b);'),
    ('forget leaves the half-made files', '	shred(o, NEW_KEYS);\n	shred(o, NEW_CURVES);\n	retire(o);', '	retire(o);'),
    ('forget leaves the curves', '	shred(o, OLD_KEYS);\n	shred(o, NE_KEEP_CURVES);\n}', '	shred(o, OLD_KEYS);\n}'),
    ('forget leaves a keys file an earlier stop renamed away', '	shred(o, OLD_KEYS);	/* one left by an earlier stop */\n', ''),
    ('the old pair is zeroed in place (a stop leaves a broken pair that counts as kept)', '	if (o->exists(NE_KEEP_KEYS) && o->rename(NE_KEEP_KEYS, OLD_KEYS))\n		shred(o, NE_KEEP_KEYS);	/* the rename failed: in place then */', '	shred(o, NE_KEEP_KEYS);'),
    ('no size limit', ' || K->kn > NE_KEEP_MAX || K->cn > NE_KEEP_MAX)', ')'),
    ('the limit is one byte short', 'K->kn > NE_KEEP_MAX ||', 'K->kn >= NE_KEEP_MAX ||'),
    ('the same keys are written again', '	if (ne_keep_have(o) && holds(o, NE_KEEP_KEYS, K->k, K->kn) && holds(o, NE_KEEP_CURVES, K->c, K->cn))\n		return 0;', '	if (0)\n		return 0;'),
    ('kept when only the keys file matches', 'holds(o, NE_KEEP_KEYS, K->k, K->kn) && holds(o, NE_KEEP_CURVES, K->c, K->cn))\n		return 0;	/* already kept', 'holds(o, NE_KEEP_KEYS, K->k, K->kn))\n		return 0;	/* already kept'),
    ('no read-back of the new files', '	    || !holds(o, NEW_KEYS, K->k, K->kn) || !holds(o, NEW_CURVES, K->c, K->cn))\n	{\n		shred(o, NEW_KEYS);', ')\n	{\n		shred(o, NEW_KEYS);'),
    ('a failed write leaves its part behind', '		shred(o, NEW_KEYS);\n		shred(o, NEW_CURVES);\n		return -1;	/* the pair kept before', '		return -1;	/* the pair kept before'),
    ('the new keys go in beside the old curves', '	retire(o);\n	if (o->exists(NE_KEEP_KEYS) || o->exists(NE_KEEP_CURVES)\n	    || o->rename(NEW_CURVES, NE_KEEP_CURVES) || o->rename(NEW_KEYS, NE_KEEP_KEYS)', '	shred(o, NE_KEEP_KEYS);\n	if (o->rename(NEW_KEYS, NE_KEEP_KEYS) || (shred(o, NE_KEEP_CURVES), 0) || o->rename(NEW_CURVES, NE_KEEP_CURVES)'),
    ('no check after the files are in place', '	    || !holds(o, NE_KEEP_KEYS, K->k, K->kn) || !holds(o, NE_KEEP_CURVES, K->c, K->cn))\n	{\n		ne_keep_forget(o);', ')\n	{\n		ne_keep_forget(o);'),
    ('a failed swap leaves what it has', '	{\n		ne_keep_forget(o);\n		return -1;\n	}\n	return 0;', '	{\n		return -1;\n	}\n	return 0;'),
    ('"keep" off keeps the kept copy', '		const int f = ne_keep_forget(o);\n\n		if (f > 0)', '		const int f = 1;\n\n		if (f > 0)'),
    ('"keep" off says nothing was deleted', '		return f > 0 ? 2 : f < 0 ? -2 : 0;', '		return f < 0 ? -2 : 0;'),
    ('"keep" off says deleted when the delete failed', '		return f > 0 ? 2 : f < 0 ? -2 : 0;', '		return f != 0 ? 2 : 0;'),
    ('forget says deleted without a look at the disk', '	if (any_left(o))	/* looked at', '	if (0)	/* looked at'),
    ('forget counts only the pair as "was there"', '	const int had = any_left(o);', '	const int had = o->exists(NE_KEEP_KEYS) || o->exists(NE_KEEP_CURVES);'),
    ('the look after a delete misses the half-made files', "	return o->exists(NE_KEEP_KEYS) || o->exists(NE_KEEP_CURVES) || o->exists(OLD_KEYS) || o->exists(NEW_KEYS)\n	       || o->exists(NEW_CURVES);", '	return o->exists(NE_KEEP_KEYS) || o->exists(NE_KEEP_CURVES) || o->exists(OLD_KEYS);'),
    ('keys from the kept copy are written again', '	if (K->from == NE_KEYS_KEPT)\n		return 1;	/* they came', '	if (0)\n		return 1;	/* they came'),
    ('kept whatever the keys came from', '	if (K->from != NE_KEYS_STICK)\n		return 0;\n', ''),
    ('a store that failed says kept', '		o->log("keys: could not be kept on this console (the stick is needed for the next Update)");\n		return -1;', '		o->log("keys: could not be kept on this console (the stick is needed for the next Update)");\n		return 1;'),
    ('no log line when the keys could not be kept', '		o->log("keys: could not be kept on this console (the stick is needed for the next Update)");\n', ''),
    ('the box reads the same with keep on and off', '	return keep ? "Keys: PRISM_KEYS stick, then kept here (Triangle: no)"\n		: "Keys: PRISM_KEYS stick, not kept here (Triangle: keep)";', '	return "Keys: PRISM_KEYS stick, then kept here (Triangle: no)";'),
    ('the box ignores a kept copy', '	if (kept)\n		return keep ?', '	if (0)\n		return keep ?'),
    ('wipe frees without zeroing nothing else: the count stays', '	K->kn = K->cn = 0;\n', ''),
]

def run(srcdir):
    r = subprocess.run(['bash', os.path.join(HERE, 'ne_keep_test.sh'), srcdir], capture_output=True, text=True)
    out = r.stdout + r.stderr
    if 'BROKEN' in out: return 'broken', out
    return ('pass' if r.returncode == 0 else 'fail'), out

st, out = run(SRC)
if st != 'pass':
    print(out[-800:]); sys.exit('the unchanged ne_keep.c does not pass')
missed = broken = 0
for what, old, new in PLANTS:
    d = tempfile.mkdtemp(prefix='ne_keep_mut_')
    try:
        for f in ('ne_keep.c', 'ne_keep.h', 'ne_install.h'):
            shutil.copy(os.path.join(SRC, f), d)
        p = os.path.join(d, 'ne_keep.c')
        t = open(p, encoding='utf-8', newline='').read()
        if t.count(old) != 1:
            print('BROKEN (text found %d times): %s' % (t.count(old), what)); broken += 1; continue
        open(p, 'w', encoding='utf-8', newline='').write(t.replace(old, new))
        st, out = run(d)
        if st == 'broken':
            print('BROKEN (does not compile): %s' % what); broken += 1
        elif st == 'pass':
            print('NOT CAUGHT: %s' % what); missed += 1
        else:
            why = [l for l in out.splitlines() if l.startswith('FAIL') or 'Sanitizer' in l or 'runtime error' in l]
            print('caught: %s | %s' % (what, (why[0] if why else 'exit code')[:110]))
    finally:
        shutil.rmtree(d, ignore_errors=True)
print('ne_keep planted mistakes: %d, not caught: %d, broken: %d' % (len(PLANTS), missed, broken))
sys.exit(1 if missed or broken else 0)
