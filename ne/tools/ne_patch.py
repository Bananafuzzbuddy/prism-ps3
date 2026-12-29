"""NE: build the patched ps2_netemu.self (loader in the gap + 8 redirected call sites), sign it,
and prove what it is. Also packs the HDD module (prism_ne.bin).

  python ne_patch.py signtest            re-sign the UNMODIFIED mule ELF, decrypt it back, compare
  python ne_patch.py pack                out/prism_ne_raw.bin -> out/prism_ne.bin (CRC, window checks)
  python ne_patch.py build               out/ne_ldr.* -> out/ps2_netemu_ne.elf + out/ps2_netemu_ne.self
  python ne_patch.py verify <self>       decrypt a SELF and check it against out/ps2_netemu_ne.elf

Every check prints PASS/FAIL and the script exits non-zero on the first FAIL.
Signing: scetool 0.2.9 (ps3tools) with Cobra's own command line (ps2netemu_gen main.c), --template
the mule's flash SELF. scetool's keys file has no 04.90 LV2 entry, so a temporary copy of the
scetool folder gets one, made from the file's own 4.21 lv2ldr entry (revision 0000: the same
erk/riv selfdec.py decrypts the flash file with). No key material is stored in lr/netemu.
"""
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
NE = os.path.dirname(HERE)
OUT = os.environ.get("NE_OUT") or os.path.join(NE, "out")   # NE_OUT: a mutant build (ne58pad)
SW = os.environ.get("NE_SW") or os.path.dirname(os.path.dirname(NE))	# the folder holding lr/ and re/ (Sony files stay local)
MULE_ELF = os.path.join(SW, r"re\work\ps2_netemu.elf")
MULE_SELF = os.path.join(SW, r"dev_flash\ps2emu\ps2_netemu.self")
MULE_SHA1 = "e92af025a1c298a2141f971a0135f40348d34ac4"
SCETOOL_DIR = os.path.join(SW, r"ps3tools\ps3tools\tools\scetool")
SELFDEC = os.path.join(SW, r"re\tools\selfdec.py")

LDR_BASE, LDR_END = 0x290400, 0x291F00
MOD_BASE, MOD_END = 0x292000, 0x2FF000
# ABI 2 (11-30): netemu maps EA 0..0x800000 read-only at run time, so every mutable byte of NE lives in its data
# area above _end (0x3175480), in a window netemu's boot clear is patched to zero (ne.h NE_DATA_*).
DATA_BASE, DATA_END = 0x3176000, 0x31D0000
SLOTS = DATA_BASE
MOD_DATA = DATA_BASE + 0x1000
CLEAR_START, CLEAR_END_OLD = 0xB20A00, 0x3175480
CLEAR_HI, CLEAR_LO = 0x154, 0x158            # lis r3,hi ; ori r3,r3,lo   (the boot bss clear: std, addi 8, cmpw, bne)


def lis_r3(v):
    return 0x3C600000 | (v >> 16)


def ori_r3(v):
    return 0x60630000 | (v & 0xFFFF)
GAP_START, GAP_END = 0x2903B4, 0x2FF940


def bl_word(site, target):
    return 0x48000001 | ((target - site) & 0x03FFFFFC)


# (site, original target, loader entry symbol)
CALLS = [
    (0x135F70, 0x3960, "ne_tr_open_iso"),
    (0x136FF4, 0x3960, "ne_tr_open_iso"),
    (0x135FAC, 0x39B0, "ne_tr_fstat_iso"),
    (0x1360B8, 0x3A00, "ne_tr_read_iso_size"),
    (0x12E520, 0x3A50, "ne_tr_open_config"),
    (0x12E544, 0x3AA0, "ne_tr_read_config_size"),
    (0x12E578, 0x3AF0, "ne_tr_decrypt_config"),
    (0x17F148, 0x122A4C, "ne_tr_jit"),        # ABI 3 (ne16): netemu's JIT translator, before its own EE patcher
    (0x275A88, 0x2795B8, "ne_tr_pmkey"),      # ABI 5 (ne34): PS-button menu key dispatcher
]
# ABI 5 (ne34): the footer drawer 0x26d9f8's battery label draws (ids 15/16/17/19), re_notes/netemu_ps_menu_2026-12-09.md
PM_LABEL_SITES = [0x26DAC0, 0x26DAE4, 0x26DF60, 0x26DF88, 0x26DFC0, 0x26DFF4, 0x26E044]
CALLS += [(s, 0x27E538, "ne_tr_pmlabel") for s in PM_LABEL_SITES]
# ne58pad (MODULE_SPEC part C): the pad read in netemu's poll 0xBC168, `bl 0xD0BAC` at 0xBC240 (its only call). The loader's entry calls it and
# fills the 12 pressure halfwords of a no-pressure (0x74) record. It needs no module and no cfg.
PADREAD = 0xD0BAC
# ne65cht: calls that go straight to an entry (NE_ENTRY) in the MODULE, not the loader: (site, original target, module symbol).
MOD_CALLS = [(0x11DED8, 0x170DA0, "ne_tick")]    # SYS's main loop, before netemu's check for changed PS2 code (src/ne_cheat.c)
# ne77vo (12-25): the picture size for the TV, src/ne_vout.c. All eight and the word 0x262B48 (CARD_WORDS), or none
MOD_CALLS += [(0x262B30, 0x262664, "ne_vo_choose"), (0x262E24, 0x262664, "ne_vo_choose"),       # output chooser: at the start, for every picture
              (0x4A308, 0x2859F8, "ne_vo_draw"), (0x262F18, 0x276008, "ne_vo_list"),               # line length of the drawing
              (0x4A090, 0x285954, "ne_vo_buf"), (0x49510, 0x285954, "ne_vo_buf"),                 # address of the buffer: to draw, to show it again
              (0x1175FC, 0x11B35C, "ne_vo_av"), (0x117F28, 0x11B35C, "ne_vo_av")]                 # line length in the HDMI and the AV cable message
# ne78lat (12-25, test build): where the input delay comes from, src/ne_lat.c. Seven calls here, a word in CARD_CALLS
MOD_CALLS += [(0x497C0, 0x122D18, "ne_fix_frame"),                                                      # the emulated frame starts (ne81fix, then ne_lat_frame)
              (0x4A00C, 0x261F18, "ne_lat_start"), (0x4A230, 0x261F18, "ne_lat_late"),                 # a picture is started, or after it had to wait
              (0x49F40, 0x115EE4, "ne_lat_queued"), (0x4A188, 0x2859D4, "ne_fix_given"),               # its drawing is queued; handed to the graphics chip (ne79fix, then ne_lat_given)
              (0xBAF10, 0xBC168, "ne_lat_pads"), (0x127C14, 0xBC838, "ne_lat_read")]                   # controllers sampled; the game reads one
CALLS.append((0xBC240, PADREAD, "ne_tr_padread"))
# ne65bt (MODULE_SPEC part B): netemu's pad bring-up thread calls 0xBB6B8 (the PS3's own pads: start-list loop) at 0xBAAA0, before it sets the "pads ready"
# byte at 0xBAAB4. The loader's entry registers the pads of /tmp/prism_pads.bin around that call (scrub before it, key + record stores after it).
CALLS.append((0xBAAA0, 0xBB6B8, "ne_tr_padreg"))
# ABI 4 (ne17, 12-01): every `bl 0xb8f8c` (netemu's usleep) in netemu's USB code. The console's ~14 s from usbd's start
# to the first device is hub/port sequencing with fixed 0.1-0.5 s waits (re_notes D2); the module counts each by site
# and may shorten it (cfg usbms= / usbsite=). build checks this list against a scan of the mule ELF (USB_CODE range).
USLEEP = 0xB8F8C
USB_CODE = (0x54000, 0x86000)
USLEEP_SITES = [
    0x54E04, 0x54EA0, 0x54F24, 0x54FBC, 0x55ABC, 0x55E20, 0x55E98, 0x55F48, 0x55F70, 0x56380, 0x564BC, 0x5669C,
    0x56A24, 0x57094, 0x595E8, 0x59DD8, 0x59EA4, 0x5B2CC, 0x5B6D4, 0x5C458, 0x5C4A4, 0x5C64C, 0x5CADC, 0x5CB30,
    0x5CBB0, 0x5CCA8, 0x5DA0C, 0x63E68, 0x65540, 0x65590, 0x65AF4, 0x65B30, 0x67514, 0x67AB8, 0x6A404, 0x6BFE0,
    0x6C034, 0x6D95C, 0x6D998, 0x703D4, 0x70B50, 0x72800, 0x74884, 0x7584C, 0x75878, 0x758A4, 0x758D0, 0x758FC,
    0x75928, 0x75954, 0x75980, 0x759AC, 0x759D8, 0x75E0C, 0x75F84, 0x760E0, 0x76140, 0x77E90, 0x7827C, 0x793D0,
    0x7982C, 0x83BBC,
]
CALLS += [(s, USLEEP, "ne_tr_usleep") for s in USLEEP_SITES]
# ne75mc (12-24): true 32 MB cards, src/ne_card.c (why: its header). These five places call the MODULE's image directly, not the
# loader: netemu may load the cards before the first open_iso, and that code needs neither .data nor .bss.
CARD_CALLS = [
    (0x12A9BC, bl_word(0x12A9BC, 0x1ED5CC), "ne_mc_load"),      # the loader's read of the card file
    (0x128FC8, bl_word(0x128FC8, 0x1ED458), "ne_mc_save"),      # the saver's write
    (0x1290C0, bl_word(0x1290C0, 0x118A3C), "ne_mc_erase"),     # erase: memset
    (0x12A0F4, bl_word(0x12A0F4, 0x137534), "ne_mc_write"),     # write: mark the changed blocks
    (0x129C24, 0x3924FFFF, "ne_mc_read"),                       # read: addi r9,r4,-1 (done again by the hook)
    (0x4C99C, 0x57E0077A, "ne_fix_tv"),                         # ne79fix, then ne_lat_tv: TV interrupt, rlwinm r0,r31,0,29,29 (done again by the hook)
    (0xBAF24, 0x3D290013, "ne_fix_pads"),                       # ne79fix: when it looks at the pads again, addis r9,r9,0x13 (done by the hook)
]
# ... and the four stops that know only 8 MB move to the end of a 32 MB card; an erase starts at its block. Never without the calls:
# the first erase above 8.25 MB would wipe netemu's own record of the card (RUN, lr/netemu_card32_stress).
CARD_WORDS = [
    (0x12A094, 0x78840020, 0x54840036),     # clrldi r4,r4,0x20 -> rlwinm r4,r4,0,0,27: the page an erase starts at
    (0x129038, 0x2B843FFF, 0x2B84FFFF),     # erase: page > 0x3FFF -> > 0xFFFF
    (0x129068, 0x2B804000, 0x2B84FFF0),     # erase: page + 16 > 0x4000 -> page > 0xFFF0
    (0x12967C, 0x2B803FFF, 0x2B80FFFF),     # write
    (0x129BC4, 0x2B8B3FFF, 0x2B8BFFFF),     # read
    # quit (0x1123B8) asks the saver every 0.2 s whether the cards are saved: 10 times -> 40. A whole 32 MB card takes the card thread
    # about 3 s, and quitting in the middle would leave half of it on the disk
    (0x1123CC, 0x3BE0000A, 0x3BE00028),
    (0x262B48, 0x3CC003D6, 0x3CC001D6),     # ne77vo: the PS menu's memory ends at 0x3000000; the 1080 buffers follow (ne_vo_buf)
    # ne82fix (12-28): a DS3 on the cable, asked for a report when there is none (0x643A0): li r31,0x31 -> li r31,0. "49 bytes" with nothing copied made the
    # caller take the old memory in its buffer for a report; 0 is what the Bluetooth reader says. Always on. Tests: ne_tests_ds3.py
    (0x64400, 0x3BE00031, 0x3BE00000),
]
CDVD_JUMP = 0x1377C4      # lis r0,hi ; ori r0,r0,lo ; mtctr r0 ; bctr  (Cobra's long jump to 0x3B40)
CDVD_COBRA = 0x3B40

fails = 0


def check(ok, what):
    global fails
    print(("PASS  " if ok else "FAIL  ") + what)
    if not ok:
        fails += 1
        sys.exit(1)


# ------------------------------------------------------------------ ELF helpers

class Elf(object):
    def __init__(self, data):
        self.d = bytearray(data)
        phoff, = struct.unpack(">Q", self.d[0x20:0x28])
        phnum, = struct.unpack(">H", self.d[0x38:0x3A])
        self.segs = []
        for i in range(phnum):
            t, fl, off, va, pa, fsz, msz, al = struct.unpack(">IIQQQQQQ", self.d[phoff + 56 * i:phoff + 56 * (i + 1)])
            if t == 1:
                self.segs.append((va, off, fsz, msz, fl))

    def off(self, va, n=1):
        for va0, o, fsz, msz, fl in self.segs:
            if va0 <= va and va + n <= va0 + fsz:
                return o + va - va0
        raise ValueError("va %x not file-backed" % va)

    def w(self, va):
        o = self.off(va, 4)
        return struct.unpack(">I", self.d[o:o + 4])[0]

    def put_w(self, va, v):
        o = self.off(va, 4)
        self.d[o:o + 4] = struct.pack(">I", v)

    def put(self, va, b):
        o = self.off(va, len(b))
        self.d[o:o + len(b)] = b


def symtab(path):
    """name -> value from an ELF64 BE symbol table"""
    d = open(path, "rb").read()
    shoff, = struct.unpack(">Q", d[0x28:0x30])
    shentsize, shnum, shstrndx = struct.unpack(">HHH", d[0x3A:0x40])
    secs = [struct.unpack(">IIQQQQIIQQ", d[shoff + i * shentsize:shoff + (i + 1) * shentsize]) for i in range(shnum)]
    out = {}
    for s in secs:
        if s[1] == 2:      # SHT_SYMTAB
            strs = secs[s[6]]
            for k in range(s[5] // 24):
                nm, info, other, shndx, val, size = struct.unpack(">IBBHQQ", d[s[4] + 24 * k:s[4] + 24 * (k + 1)])
                o = strs[4] + nm
                name = d[o:d.index(b"\0", o)].decode()
                if name:
                    out[name] = val
    return out


def bl(site, target):
    rel = target - site
    assert -(1 << 25) <= rel < (1 << 25) and rel % 4 == 0
    return 0x48000001 | (rel & 0x03FFFFFC)


def lis_ori(addr):
    return [0x3C000000 | ((addr >> 16) & 0xFFFF), 0x60000000 | (addr & 0xFFFF), 0x7C0903A6, 0x4E800420]


def crc32_img(img):
    b = bytearray(img)
    b[16:20] = b"\0\0\0\0"
    return zlib.crc32(bytes(b)) & 0xFFFFFFFF


def sha1(b):
    return hashlib.sha1(b).hexdigest()


# ------------------------------------------------------------------ signing

def scetool_dir():
    tmp = tempfile.mkdtemp(prefix="ne_sct_")
    for f in os.listdir(SCETOOL_DIR):
        p = os.path.join(SCETOOL_DIR, f)
        if f.lower().endswith((".exe", ".dll")):
            shutil.copy2(p, tmp)
    shutil.copytree(os.path.join(SCETOOL_DIR, "data"), os.path.join(tmp, "data"))
    kp = os.path.join(tmp, "data", "keys")
    keys = open(kp, "r", newline="").read()
    m = re.search(r"\[lv2ldr\]\ntype=SELF\nrevision=0000\nversion=0004002100000000\nself_type=LV2\n"
                  r"(erk=[0-9A-F]+\nriv=[0-9A-F]+\npub=[0-9A-F]+\npriv=[0-9A-F]+\nctype=\w+\n)", keys.replace("\r\n", "\n"))
    check(m is not None, "scetool keys: the 4.21 lv2ldr revision-0000 entry is there to copy")
    keys = keys.replace("\r\n", "\n") + "\n[lv2ldr]\ntype=SELF\nrevision=0000\nversion=0004009000000000\nself_type=LV2\n" + m.group(1)
    open(kp, "w", newline="\n").write(keys)
    return tmp


def sign(elf_bytes, out_self):
    tmp = scetool_dir()
    try:
        shutil.copy2(MULE_SELF, os.path.join(tmp, "tpl.self"))
        open(os.path.join(tmp, "in.elf"), "wb").write(elf_bytes)
        cmd = [os.path.join(tmp, "scetool.exe"), "--template", "tpl.self", "--sce-type=SELF", "--compress-data=TRUE",
               "--self-type=LV2", "--encrypt", "in.elf", "out.self"]
        r = subprocess.run(cmd, cwd=tmp, capture_output=True, text=True, env=dict(os.environ, CYGWIN="nodosfilewarning"))
        log = (r.stdout + r.stderr).strip()
        ok = r.returncode == 0 and os.path.exists(os.path.join(tmp, "out.self"))
        if not ok:
            print(log)
        check(ok, "scetool --encrypt (exit %d)" % r.returncode)
        shutil.copy2(os.path.join(tmp, "out.self"), out_self)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def decrypt(self_path, out_elf):
    r = subprocess.run([sys.executable, SELFDEC, self_path, out_elf], capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout[-2000:], r.stderr[-2000:])
    check(r.returncode == 0 and os.path.exists(out_elf), "selfdec decrypts %s" % os.path.basename(self_path))
    return open(out_elf, "rb").read()


def sce_fields(path):
    """the SCE/SELF header fields that must match the template (everything but sizes and crypto)"""
    d = open(path, "rb").read()
    magic, ver, keyrev, htype, meta_off, hlen, dlen = struct.unpack(">IIHHIQQ", d[0:0x20])
    ai = struct.unpack(">QIIQ", d[0x70:0x88])          # auth id, vendor id, self type, version
    return dict(magic=magic, ver=ver, keyrev=keyrev, htype=htype, auth=ai[0], vendor=ai[1], stype=ai[2], fw=ai[3])


def same_header(a, b):
    fa, fb = sce_fields(a), sce_fields(b)
    for k in fa:
        check(fa[k] == fb[k], "SCE field %-6s %x == template %x" % (k, fb[k], fa[k]))


# ------------------------------------------------------------------ commands

def mule_elf():
    d = open(MULE_ELF, "rb").read()
    check(sha1(d) == MULE_SHA1, "input ELF is the mule's netemu (sha1 %s)" % MULE_SHA1[:8])
    return d


def cmd_signtest():
    d = mule_elf()
    s = os.path.join(OUT, "signtest.self")
    sign(d, s)
    back = decrypt(s, os.path.join(OUT, "signtest_back.elf"))
    check(back == d, "re-signed UNMODIFIED ELF decrypts back byte-identical (%s)" % sha1(back)[:8])
    same_header(MULE_SELF, s)
    print("sizes: flash self %d, re-signed %d" % (os.path.getsize(MULE_SELF), os.path.getsize(s)))


# The Wi-Fi chip's 32 bytes are Sony's: src/ne_jup.c holds zeros, the real ones come from the stock ELF (its .data).
SONY_COPIES = [("auth_key", 0x88A1B0, 32, "3402f029363697c4d1a4d0566043289fafb3ca0886d814d17a8551e1135ecf13")]


def fill_sony(img, syms):
    """module image with blanks -> the same with the stock ELF's bytes in them"""
    d, out = mule_elf(), bytearray(img)
    for nm, src, n, want in SONY_COPIES:
        b, o = d[src:src + n], syms[nm] - MOD_BASE
        check(hashlib.sha256(b).hexdigest() == want, "%s: the stock ELF has the %d bytes at %x" % (nm, n, src))
        check(0 <= o and o + n <= len(out) and not any(out[o:o + n]), "%s: blank in the built module (at %x)" % (nm, o))
        out[o:o + n] = b
    return bytes(out)


def cmd_pack(out=None):
    global OUT
    if out:
        OUT = out
    raw = open(os.path.join(OUT, "prism_ne_raw.bin"), "rb").read()
    magic, abi, size, crc, bss, init = struct.unpack(">QIIIIQ", raw[:32])
    hooks = struct.unpack(">7Q", raw[32:88])
    data_lma, data_vma, data_size, bss_vma = struct.unpack(">4Q", raw[120:152])
    check(magic == 0x50524E454D4F4431, "module magic PRNEMOD1")
    check(abi == 6, "module ABI 6 (code in flash, data in netemu's data area, jit / usleep / PS-menu hooks, btp pad registration)")
    hooks = hooks + struct.unpack(">5Q", raw[152:192])          # ABI 3 jit, 4 usl, 5 pmk pml, 6 btp: checked like the hooks
    check(size == len(raw), "header size %x == file %x" % (size, len(raw)))
    check(MOD_BASE + size <= MOD_END, "image end %x <= %x (inside the read-only text gap)" % (MOD_BASE + size, MOD_END))
    check(MOD_BASE <= data_lma and data_lma + data_size <= MOD_BASE + size, ".data load copy %x+%x inside the image" % (data_lma, data_size))
    check(MOD_DATA <= data_vma and data_vma + data_size <= DATA_END, ".data %x+%x inside the data window" % (data_vma, data_size))
    check(MOD_DATA <= bss_vma and bss_vma + bss <= DATA_END, ".bss %x+%x inside the data window (end %x <= %x)"
          % (bss_vma, bss, bss_vma + bss, DATA_END))
    check(MOD_BASE <= init < MOD_BASE + size, "init descriptor %x inside the image" % init)
    for k, h in enumerate(hooks):
        check(h == 0 or MOD_BASE <= h < MOD_BASE + size, "hook %d descriptor %x" % (k, h))
    # each named descriptor must point at code inside the image, with the module's toc
    syms = symtab(os.path.join(OUT, "prism_ne.elf"))
    toc = syms[".TOC."] if ".TOC." in syms else syms["__toc"]
    for h in (init,) + hooks:
        if h:
            code, t = struct.unpack(">QQ", raw[h - MOD_BASE:h - MOD_BASE + 16])
            check(MOD_BASE <= code < MOD_BASE + size and t == toc, "descriptor %x -> code %x toc %x" % (h, code, t))
    raw = fill_sony(raw, syms)
    c = crc32_img(raw)
    out = bytearray(raw)
    out[16:20] = struct.pack(">I", c)
    open(os.path.join(OUT, "prism_ne.bin"), "wb").write(out)
    check(crc32_img(out) == c, "prism_ne.bin crc %08x" % c)
    print("prism_ne.bin %d bytes, bss %x, sha1 %s" % (len(out), bss, sha1(bytes(out))))


# BENCH ONLY (--hang): netemu's direct lv1_panic stubs, each `li r11,255` before `sc 1` (found by the OPL session,
# 11-30, lr/re_notes/netemu_panic_paths_2026-11-30.md). Turned into `b .` a fatal error HANGS the console instead of
# ending the LPAR, so a crash in our code no longer looks like a refused SELF. Each word is checked first.
HANG_SITES = [0x14, 0x984, 0x1204, 0x1604, 0x1704, 0x1804, 0xF3C, 0xF4C, 0xF5C, 0x1A60,
              0x1AA4, 0x1AF4, 0x1B04, 0x1B14, 0x1B24]
LI_R11_255 = 0x396000FF
B_DOT = 0x48000000
# ...and netemu's deliberate shutdown: the quit sequence 0x1123b8 flushes the UFS cache (0x12d420), then
# `bl 0x11d064` asks the system manager to end the LPAR (power off / back to the XMB), then `b .` at 0x1124ec.
# With --hang that call becomes `b .` too: a deliberate shutdown hangs AFTER the flush (markers on disk), and
# so does EVERY NORMAL QUIT (Bananafuzzbuddy holds the power button after each launch). OPL session, 11-30.
SHUTDOWN_CALL = (0x1124E4, 0x11D064)
# 11-30 (ne4): off. Every normal quit hung, and the console then needed its rear power switch. The quit hang found SYS's
# 10 s disc window; that is settled, so a quit is a quit again.
HANG_QUIT = False


# 11-30 console: netemu's SYS gives the disc 10.000 s from MECHA's start (0x11e054: mftb; 0x11e060 addis r9,r9,0x2f91;
# 0x11e068 addi r31,r9,-0x7c80 = +798,000,000 tb), then quits with reason 0x81 (lr-f7, lr-cf; verified). The module's
# init (usbd wait, bring-up, probe) runs inside that window. addis 0x7fff makes it 0x7fff0000 - 0x7c80 tb = 26.9 s and keeps
# the quit as the safety net for a disc that never identifies.
DISC_DL = (0x11E060, 0x3D292F91, 0x3D297FFF)
CLEAR_END = 0x3200000       # ne7: our data window (to DATA_END) + the DEV9 adapter's buffers (src/ne_dev9.h NE_XBUF_*)


def patched_elf(hang_sites=()):
    d = mule_elf()
    e = Elf(d)
    ldr = open(os.path.join(OUT, "ne_ldr.bin"), "rb").read()
    syms = symtab(os.path.join(OUT, "ne_ldr.elf"))
    check(LDR_BASE + len(ldr) <= LDR_END, "loader %x..%x fits before %x" % (LDR_BASE, LDR_BASE + len(ldr), LDR_END))
    mod = open(os.path.join(OUT, "prism_ne.bin"), "rb").read()
    check(mod[:8] == struct.pack(">Q", 0x50524E454D4F4431) and crc32_img(mod) == struct.unpack(">I", mod[16:20])[0],
          "prism_ne.bin is packed (magic, crc)")
    check(MOD_BASE + len(mod) <= MOD_END, "module %x..%x fits the gap" % (MOD_BASE, MOD_BASE + len(mod)))
    check(e.w(CLEAR_HI) == lis_r3(CLEAR_END_OLD) and e.w(CLEAR_LO) == ori_r3(CLEAR_END_OLD),
          "boot clear end at %x/%x is %x (_end)" % (CLEAR_HI, CLEAR_LO, CLEAR_END_OLD))
    check((CLEAR_END - CLEAR_START) % 8 == 0 and DATA_END <= CLEAR_END <= 0x3200000,
          "new clear end %x: 8-byte steps from %x, inside ra_data_rw" % (CLEAR_END, CLEAR_START))
    gap = bytes(e.d[e.off(GAP_START, GAP_END - GAP_START):e.off(GAP_START, GAP_END - GAP_START) + GAP_END - GAP_START])
    check(gap.count(0) == len(gap), "gap %x..%x is all zero in the input" % (GAP_START, GAP_END))
    for site, tgt, _ in CALLS + MOD_CALLS:
        check(e.w(site) == bl(site, tgt), "site %x is bl %x (Cobra)" % (site, tgt))
    scan = [a for a in range(USB_CODE[0], USB_CODE[1], 4) if e.w(a) == bl(a, USLEEP)]
    check(scan == USLEEP_SITES, "USLEEP_SITES (%d) == every bl %x in %x..%x of the input (%d)"
          % (len(USLEEP_SITES), USLEEP, USB_CODE[0], USB_CODE[1], len(scan)))
    check([e.w(CDVD_JUMP + 4 * i) for i in range(4)] == lis_ori(CDVD_COBRA), "site %x is Cobra's long jump to %x" % (CDVD_JUMP, CDVD_COBRA))
    check(e.w(DISC_DL[0]) == DISC_DL[1] and e.w(DISC_DL[0] + 8) == 0x3BE98380,
          "disc deadline at %x is addis r9,r9,0x2f91 / addi r31,r9,-0x7c80 (%08x)" % (DISC_DL[0], e.w(DISC_DL[0])))

    for site, was, _ in CARD_CALLS + CARD_WORDS:
        check(e.w(site) == was, "card word at %x is %08x" % (site, was))
    msyms = symtab(os.path.join(OUT, "prism_ne.elf"))
    card_entry = {}
    for _, _, nm in CARD_CALLS:
        card_entry[nm] = struct.unpack(">Q", mod[msyms[nm] - MOD_BASE:msyms[nm] - MOD_BASE + 8])[0]
        check(MOD_BASE <= card_entry[nm] < MOD_BASE + len(mod) and card_entry[nm] % 4 == 0, "%s: code at %x in the module" % (nm, card_entry[nm]))

    e.put(LDR_BASE, ldr)
    e.put(MOD_BASE, mod)                       # ABI 2: the module is part of the flash image
    e.put_w(CLEAR_HI, lis_r3(CLEAR_END))       # netemu's boot clear now zeroes our data window too, and (ne7)
    e.put_w(CLEAR_LO, ori_r3(CLEAR_END))       # the adapter's buffer window 0x31D0000..0x3200000
    e.put_w(DISC_DL[0], DISC_DL[2])            # SYS's disc window 10 s -> 26.9 s
    entry = {}
    for _, _, nm in CALLS + [(0, 0, "ne_tr_cdvd_read")]:
        desc = syms[nm]
        code = struct.unpack(">Q", ldr[desc - LDR_BASE:desc - LDR_BASE + 8])[0]
        check(code == syms["." + nm] if ("." + nm) in syms else LDR_BASE <= code < LDR_BASE + len(ldr),
              "%s: descriptor %x -> code %x" % (nm, desc, code))
        entry[nm] = code
    for site, _, nm in CALLS:
        e.put_w(site, bl(site, entry[nm]))
    for site, _, nm in CARD_CALLS:
        e.put_w(site, bl(site, card_entry[nm]))
    for site, _, now in CARD_WORDS:
        e.put_w(site, now)
    msyms = symtab(os.path.join(OUT, "prism_ne.elf")) if MOD_CALLS else {}
    for site, _, nm in MOD_CALLS:
        code = struct.unpack(">Q", mod[msyms[nm] - MOD_BASE:msyms[nm] - MOD_BASE + 8])[0]
        check(MOD_BASE <= code < MOD_BASE + len(mod), "%s: module code at %x" % (nm, code))
        e.put_w(site, bl(site, code))
    for i, w in enumerate(lis_ori(entry["ne_tr_cdvd_read"])):
        e.put_w(CDVD_JUMP + 4 * i, w)
    for a in hang_sites:
        check(e.w(a) == LI_R11_255, "hang site %x is li r11,255 (%08x)" % (a, e.w(a)))
        e.put_w(a, B_DOT)
    if hang_sites and HANG_QUIT:
        a, t = SHUTDOWN_CALL
        check(e.w(a) == bl(a, t), "shutdown site %x is bl %x (%08x)" % (a, t, e.w(a)))
        e.put_w(a, B_DOT)

    # the diff must be exactly: the loader bytes, the module image, 7 call words, 2 immediates of the long jump,
    # the boot clear's end (2 words), and the hang sites if asked for
    allowed = set(range(e.off(LDR_BASE), e.off(LDR_BASE) + len(ldr)))
    allowed |= set(range(e.off(MOD_BASE), e.off(MOD_BASE) + len(mod)))
    allowed |= set(range(e.off(CLEAR_HI), e.off(CLEAR_HI) + 8))
    allowed |= set(range(e.off(DISC_DL[0]), e.off(DISC_DL[0]) + 4))
    for site, _, _ in CALLS + MOD_CALLS:
        allowed |= set(range(e.off(site), e.off(site) + 4))
    for site, _, _ in CARD_CALLS + CARD_WORDS:
        allowed |= set(range(e.off(site), e.off(site) + 4))
    allowed |= set(range(e.off(CDVD_JUMP), e.off(CDVD_JUMP) + 8))
    for a in list(hang_sites) + ([SHUTDOWN_CALL[0]] if hang_sites and HANG_QUIT else []):
        allowed |= set(range(e.off(a), e.off(a) + 4))
    diff = [i for i in range(len(d)) if d[i] != e.d[i]]
    check(len(e.d) == len(d), "length unchanged")
    check(all(i in allowed for i in diff), "%d bytes changed, all inside the loader / module / %d bl / %d card words / long jump / boot clear / disc deadline%s"
          % (len(diff), len(CALLS + MOD_CALLS), len(CARD_CALLS) + len(CARD_WORDS), " / %d hang stubs" % len(hang_sites) if hang_sites else ""))
    return bytes(e.d), entry


def cmd_build(hang=False, sign_it=True):
    elf, entry = patched_elf(HANG_SITES if hang else ())
    print(("BENCH HANG BUILD: %d lv1_panic stubs are `b .`" % len(HANG_SITES) +
           ("; the shutdown call too: normal quits hang" if HANG_QUIT else "; normal quits work")) if hang else "normal build")
    ep = os.path.join(OUT, "ps2_netemu_ne.elf")
    open(ep, "wb").write(elf)
    print("patched ELF sha1 %s" % sha1(elf))
    for k, v in entry.items():
        print("  %-24s %x" % (k, v))
    if not sign_it:
        print("--nosign: no SELF (mutant build)")
        return
    sp = os.path.join(OUT, "ps2_netemu_ne.self")
    sign(elf, sp)
    cmd_verify(sp)


def cmd_verify(sp):
    elf = open(os.path.join(OUT, "ps2_netemu_ne.elf"), "rb").read()
    back = decrypt(sp, sp + ".back.elf")
    check(back == elf, "%s decrypts to ps2_netemu_ne.elf (%s)" % (os.path.basename(sp), sha1(back)[:8]))
    same_header(MULE_SELF, sp)
    print("SELF %s %d bytes sha1 %s" % (sp, os.path.getsize(sp), sha1(open(sp, "rb").read())))


if __name__ == "__main__":
    c = sys.argv[1] if len(sys.argv) > 1 else ""
    if c == "signtest":
        cmd_signtest()
    elif c == "pack":
        cmd_pack(sys.argv[2] if len(sys.argv) > 2 else None)
    elif c == "build":
        cmd_build("--hang" in sys.argv[2:], "--nosign" not in sys.argv[2:])
    elif c == "verify":
        cmd_verify(sys.argv[2])
    else:
        print(__doc__)
        sys.exit(2)
