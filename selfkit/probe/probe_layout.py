# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 The Prism authors
# Probe: zero/non-zero map of the header area, gap bytes between stored sections, and whether
# clear fields are equal between two SELFs. Prints no key-like bytes (only booleans / lengths).
import struct, sys

def u32(b, o): return struct.unpack_from('>I', b, o)[0]
def u64(b, o): return struct.unpack_from('>Q', b, o)[0]

files = [open(p, 'rb').read() for p in sys.argv[1:3]]
for b in files:
    hl = u64(b, 16)
    rows = ''.join('0' if not any(b[o:o+16]) else 'x' for o in range(0x200, hl, 16))
    print('rows from 0x200 step 0x10:', rows)
    s = u64(b, 0x48)
    ends = []
    for i in range(3):
        q = s + 32*i
        ends.append((u64(b, q), u64(b, q+8)))
    shdr = u64(b, 0x40)
    for i, (o, n) in enumerate(ends):
        nxt = ends[i+1][0] if i + 1 < len(ends) else shdr
        gap = b[o+n:nxt]
        print(' sec%d end %x next %x gap len %d allzero %s' % (i, o+n, nxt, len(gap), not any(gap)))
a, c = files
print('clear 0..0x260 equal except:', [hex(i) for i in range(0x260) if a[i] != c[i]])
# supplemental type 2 at 0x220: const @+0x10 (0x14), digest @+0x24 (0x14), sysver @+0x38
print('supp2 const equal', a[0x230:0x244] == c[0x230:0x244], 'digest equal', a[0x244:0x258] == c[0x244:0x258],
      'sysver equal', a[0x258:0x260] == c[0x258:0x260])
print('supp1 equal', a[0x1f0:0x220] == c[0x1f0:0x220])
print('header 0x260..0x600 equal', a[0x260:0x600] == c[0x260:0x600])
sa, sc = u64(a, 0x40), u64(c, 0x40)
print('shdr tables equal', a[sa:] == c[sc:])
