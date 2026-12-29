"""Assemble the publishable repository from the working folders.
    python export_repo.py <lr dir> <repo dir>
The working folders hold things that must never be published (a Sony emulator file and key files in
the Cobra tree, game covers, console logs, build output). So the repository is a COPY made from the
lists below, and the script refuses to finish if anything forbidden got in. It never deletes .git.
The repository keeps lr's layout (app/, tree/, launcher/ui, out/) so that app/build_app.sh finds
the helper and the card-reader source where it expects them."""
import os
import re
import shutil
import sys

lr, repo = sys.argv[1], sys.argv[2]
SRC_EXT = (".c", ".h", ".S", ".s", ".ld", ".py", ".sh", ".md", ".txt", ".csv", ".bat", ".xml",
           ".vcg", ".fcg")	# v0.74: the RSX programs' Cg sources (app/src/shaders)


def want_source(name):
    return name.endswith(SRC_EXT) or name in ("Makefile",)


def copy_tree(rel, keep=want_source, skip_dirs=()):
    n = 0
    for root, dirs, files in os.walk(os.path.join(lr, rel)):
        dirs[:] = [d for d in dirs if d not in skip_dirs and d != "__pycache__"]
        for f in files:
            if not keep(f):
                continue
            src = os.path.join(root, f)
            dst = os.path.join(repo, os.path.relpath(src, lr))
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copyfile(src, dst)
            n += 1
    return n


def copy_file(rel, to=None):
    dst = os.path.join(repo, to or rel)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    shutil.copyfile(os.path.join(lr, rel), dst)


# start clean, but keep the repository's own .git
os.makedirs(repo, exist_ok=True)
for e in os.listdir(repo):
    if e == ".git":
        continue
    p = os.path.join(repo, e)
    shutil.rmtree(p) if os.path.isdir(p) else os.remove(p)

count = 0
# 0.86.1 (2026-11-29): a release whose sources are not all the live folders' (another session or agent is mid-edit there).
#   APP_SRC_FROM=<dir> APP_SRC_FILES=a.c,b.h   those app/src files from <dir> (the release build's own copy)
#   PRISM_TREE_FROM=<dir under lr>             tree/ps2emu_stage2/prism from that frozen copy (the OPL owner's tree_prism)
# Both are copied BEFORE the name / path scrub and every refusal below, like any other file.
APP_SRC_FROM = os.environ.get("APP_SRC_FROM", "")
APP_SRC_FILES = [f for f in os.environ.get("APP_SRC_FILES", "").split(",") if f]
# 0.95.1: these default to the ship set the package is built from (OPL_SET), so that leaving the variables out can no longer
# publish another helper's source. An empty value still means "the live folder".
OPL_SET = "opl/carrier/out/release_0952"
PRISM_TREE_FROM = os.environ.get("PRISM_TREE_FROM", OPL_SET + "/tree_prism")
PRISM_TREE_EXACT = os.environ.get("PRISM_TREE_EXACT", "1")
#   GXEMU_MAKEFILE_FROM=<file under lr>        0.95: tree/ps2emu_stage2/gxemu/Makefile from that frozen copy (BT13's, with
#                                              the LR_BT / LR_BT_LEAN blocks lr/tree's lacks; release_095/tree_gxemu/Makefile)
GXEMU_MAKEFILE_FROM = os.environ.get("GXEMU_MAKEFILE_FROM", OPL_SET + "/tree_gxemu/Makefile")
# 0.95.2: the same for hwemu (CECHA / CECHB), whose Makefile has the LR_BT blocks lr/tree's lacks
HWEMU_MAKEFILE_FROM = os.environ.get("HWEMU_MAKEFILE_FROM", OPL_SET + "/tree_hwemu/Makefile")
# the app
count += copy_tree("app/src")
for _f in APP_SRC_FILES:
    if not APP_SRC_FROM or not os.path.isfile(os.path.join(APP_SRC_FROM, _f)):
        sys.exit("APP_SRC_FILES names %s, which is not in APP_SRC_FROM (%s)" % (_f, APP_SRC_FROM))
    shutil.copyfile(os.path.join(APP_SRC_FROM, _f), os.path.join(repo, "app", "src", _f))
    print("app/src/%s from %s" % (_f, APP_SRC_FROM))
# 2026-11-29: the PS2 start block template was the owner's console's own capture, private fields and all, and it was
# published from 0.51 to 0.85 (its C array got past the text checks below). The published copy has them zeroed, and the
# refusal below looks for every capture's private bytes in every file.
sys.path.insert(0, os.path.join(lr, "app", "tools"))
import ps2_block_public	# noqa: E402
_pb = os.path.join(repo, "app", "src", "ps2_block.h")
if os.path.exists(_pb):
    _t = open(_pb, "r", newline="").read()
    open(_pb, "w", newline="").write(ps2_block_public.scrub(_t))
    print("app/src/ps2_block.h: the console-private fields zeroed in the published copy")
# (expect_probe.*: a one-off tool tied to one PC's folders, left out; edat.py: it holds Sony's EDAT keys, never published)
LEFT_OUT_TOOLS = ("edat.py",)
# v0.74: mk_minis2.py is a bench one-off that only works with edat.py beside it: left out with it
BENCH_ONLY = ("mk_minis2.py",)
count += copy_tree("app/tools", keep=lambda f: (want_source(f) or f == "font_ps3_atlas.png") and not f.startswith("expect_probe")
                   and f not in LEFT_OUT_TOOLS and f not in BENCH_ONLY and f not in ("vshplug_build_mod39.sh", "vshplug_build_plugins.sh"))	# 0.90: published as vshplug/build_mod39.sh
count += copy_tree("app/db")
count += copy_tree("app/boot")
count += copy_tree("app/sprx")
count += copy_tree("app/ref")
# (0.97: the card1 hook test files are left out below, with the hook itself)
# the PC tests: code and scripts only (no screenshots, no art file with game covers)
count += copy_tree("app/host", skip_dirs=("shots", "shots_before", "shots_v15", "shots_v22", "shots_v27", "shots_v28", "shots_v46", "sound",
                              # v0.74: copies of older source kept while rewriting, not part of the program
                              # (v0.79: every host/backup_* folder; two new ones had slipped into the export)
                              ) + tuple(d for d in os.listdir(os.path.join(lr, "app", "host")) if d.startswith("backup_")))
for f in ("app/build_app.sh", "app/README.md", "app/setup/carrier.iso", "app/setup/carrier.png", "app/setup/tinytees.iso",
          # v0.57 / v0.59: what build_app.sh packages besides (the cover SOURCES list, no covers; Tiny Tees' own cover)
          "app/setup/cover_sources.txt", "app/setup/tinytees_cover.png", "app/setup/tinytees_cover.rgba",
          # v0.57: BearSSL's build (the library itself is fetched from bearssl.org, not copied)
          "third_party/build_bearssl.sh",
          # v0.67: fetches NVIDIA's Cg library for cgcomp (the library itself is not copied)
          "third_party/get_cg.sh",
          # v0.55: the webMAN shortcut templates build_app.sh makes
          "app_a01/tools/mk_templates.py"):
    copy_file(f)
    count += 1
# the PS2 helper: only what its build uses (gxemu). NOT netemu (key files), NOT ps2netemu_gen (a Sony file)
# v0.82: and the CECHA / CECHB helper's (hwemu): its binary has been in every package since 0.54, so its source and
# the tested binary belong here too (GPL-3.0)
for d in ("tree/debug", "tree/lv1", "tree/lv2", "tree/ps2emu", "tree/ps2emu_stage2/common", "tree/ps2emu_stage2/gxemu",
          "tree/ps2emu_stage2/hwemu", "tree/ps2emu_stage2/prism"):
    if d == "tree/ps2emu_stage2/prism" and PRISM_TREE_FROM:
        _src = os.path.join(lr, PRISM_TREE_FROM)
        if not os.path.isdir(_src):
            sys.exit("PRISM_TREE_FROM %s is not a folder" % _src)
        count += copy_tree(d)	# the live folder first, then every frozen file over it (a frozen copy may hold changed files only)
        _extra = sorted(set(f for f in os.listdir(os.path.join(repo, d)) if want_source(f)) - set(os.listdir(_src)))
        if _extra and PRISM_TREE_EXACT == "1":
            # 0.95: the frozen copy is the WHOLE folder (BT13's tree_prism: 16 files; lr/tree's later lr_mtap.c is not
            # in the build that ships), so the published folder is exactly it
            for _f in _extra:
                os.remove(os.path.join(repo, d, _f))
            print("%s: left out (not in the frozen copy, PRISM_TREE_EXACT=1): %s" % (d, ", ".join(_extra)))
        elif _extra:
            print("%s: in the live folder but not in the frozen copy (check they are not new work): %s" % (d, ", ".join(_extra)))
        for _f in sorted(os.listdir(_src)):
            if os.path.isfile(os.path.join(_src, _f)) and want_source(_f):
                os.makedirs(os.path.join(repo, d), exist_ok=True)
                shutil.copyfile(os.path.join(_src, _f), os.path.join(repo, d, _f))
                count += 1
        print("%s from the frozen copy %s" % (d, PRISM_TREE_FROM))
        continue
    count += copy_tree(d)
if GXEMU_MAKEFILE_FROM:
    if not os.path.isfile(os.path.join(lr, GXEMU_MAKEFILE_FROM)):
        sys.exit("GXEMU_MAKEFILE_FROM %s is not a file" % GXEMU_MAKEFILE_FROM)
    copy_file(GXEMU_MAKEFILE_FROM, "tree/ps2emu_stage2/gxemu/Makefile")
    print("tree/ps2emu_stage2/gxemu/Makefile from the frozen copy %s" % GXEMU_MAKEFILE_FROM)
if not os.path.isfile(os.path.join(lr, HWEMU_MAKEFILE_FROM)):
    sys.exit("HWEMU_MAKEFILE_FROM %s is not a file" % HWEMU_MAKEFILE_FROM)
copy_file(HWEMU_MAKEFILE_FROM, "tree/ps2emu_stage2/hwemu/Makefile")
print("tree/ps2emu_stage2/hwemu/Makefile from the frozen copy %s" % HWEMU_MAKEFILE_FROM)
# 0.86.1: and build_hw.sh, the CECHA / CECHB helper's build (out/lr_hw5c.bin): missing from 0.82 to 0.86
for f in ("build.sh", "build_hw.sh", "port_tree.sh", "apply_prism.py", "out/lr_g5.bin", "out/lr_g5.tested", "out/lr_hw5c.bin", "out/lr_hw5c.tested",
          "out/lr_opl_bt15b_g5.bin", "out/lr_opl_bt15b_g5.tested",	# 0.95.1: the CECHC / CECHE OPL helper (BT15b)
          "out/lr_opl_5hf_hw.bin", "out/lr_opl_5hf_hw.tested", "out/lr_opl_bt13a_rc2_hw.bin", "out/lr_opl_bt13a_rc2_hw.tested"):	# 0.95.2: the CECHA / CECHB pair (without / with Bluetooth)
    copy_file(f)
    count += 1
# 0.86: OPL for Prism (lr/opl, AFL-3.0: OPL's licence; the helper in tree/ stays GPL-3.0, shipped side by side). ONLY
# the public files of the OPL owner's ship set (lr/opl/carrier/out/release_086/SHIPSET_086.md section 5): its README, the
# licence, the patcher and its diff (the ship set's own copy, regenerated from the G4B build; checked against its
# SHA256SUMS), prism_bd/, prism_bd_ig/, the build script and the carrier script. Never DESIGN.md, any g*/bench/,
# bench_switch/, out/, carrier/out/ images, the stand-ins or draft_prism_notice.py: the check below refuses any other
# file under opl/.
# (11-29, the OPL owner's session: the LIVE opl/opl_patch/apply_prism.py has the Prism menu's post-0.86 pairs since 15:46; the
# ship set's frozen copy is published instead, like the diff, checked against SHA256SUMS: it regenerates opl_prism.diff
# from a clean OPL b3a2199 byte for byte, SHIPSET_086.md section 7.)
OPL_PUBLIC = ("opl/README.md", "opl/LICENSE_OPL_AFL-3.0.txt",
              "opl/prism_bd/prism_bd.c", "opl/prism_bd/prism_stream.h", "opl/prism_bd/Makefile", "opl/prism_bd/imports.lst",
              "opl/prism_bd/irx_imports.h",
              # (the in-game module's own irx_imports.h too: SHIPSET section 5 lists only its Makefile and imports.lst, but
              # its build includes this file, and AFL-3.0 asks for the whole source)
              "opl/prism_bd_ig/Makefile", "opl/prism_bd_ig/imports.lst", "opl/prism_bd_ig/irx_imports.h",
              "opl/build_opl_prism.sh", "opl/carrier/mk_prism_opl_iso.py")
# 0.95 (12-13): the carrier 0.95 ships is release_095's M17, for both console families. Their OPL source (AFL-3.0): each fork diff with the script that built it, the build scripts and the usbd
# hub-port diff, all from the ship set's FROZEN copies, each checked against its SHA256SUMS. The embedded usbd .irx
# binaries and the .iso images stay out (built from the above).
# (OPL_SET itself: near the top, 0.95.1)
# Bananafuzzbuddy 12-13: 0.95 is the M17-both package (both families get M17), so only M17's source is published
OPL_SET_FILES = ("opl_prism_m17.diff", "apply_prism_m17.py", "build_var_m17.sh", "usbd_H_hubport_intdis.diff")
for f in OPL_PUBLIC:
    copy_file(f)
    count += 1
_sums = {}
for _ln in open(os.path.join(lr, OPL_SET, "SHA256SUMS")):
    if _ln.strip():
        _sums[_ln.split(None, 1)[1].strip().lstrip("*")] = _ln.split()[0]
import hashlib	# noqa: E402
# 0.95.1: the published helper is the ship set's, and the one the app itself is pinned to
for _n in ("lr_opl_bt15b_g5.bin", "lr_opl_5hf_hw.bin", "lr_opl_bt13a_rc2_hw.bin"):
    _h = hashlib.sha256(open(os.path.join(lr, "out", _n), "rb").read()).hexdigest()
    if _h != _sums.get(_n) or _h not in open(os.path.join(lr, "app/src/opl_core.c"), encoding="utf-8").read():
        sys.exit("out/%s is not the helper the ship set and app/src/opl_core.c name" % _n)
for _n, _v in _sums.items():	# and the frozen source is what SHA256SUMS lists
    if _n.startswith(("tree_prism/", "tree_gxemu/", "tree_hwemu/")) and hashlib.sha256(open(os.path.join(lr, OPL_SET, _n), "rb").read()).hexdigest() != _v:
        sys.exit("the ship set's %s is not the one its SHA256SUMS names" % _n)
_opl_to = []
for _f in OPL_SET_FILES:
    if hashlib.sha256(open(os.path.join(lr, OPL_SET, _f), "rb").read()).hexdigest() != _sums.get(_f):
        sys.exit("the ship set's %s is not the one its SHA256SUMS names" % _f)
    # (12-13: published under the names build_opl_prism.sh, opl/README.md and NOTICE.md use: apply_prism_m17.py IS the
    # script that built M17 (SHIPSET_093.md) and build_opl_prism.sh runs opl_patch/apply_prism.py; the diff likewise)
    _to = {"apply_prism_m17.py": "apply_prism.py", "opl_prism_m17.diff": "opl_prism.diff"}.get(_f, _f)
    copy_file(OPL_SET + "/" + _f, "opl/opl_patch/" + _to)
    _opl_to.append("opl/opl_patch/" + _to)
    count += 1
OPL_ALLOWED = set(OPL_PUBLIC) | set(_opl_to)
# 0.90 (12-04): Prism's XMB face (lr/vshplug mod39; SETTINGS installs its .sprx, which the package carries): the SOURCE that
# builds it, and nothing else of lr/vshplug. Never vsh.elf or any other Sony file, ref_private/, console_logs/, tests/, the
# run stand-in (emu_run.py, and face/face_replay.*, which replays the face for it), captures, or sign_roundtrip.py (it reads
# ref_private/). vshplug/build_mod39.sh (from app/tools/vshplug_build_mod39.sh) rebuilds build/mod39/mod39.prx byte for
# byte from this list; the signing is scetool's (not here). Every file is named here: the check below refuses any other.
VSH_SRC = ["build.sh", "stubgen.py", "prxgen.py", "prxlib.py", "prxcheck.py", "relink_check.py", "stubcheck.py", "tools/font_split.py",
           "src/mod39.c", "src/mod39.cflags", "src/mod39.imports", "src/mod39.ld", "src/prxcrt.S", "src/halo.S", "src/prx.ld",
           "src/plugin.h", "src/screen.h", "src/plug_util.h", "src/prx_rt.h", "src/calldesc.h"]
# 0.94/0.95: the memory-card module (USRDIR/vmcreg.sprx: cards Prism makes show up in the XMB's Memory Card Utility). Built
# like mod39: build.sh vmcreg src/vmcreg.c src/halo.S + stubgen of src/vmcreg.imports, then prxgen; signing is scetool's.
VSH_SRC += ["src/vmcreg.c", "src/vmcreg.imports"]
VSH_FACE_LEFT_OUT = ("face_replay.c", "face_replay.sh")	# the stand-in's replay of the face
VSH_SRC += ["face/" + _f for _f in sorted(os.listdir(os.path.join(lr, "vshplug", "face")))
            if os.path.isfile(os.path.join(lr, "vshplug", "face", _f)) and want_source(_f) and _f not in VSH_FACE_LEFT_OUT]
for _f in VSH_SRC:
    copy_file("vshplug/" + _f)
    count += 1
copy_file("app/tools/vshplug_build_mod39.sh", "vshplug/build_mod39.sh")
copy_file("app/tools/vshplug_build_plugins.sh", "vshplug/build_plugins.sh")
count += 2
# 0.95.1: the two Bluetooth DS4 plugins the package carries, btfix and ctlfix: their own files only. They build with the SAME
# tools and shared files as vmcreg (checked here), and nothing else of those two work folders is published (stand-ins, run logs,
# the bench-only ctldry / ctlwipe / ctlrest).
VSH_SHARED = ("build.sh", "stubgen.py", "prxgen.py", "prxlib.py", "prxcheck.py", "relink_check.py", "stubcheck.py", "src/prxcrt.S",
              "src/halo.S", "src/prx.ld", "src/plugin.h", "src/plug_util.h", "src/prx_rt.h", "src/calldesc.h")
# 12-23 (a session, H1): 0.98 ships the row-reading btfix (build_app.sh: pin/btfix_fw_gated.sprx, built from rel_fw/src with
# fwguard.h); this list still named 0.97's tree (rel), so the published btfix.c was not the shipped module's
PLUGINS = (("../re/work/bt_fixb_fe/rel_fw", ("src/btfix.c", "src/btfix.imports", "src/fwguard.h")),
           ("../re/work/ctlclean_d8/plug", ("src/ctlfix.c", "src/ctlfix.imports", "src/ctlcore.h", "src/vsh_code.h")))
for _d, _fs in PLUGINS:
    for _f in VSH_SHARED:
        if open(os.path.join(lr, _d, _f), "rb").read() != open(os.path.join(lr, "vshplug", _f), "rb").read():
            sys.exit("%s/%s is not lr/vshplug's: the published tools would not build that plugin" % (_d, _f))
    for _f in _fs:
        copy_file(_d + "/" + _f, "vshplug/" + _f)
        VSH_SRC.append(_f)
        count += 1
VSH_ALLOWED = {"vshplug/" + _f for _f in VSH_SRC} | {"vshplug/build_mod39.sh", "vshplug/build_plugins.sh"}
# the PS2-side launcher image's source
count += copy_tree("launcher/ui", keep=lambda f: want_source(f) or f.endswith((".ttf", ".png")))
# 0.95.1: the live launcher/ui has the 12-08 .zso work, which is in no shipped image. While the package still carries the old
# carrier.iso, its source stays the one published with 0.95 (kept in app/repo/launcher_ui_3d06a661).
if hashlib.sha256(open(os.path.join(lr, "app/setup/carrier.iso"), "rb").read()).hexdigest().startswith("3d06a661"):
    for _f in ("main.c", "card_opl.h"):
        copy_file("app/repo/launcher_ui_3d06a661/" + _f, "launcher/ui/" + _f)
    print("launcher/ui: main.c and card_opl.h as published with 0.95 (carrier.iso is unchanged)")
# the front page and the papers
# 0.95.1: FEATURES.md (public since 12-14, until now on no list: an export would have deleted it). TEXTS_FROM=<folder under lr>
# takes README.md and FEATURES.md from a release pack's ready/ folder. EXPORT_DRAFT=1 = a dry run: texts that are not final only warn.
TEXTS_FROM = os.environ.get("TEXTS_FROM", "app/repo")
for src, dst in ((TEXTS_FROM + "/README.md", "README.md"), (TEXTS_FROM + "/FEATURES.md", "FEATURES.md"), ("app/repo/THANKS.md", "THANKS.md"), ("app/LICENSE", "LICENSE"), ("app/NOTICE.md", "NOTICE.md"),
                 ("app/TERMS.md", "TERMS.md"), ("app/INSTALL.md", "INSTALL.md"), ("app/repo/NETWORK_GAMES.md", "NETWORK_GAMES.md"),	# 0.97: the network games guide
                 (TEXTS_FROM + "/COMPATIBILITY.md", "COMPATIBILITY.md"),
                 ("feedback_forms/.github/ISSUE_TEMPLATE/test-report.yml", ".github/ISSUE_TEMPLATE/test-report.yml")):
    copy_file(src, dst)
    count += 1
with open(os.path.join(repo, ".gitattributes"), "w", newline="\n") as f:
    f.write("* -text\n")
with open(os.path.join(repo, ".gitignore"), "w", newline="\n") as f:
    f.write("app/build/\napp/out/\napp/logs/\n*.o\n*.elf\n*.map\n__pycache__/\n")

# ---- the published copy is anonymous: the owner's name becomes a handle, PC paths become generic ----
# (the working folders keep the real notes; only the copy is changed)
PARTS = ("A" + "very", "ray" + "ne")	# put together here so that this file does not hold them itself
U = "Us" + "ers"
SWAPS = (
    ("C:\\" + U + "\\" + PARTS[1], "C:\\path\\to"),
    ("C:/" + U + "/" + PARTS[1], "C:/path/to"),
    ("/mnt/c/" + U + "/" + PARTS[1], "/path/to"),
    ("/c/" + U + "/" + PARTS[1], "/path/to"),
    (PARTS[0], "Bananafuzzbuddy"),
    (PARTS[0].upper(), "BANANAFUZZBUDDY"),	# 0.90: a comment heading in capitals (vshplug/src/mod39.c)
    # the bench console's address on the home network (used only by the helper's debug builds)
    ("0xC0A8" + "28F0", "0xC0A80002"),
    ("192.168." + "40.240, the mule's static address", "192.168.0.2: put the console's own address here"),
    ("192.168." + "40.240", "192.168.0.2"),
)
LAN = ("192.168." + "40.", "C0A8" + "28")


def is_data(rel):
    """the title lists and the licence text: other people's words, left exactly as they are"""
    return rel.startswith("app/db/") and rel.endswith(".csv") or rel == "LICENSE"


# 0.95 (12-13): the PS2 netemu patch's source, on the netemu session's list ONLY (0.96: lr/netemu_rel_wifi_dns/PUBLISH_LIST.md, ne64dns):
# netemu_rel_wifi_dns/src -> ne/src, its build and the two patch tools -> ne/, the clean-room specs -> ne/cleanroom, the release
# .nepatch (our bytes only, no Sony bytes) -> ne/, and the clean-room SELF library selfkit_cr -> selfkit/ (NOT its docs/).
# Never: out*/, regress_*, cheats, tools/apply_*.py and the other dev tools, pc_kit, ref_jupiter, lr/netemu/src (Cobra-derived).
# 0.97 (12-20): the tree is lr/netemu_rel_hs72 (ne72hs, a session's PUBLISH_LIST.md); the clean-room specs stay the 0.96 ones
# 0.99 (12-29): the tree is lr/netemu_lat82 (ne82fix; GATE_RESULT.txt there), the patch as built and packed (gate/release.txt)
NE_TREE = "netemu_lat82"
NE_PUBLIC = []
for _f in sorted(os.listdir(os.path.join(lr, NE_TREE + "/src"))):
    if _f.endswith((".c", ".h", ".S", ".ld")):
        NE_PUBLIC.append((NE_TREE + "/src/" + _f, "ne/src/" + _f))
NE_PUBLIC += [(NE_TREE + "/build_ne.sh", "ne/build_ne.sh"), (NE_TREE + "/tools/ne_patch.py", "ne/tools/ne_patch.py"),
              (NE_TREE + "/tools/mk_nepatch.py", "ne/tools/mk_nepatch.py"),
              (NE_TREE + "/rel_ne82fix/ne82fix_v2.nepatch", "ne/ne82fix.nepatch")]
for _f in sorted(os.listdir(os.path.join(lr, "netemu_rel_wifi_dns/cleanroom"))):
    if _f in ("NET_SPEC.md", "ENTRY_SPEC.md", "PROVENANCE.md") or (_f.startswith("carry_") and _f.endswith(".c")):
        NE_PUBLIC.append(("netemu_rel_wifi_dns/cleanroom/" + _f, "ne/cleanroom/" + _f))
NE_PUBLIC += [("netemu/selfkit_cr/" + _f, "selfkit/" + _f) for _f in
              ("selfkit.c", "selfkit.h", "README.md", "SPEC.md", "PROVENANCE.md", "test/selftest.c")]
NE_PUBLIC += [("netemu/selfkit_cr/probe/" + _f, "selfkit/probe/" + _f)
              for _f in sorted(os.listdir(os.path.join(lr, "netemu/selfkit_cr/probe"))) if _f.endswith(".py")]
import hashlib as _hl	# noqa: E402
if _hl.sha256(open(os.path.join(lr, NE_TREE + "/rel_ne82fix/ne82fix_v2.nepatch"), "rb").read()).hexdigest() != \
        "dd792bb5028c0c45e57caae6e3117e8d97f49d503346e09e733e1a5b65269759":
    sys.exit("ne82fix.nepatch is not the release one")
for _a, _b in NE_PUBLIC:
    copy_file(_a, _b)
    count += 1
NE_ALLOWED = set(_b for _a, _b in NE_PUBLIC)


# 0.97 (Bananafuzzbuddy 12-21 push): test-only code is never public: the card1 hook (t6, build_app.sh PRISM_CARD1_HOOK=1) and the bench
# netemu pins (PRISM_BENCH=1: ne66ns / ne70uhs / ne72hs bench / ne64ct trace). Both are compiled out of every release package;
# here they are cut out of the published source too, each cut checked so that a changed file stops the export.
def _cut(rel, olds_news):
    _p = os.path.join(repo, rel)
    _t = open(_p, "rb").read()
    for _o, _n in olds_news:
        if _t.count(_o) != 1:
            sys.exit("test-only cut: %s no longer holds the expected block (%r...)" % (rel, _o[:60]))
        _t = _t.replace(_o, _n)
    open(_p, "wb").write(_t)


def _block(rel, start, end=b"#endif\n"):
    """the bytes from the line starting with start to the matching #endif line (no nesting, no #else inside)"""
    _t = open(os.path.join(repo, rel), "rb").read().replace(b"\r\n", b"\n")
    _i = _t.find(start)
    _j = _t.find(end, _i)
    if _i < 0 or _j < 0 or b"#else" in _t[_i:_j] or _t[_i + len(start):_j].count(b"#if") != 0:
        sys.exit("test-only cut: %s: block %r not found as expected" % (rel, start[:40]))
    return _t[_i:_j + len(end)]


for _rel in ("app/src/ps2cap.c", "app/src/ne_pins.h", "app/src/ne_prism.c", "app/src/version.h", "app/build_app.sh"):
    _q = os.path.join(repo, _rel)
    _raw = open(_q, "rb").read()
    if b"\r\n" in _raw:
        open(_q, "wb").write(_raw.replace(b"\r\n", b"\n"))	# cut on LF; CRLF put back after
    _crlf = b"\r\n" in _raw
    if _rel == "app/src/ps2cap.c":
        _b1 = _block(_rel, b"#ifdef PRISM_CARD1_HOOK\n/* 0.97 test 6")
        _cut(_rel, [(_b1, b""), (b"#ifdef PRISM_CARD1_HOOK\n\tcard1_override(who, say);\n#endif\n", b"")])
    elif _rel == "app/src/ne_pins.h":
        _t = open(_q, "rb").read()
        _i = _t.find(b"/* 0.97 test 13 ONLY, never public (manager 12-19)")
        _b = _block(_rel, b"#ifdef PRISM_BENCH_PINS")
        _j = _t.find(_b)
        if _i < 0 or _j < _i:
            sys.exit("test-only cut: ne_pins.h: comment before the bench pins not found")
        _cut(_rel, [(_t[_i:_j + len(_b)], b"")])
    elif _rel == "app/src/ne_prism.c":
        _b1 = _block(_rel, b"#ifdef NE_PIN_BENCH_NE66NS\n/* 0.97 test 13 only")
        _cut(_rel, [(_b1, b"")])
        _b2 = _block(_rel, b"#ifdef NE_PIN_BENCH_NE66NS\n")
        _cut(_rel, [(_b2, b"")])
    elif _rel == "app/src/version.h":
        _t = open(_q, "rb").read()
        _i = _t.find(b"#if defined(PRISM_CARD1_HOOK) && defined(PRISM_BENCH_PINS)")
        _j = _t.find(b"#elif defined(OPL_HW_CARRIER_M17)")
        if _i < 0 or _j < _i:
            sys.exit("test-only cut: version.h chain not as expected")
        _cut(_rel, [(_t[_i:_j] + b"#elif defined(OPL_HW_CARRIER_M17)", b"#if defined(OPL_HW_CARRIER_M17)")])
    else:
        _t = open(_q, "rb").read()
        _cut(_rel, [(_l + b"\n", b"") for _l in _t.split(b"\n") if b"PRISM_CARD1_HOOK" in _l or b"PRISM_BENCH" in _l])
    if _crlf:
        _t = open(_q, "rb").read()
        open(_q, "wb").write(_t.replace(b"\n", b"\r\n"))
# 0.99 (12-29): the download with a site built in (a test build's switch, off in every package, never public) is cut the same
# way: its own files go, its blocks and build lines go, the mentions in comments and PC tests too. A reference that is left refuses.
_DL = "PRISM_PATCH_" + "FETCH"
for _rel in ("app/src/patchfetch.c", "app/src/patchfetch.h", "app/src/pfetch_core.c", "app/src/pfetch_core.h", "app/host/patchfetch_test.c",
             "app/host/patchfetch_test.sh", "app/host/patchfetch_mutants.py"):
    os.remove(os.path.join(repo, _rel))
    count -= 1


def _edit(rel, *steps):
    """regular expression, replacement, how often it must be found"""
    _p = os.path.join(repo, rel)
    _raw = open(_p, "rb").read()
    _t = _raw.replace(b"\r\n", b"\n").decode("utf-8")
    for _re, _new, _n in steps:
        _t, _k = re.subn(_re, _new, _t, flags=re.M)
        if _k != _n:
            sys.exit("download cut: %s: %d of %d for %r" % (rel, _k, _n, _re[:70]))
    open(_p, "wb").write(_t.replace("\n", "\r\n").encode("utf-8") if b"\r\n" in _raw else _t.encode("utf-8"))


_edit("app/src/patchpick.c", (r'^#include "patchfetch\.h"\n', "", 1), (r"^#ifdef " + _DL + r"\n(?:(?!#).*\n)*#endif\n", "", 2))
_edit("app/src/patchimg.c", (r"Out of patchfetch\.c \(0\.98 test 1\), unchanged\. ", "", 1), (r"^#if defined\(PRISM_PATCH_APPLY\) \|\| defined\(" + _DL + r"\)$", "#ifdef PRISM_PATCH_APPLY", 1))
_edit("app/src/patchimg.h", (r"For the patch download \(patchfetch\.c\) and the pick screen", "For the pick screen", 1))
_edit("app/src/patchui.c", (r"Out of patchfetch\.c \(0\.98 test 1\)\. ", "", 1), (r" \|\| defined\(" + _DL + r"\)", "", 1))
_edit("app/src/patchui.h", (r"The popups the patch download \(patchfetch\.c\) and the pick screen \(patchpick\.c\) share", "The popups of the pick screen (patchpick.c)", 1))
_edit("app/src/settings.c", (r"\(patchfetch\.h patches_browse\)", "(patchpick.c patches_browse)", 1))
for _rel in ("app/src/pn_fetch_core.c", "app/src/pn_fetch_core.h"):
    _edit(_rel, (r"\A/\*[\s\S]*?\*/\n", "/* Which patch file belongs to a game (serial and program checksum), and whether what is there is a patch file. */\n", 1))
_edit("app/src/pn_fetch_core.h", (r"PCSX2 patch collection \| https://raw\.githubusercontent\.com/\S+", "a name | https://a.site/a/folder/", 1))
_edit("app/src/pn_fetch_core.c", (r" \|\| defined\(" + _DL + r"\)", "", 1), (r"#endif /\* " + _DL + r" \*/", "#endif", 1))
_edit("app/build_app.sh", (r"; downloads nothing \(that is " + _DL + r"\)\.", "; downloads nothing.", 1),
      (r" This is NOT the PCSX2 patch download, which stays " + _DL + r"\.", "", 1),
      (r"^# in: this is NOT " + _DL + r" .*\n", "# in.\n", 1), (r"^    \[ \"\$\{" + _DL + r":-0\}\" = 1 \] && .*\n", "", 1),
      (r"^# 0\.98 test 1 \(Bananafuzzbuddy 12-21\): the game page's Patches row .*\n# collection\. .*\n", "", 1),
      (r"^" + _DL + r"=.*\n", "", 1), (r"^if \[ \"\$" + _DL + r"\" = 1 \].*\n", "", 1))
_edit("app/host/cfg_ppu.sh", (r" patchfetch\b", "", 1))
_edit("app/host/pick_all.sh", (r" patchfetch_test\.sh", "", 1))
_edit("app/host/pick_ppu.sh", (r" patchfetch\b", "", 1), (r",patchfetch\}", "}", 1), (r' "-DPRISM_PATCH_APPLY=1 -D' + _DL + r'=1" "-D' + _DL + r'=1"', "", 1))
for _rel in ("app/host/pick_rows_test.sh", "app/host/pick_screen_test.sh"):
    _edit(_rel, (r" patchfetch\b", "", 1))
_edit("app/host/filesrc_wiring_test.py", (r"^.*" + _DL + r".*\n", "", 2))
# the PC test of build_app.sh's switches is about the cut ones too: not published
os.remove(os.path.join(repo, "app/host/card32_buildswitch_test.sh"))
count -= 1

for _f in os.listdir(os.path.join(repo, "app", "host")):
    if _f.startswith("card1_hook"):
        os.remove(os.path.join(repo, "app", "host", _f))
        count -= 1

swapped = 0
for root, dirs, files in os.walk(repo):
    if ".git" in dirs:
        dirs.remove(".git")
    for f in files:
        # (0.86: the OPL files too, whatever their kind: opl_prism.diff and imports.lst are text the checks must see)
        if not (f.endswith(SRC_EXT) or f == "Makefile" or os.path.relpath(os.path.join(root, f), repo).replace("\\", "/") in OPL_ALLOWED | VSH_ALLOWED):
            continue
        if is_data(os.path.relpath(os.path.join(root, f), repo).replace("\\", "/")):
            continue
        p = os.path.join(root, f)
        raw = open(p, "rb").read()
        new = raw
        for a, b in SWAPS:
            new = new.replace(a.encode(), b.encode())
        # 0.87: a working session's name ("<part>-cf" and the like) carries part of the owner's name; notes and comments
        # name them (12-01: the lr_fs_list_opl comment in the frozen tree). The published copy says "a session".
        new = re.sub(("\\b" + PARTS[1] + "-[0-9a-f]{2}\\b").encode(), b"a session", new)
        if new != raw:
            open(p, "wb").write(new)
            swapped += 1
print("%d files had a name or a PC path replaced" % swapped)

# ---- the donation link (owner, 2026-11-24): the ONE place a real name may show, by the owner's choice ----
# It is kept in app/repo/support_link.txt (not copied), put where the front page says {{SUPPORT_LINK}} and
# into .github/FUNDING.yml (GitHub's Sponsor button). It goes in AFTER the name swap, which would break it.
SUPPORT = []
sl = os.path.join(lr, "app", "repo", "support_link.txt")
if os.path.exists(sl):
    SUPPORT = open(sl).read().split()
    # 2026-12-13 (Bananafuzzbuddy): Patreon replaces PayPal
    # 2026-12-17 (Bananafuzzbuddy): Buy Me a Coffee next to it, one link a line
    if not SUPPORT or not all(re.fullmatch(r"https://(www\.patreon\.com/c|buymeacoffee\.com)/[A-Za-z0-9]{1,30}", _l) for _l in SUPPORT):
        sys.exit("support_link.txt does not hold plain patreon.com/c/ and buymeacoffee.com/ links")
front = os.path.join(repo, "README.md")
page = open(front, "rb").read()
if SUPPORT:
    if page.count(b"{{SUPPORT_LINK}}") < 1:
        sys.exit("the front page has no {{SUPPORT_LINK}} to fill")
    open(front, "wb").write(page.replace(b"{{SUPPORT_LINK}}", " or ".join(SUPPORT).encode()))
    os.makedirs(os.path.join(repo, ".github"), exist_ok=True)
    with open(os.path.join(repo, ".github", "FUNDING.yml"), "w", newline="\n") as f:
        f.write('custom: [%s]\n' % ", ".join('"%s"' % _l for _l in SUPPORT))
    print("donation link written to the front page and .github/FUNDING.yml")
elif b"{{SUPPORT_LINK}}" in page:
    sys.exit("the front page wants a donation link and app/repo/support_link.txt is missing")

# ---- refuse anything that must not be published ----
bad = []
# 0.95.1: the front page links the feature list, both are this version's, and no result is still open
# 12-23 (a session): the release version is the non-test APP_VERSION branch, as mk_release.py takes it; the FIRST define
# is a test build's (it said 0.97 while the release said 0.98) and a final export would have refused a right heading
_vers = sorted({re.match(r"[0-9.]+", _v).group(0) for _v in re.findall(r'APP_VERSION\s+"([^"]+)"', open(os.path.join(lr, "app/src/version.h"), encoding="utf-8").read()) if "test" not in _v.lower()})
if len(_vers) != 1:
    sys.exit("version.h: the non-test APP_VERSION branches give %s, not one release number" % (_vers or "nothing"))
_ver = _vers[0]
_rm, _ft = (open(os.path.join(repo, _n), encoding="utf-8").read() for _n in ("README.md", "FEATURES.md"))
open_texts = []
if "](COMPATIBILITY.md)" not in _rm or "issues/new?template=test-report.yml" not in _rm:
    bad.append(("README.md", "does not link COMPATIBILITY.md and the test report form"))
if "](FEATURES.md)" not in _rm:
    bad.append(("README.md", "does not link FEATURES.md"))
if "(%s)" % _ver not in _ft.split("\n", 1)[0]:
    open_texts.append(("FEATURES.md", "its heading is not version %s" % _ver))
for _n, _t in (("README.md", _rm), ("FEATURES.md", _ft)):
    if "RESULT OPEN" in _t:
        open_texts.append((_n, "still has %d open result(s)" % _t.count("RESULT OPEN")))
if os.environ.get("EXPORT_DRAFT") == "1":
    for _x in open_texts:
        print("DRAFT, not final: %s %s" % _x)
else:
    bad += open_texts
# 0.95.1: no run of Sony's XMB code, written as C words (8 in a row that stand in vsh.elf; a run of few different words is not code)
_vsh = os.path.join(lr, "..", "re", "out", "vsh", "vsh.elf")
if not os.path.isfile(_vsh):
    sys.exit("no re/out/vsh/vsh.elf: the check for Sony's code words would be blind")
_vsh = open(_vsh, "rb").read()
_runs = {hash(_vsh[_i:_i + 32]) for _i in range(0, len(_vsh) - 31, 4)}


# looked at by hand 12-15, not Sony's code: the linker's generic import stub
SONY_WORDS_OK = {"vshplug/stubcheck.py": 3}


def _sha256_k():
    """the SHA-256 standard's 64 constants (cube roots of the first 64 primes): any SHA-256 has them, VSH too"""
    primes = [n for n in range(2, 312) if all(n % d for d in range(2, n))]
    out = []
    for q in primes:
        lo, hi = 0, 8 << 32	# floor(cbrt(q) * 2^32), whole numbers only
        while hi - lo > 1:
            mid = (lo + hi) // 2
            lo, hi = (mid, hi) if mid ** 3 <= q << 96 else (lo, mid)
        out.append((lo & 0xFFFFFFFF).to_bytes(4, "big"))
    return out


SHA_K = b"".join(_sha256_k())
if len(SHA_K) != 256 or SHA_K[:4].hex() != "428a2f98" or SHA_K[-4:].hex() != "c67178f2":
    sys.exit("the SHA-256 constants were made wrongly")


def sony_words(text):
    n = 0
    for m in re.finditer(rb"(?:0x[0-9A-Fa-f]{8}[uUlL]*\s*,\s*){8,}", text):
        w = [bytes.fromhex(x.decode()) for x in re.findall(rb"0x([0-9A-Fa-f]{8})", m.group(0))]
        for i in range(len(w) - 7):
            r = b"".join(w[i:i + 8])
            if len(set(w[i:i + 8])) >= 5 and hash(r) in _runs and r in _vsh and r not in SHA_K:
                n += 1
    return n


if sony_words(b"".join(b"0x%s, " % _vsh[_i:_i + 4].hex().encode() for _i in range(0x100000, 0x100080, 4))) == 0:
    sys.exit("the check for Sony's code words does not find a planted run")
# key VALUES, not only key-file names: every long hex constant in the tools left out for holding keys (v0.66)
KEYS = set()
for t in LEFT_OUT_TOOLS:
    kp = os.path.join(lr, "app", "tools", t)
    if os.path.exists(kp):
        KEYS |= {m.lower() for m in re.findall(rb"[0-9A-Fa-f]{32,}", open(kp, "rb").read())}
if not KEYS and os.path.exists(os.path.join(lr, "app", "tools", "edat.py")):
    sys.exit("edat.py is there but no key constant was found in it: the key check would be blind")
print("%d key constant(s) to refuse" % len(KEYS))
# a console's private settings, as captured in lr/bench (paired controllers, LAN setup): raw bytes or C-array text
PRIV = ps2_block_public.needles(os.path.join(lr, "bench"))
if not PRIV:
    sys.exit("no lr/bench/ps2_block_*.bin capture, or none with private fields: the console-settings check would be blind")
print("%d console-private byte string(s) to refuse" % len(PRIV))
for root, dirs, files in os.walk(repo):
    if ".git" in dirs:
        dirs.remove(".git")
    for f in files:
        p = os.path.join(root, f)
        rel = os.path.relpath(p, repo).replace("\\", "/")
        low = f.lower()
        size = os.path.getsize(p)
        if low.endswith((".self", ".sprx", ".pkg", ".rap", ".rif", ".edat", ".dat", ".log", ".ppm", ".wav", ".vm1", ".vm2", ".o", ".elf")):
            bad.append((rel, "a kind of file that is never published"))
        if low in ("keys", "rif-key", "npdrm-const", "curves", "ldr_curves", "vsh_curves"):
            bad.append((rel, "a key file"))
        # v0.82: the CECHA / CECHB helper's own folder is published (its binary ships in every package since 0.54; the
        # same kind of files as gxemu's, Cobra's GPL source; the key-value scan below still runs on it). Any OTHER
        # path naming hwemu, and anything netemu (key files), stays out
        if "netemu" in rel or ("hwemu" in rel and not rel.startswith("tree/ps2emu_stage2/hwemu/")):
            bad.append((rel, "from a folder that is left out"))
        # 0.86: OPL for Prism: its public list only (above). What the ship set keeps private, named once more
        if rel.startswith(("ne/", "selfkit/")) and rel not in NE_ALLOWED:
            bad.append((rel, "a netemu file that is not on the netemu session's publish list"))
        if rel.startswith("opl/") and rel not in OPL_ALLOWED:
            bad.append((rel, "an OPL for Prism file that is not on the ship set's public list"))
        if rel.startswith("opl/") and (low in ("design.md", "draft_prism_notice.py") or "/bench/" in "/" + rel or "bench_switch" in rel
                                       or "standin" in rel or rel.startswith(("opl/out/", "opl/carrier/out/"))):
            bad.append((rel, "an OPL for Prism file the ship set keeps private"))
        # 0.90: the XMB face: its public list only, and nothing anywhere that is Sony's code, the stand-in, a capture or a key tool
        if rel.startswith("vshplug/") and rel not in VSH_ALLOWED:
            bad.append((rel, "a vshplug file that is not on the face's public list"))
        if any(x in "/" + rel.lower() + "/" for x in ("/ref_private/", "/console_logs/")) or (rel.startswith("vshplug/") and "/tests/" in rel):
            bad.append((rel, "from a private folder (ref_private, console_logs, the plugin's tests)"))
        if low in ("vsh.elf", "emu_run.py", "sign_roundtrip.py", "prism_ne_boot.dat") or low.startswith(("prism_block", "xregistry")) \
                or "face_replay" in low or low.endswith(".self"):
            bad.append((rel, "never published: Sony's code, the stand-in, a capture or a console's settings"))
        if rel.startswith("vshplug/") and low.endswith((".py", ".sh")):
            _t1 = open(p, "rb").read()
            # (a tool that only MENTIONS the stand-in in its notes, as stubcheck.py does, is fine: one that loads it is not)
            for _n in (b"vsh.elf", b"ref_private", b"console_logs", b"import emu_run", b"from emu_run", b"emu_run.py\"", b"emu_run.py'"):
                if _n in _t1:
                    bad.append((rel, "a vshplug tool that names %s (it would read private files)" % _n.decode()))
        if low.endswith(SRC_EXT):
            _n = sony_words(open(p, "rb").read())
            if _n > SONY_WORDS_OK.get(rel, 0):
                bad.append((rel, "holds Sony's XMB code as words (%d runs of 8)" % _n))
        if size > 3 * 1024 * 1024:
            bad.append((rel, "over 3 MB (%d)" % size))
        if f in LEFT_OUT_TOOLS:
            bad.append((rel, "a tool that holds keys"))
        if (low.endswith(SRC_EXT) or f == "Makefile") and rel != "app/tools/export_repo.py":	# (this file names them to cut them)
            _tt = open(p, "rb").read()
            for _w in (b"PRISM_CARD1_HOOK", b"PRISM_BENCH", b"NE_PIN_BENCH", b"card1_override", b"card1_hook", b"PRISM_PATCH_FETCH", b"pcsx2_patches", b"patchfetch", b"pfetch_core"):
                if _w in _tt:
                    bad.append((rel, "test-only code (%s) in a public file" % _w.decode()))
        _hit = ps2_block_public.find(open(p, "rb").read(), PRIV)
        if _hit:
            bad.append((rel, "holds a console's private settings (%d field(s), e.g. %s)" % (len(_hit), _hit[0].split(" ", 1)[1])))
        if low.endswith(SRC_EXT) or low.endswith(".rgba") or rel in OPL_ALLOWED or rel in VSH_ALLOWED:
            t0 = open(p, "rb").read().lower()
            if any(k in t0 for k in KEYS):
                bad.append((rel, "contains a key value"))
        if low.endswith(SRC_EXT) or rel in OPL_ALLOWED or rel in VSH_ALLOWED:
            t = open(p, "rb").read()
            # (the needles are put together here so that this file does not hold them itself)
            for needle in (b"risty" + b"benefits", b"snord" + b"bye"):
                if needle in t:
                    bad.append((rel, "contains a private address"))
            # (the account name in the repository's own address is the one place the name may stay)
            account = (PARTS[0].lower() + "jn12").encode()
            if not is_data(rel):
                seen = t.lower().replace(account, b"")
                if SUPPORT and rel in ("README.md", ".github/FUNDING.yml"):
                    for _l in SUPPORT:
                        seen = seen.replace(_l.lower().encode(), b"")	# the donation link, and only there
                if PARTS[0].lower().encode() in seen:
                    bad.append((rel, "still names the owner"))
                if PARTS[1].encode() in t.lower() or (b"c:\\us" + b"ers") in t.lower() or (b"/us" + b"ers/") in t.lower():
                    bad.append((rel, "still holds a PC user path"))
                if LAN[0].encode() in t or LAN[1].encode() in t.upper():
                    bad.append((rel, "still holds the home network address"))
            # a console's own identifiers: 32 hex digits after the word, or a hardware address
            if re.search(rb"(IDPS|PSID).{0,24}[0-9A-Fa-f]{32}", t) or any(_m.group(0).lower() not in (b"ff:ff:ff:ff:ff:ff", b"00:00:00:00:00:00")
                                                                                for _m in re.finditer(rb"([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}", t)):
                # (0.95: the Ethernet broadcast and all-zero addresses are not a console's: ne/cleanroom/NET_SPEC.md names ff:..:ff)
                bad.append((rel, "contains a console identifier or a hardware address"))
print("%d files copied to %s" % (count, repo))
if bad:
    print("REFUSED, %d problem(s):" % len(bad))
    for b in bad:
        print("  ", b)
    sys.exit(1)
print("nothing forbidden found")
