#!/usr/bin/env python3
"""Cuts the console model table and model_family() out of src/check.c, as they are, into a file a PC test can link
(the rest of check.c needs the PS3). usage: model_cut.py <src/check.c> <out.c>. From the review of 0.99 test 3."""
import re, sys


def one(pat, t, what):
    m = re.findall(pat, t, re.S)
    if len(m) != 1:
        sys.exit('BROKEN: %s is there %d times' % (what, len(m)))
    return m[0]


t = open(sys.argv[1], encoding='utf-8', errors='replace').read().replace('\r\n', '\n')
table = one(r'static const struct\n\{\n\tint code, family;\n.*?\n\} models\[\] = \{\n.*?\n\};\n', t, 'the model table')
fn = one(r'int model_family\(int code\)\n\{\n.*?\n\}\n', t, 'model_family()')
open(sys.argv[2], 'w', encoding='utf-8', newline='\n').write("/* src/check.c's own text, cut out as it is by host/model_cut.py */\n" + table + '\n' + fn)
