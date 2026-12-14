# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 The Prism authors
# Probe: print CLEAR header fields of a SELF (layout per psdevwiki). Prints no key-like bytes.
import struct, sys

def u16(b, o): return struct.unpack_from('>H', b, o)[0]
def u32(b, o): return struct.unpack_from('>I', b, o)[0]
def u64(b, o): return struct.unpack_from('>Q', b, o)[0]

for path in sys.argv[1:]:
    b = open(path, 'rb').read()
    print('==', path.split('/')[-1], 'size', hex(len(b)))
    print('SCE magic', b[0:4], 'ver', u32(b,4), 'attr', hex(u16(b,8)), 'cat', u16(b,10),
          'f0C', hex(u32(b,12)), 'file_off(hdrlen)', hex(u64(b,16)), 'file_size', hex(u64(b,24)))
    names = ['ext_ver','appinfo','ehdr','phdr','shdr','segext','verhdr','supp','supp_size','pad']
    ext = {n: u64(b, 0x20 + 8*i) for i, n in enumerate(names)}
    print('ext', {k: hex(v) for k, v in ext.items()})
    a = ext['appinfo']
    print('appinfo auth', hex(u64(b,a)), 'vendor', hex(u32(b,a+8)), 'type', u32(b,a+12),
          'ver', hex(u64(b,a+16)), 'pad', hex(u64(b,a+24)))
    e = ext['ehdr']
    print('ELF ident', b[e:e+8].hex(), 'type', hex(u16(b,e+16)), 'mach', hex(u16(b,e+18)),
          'phoff', hex(u64(b,e+32)), 'shoff', hex(u64(b,e+40)), 'ehsize', u16(b,e+52),
          'phentsize', u16(b,e+54), 'phnum', u16(b,e+56), 'shentsize', u16(b,e+58),
          'shnum', u16(b,e+60), 'shstrndx', u16(b,e+62))
    phnum = u16(b,e+56); shnum = u16(b,e+60)
    p = ext['phdr']
    for i in range(phnum):
        q = p + 56*i
        print(' ph%d type %x flags %x off %x vaddr %x filesz %x memsz %x align %x' % (
            i, u32(b,q), u32(b,q+4), u64(b,q+8), u64(b,q+16), u64(b,q+32), u64(b,q+40), u64(b,q+48)))
    s = ext['segext']
    for i in range(phnum):
        q = s + 32*i
        print(' segext%d off %x size %x comp %d unk %d enc %d' % (
            i, u64(b,q), u64(b,q+8), u32(b,q+16), u32(b,q+20), u64(b,q+24)))
    v = ext['verhdr']
    print('verhdr', [hex(u32(b,v+4*i)) for i in range(4)])
    c = ext['supp']; end = c + ext['supp_size']
    while c < end:
        t, sz, nx = u32(b,c), u32(b,c+4), u64(b,c+8)
        print(' supp type', t, 'size', hex(sz), 'next', nx, 'at', hex(c))
        if sz == 0: break
        c += sz
    sh = ext['shdr']
    print('shdr table at', hex(sh), 'shnum', shnum, 'end', hex(sh + 64*shnum))
    for i in range(shnum):
        q = sh + 64*i
        if q + 64 > len(b): print(' shdr out of file'); break
        print(' sh%d name %x type %x off %x size %x' % (i, u32(b,q), u32(b,q+4), u64(b,q+24), u64(b,q+32)))
    print('metadata info at', hex(0x20 + u32(b,12)) if True else '')
