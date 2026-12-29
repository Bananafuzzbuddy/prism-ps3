#!/usr/bin/env python3
"""card32_mutants.py: do host/card32_test.sh, host/card32_gate_test.sh and host/card32_pick_test.sh see a fault in the 32 MB card code? (WSL: python3 host/card32_mutants.py)

Each mutant is src/ with ONE planted fault, copied to a scratch folder; card32_test.sh runs on it (CARD32_SRC).
A mutant is CAUGHT when the test ends with failures (exit 1..98). Exit 99 = the mutant did not build (not a catch),
exit 0 = the test did not see the fault. The unchanged source must pass first.
Exit code = mutants not caught (+100 if the unchanged source fails)."""
import os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.environ.get("CARD32_MUT_SRC") or os.path.join(HERE, "..", "src")    # another tree's src: read and copied, never written
WORK = os.environ.get("CARD32_MUT_WORK") or os.path.expanduser("~/prism_app_host/card32_mut")

# cardpick.c cp_scan's own call of the rule, with its line before it: since 0.99 test 5 the same call stands a second time
# in that file (c2_big_no, slot 2: host/card2_mutants.py judges that one), so the call alone is not one place
CP = ("cp_no[i] = (unsigned char)card32_for_start(chk.nonbc, chk.hen, chk.ne, ne_prism_exact(),\n"
      "\t\t\t\tne_route(model_family(chk.model), 1, g->kind, g->where, NULL) == NE_ROUTE_NE);")

M = [
 ("mark text not written", "vmcnew.c", "	memcpy(m, VMC_MARK_TEXT, 16);\n", ""),
 ("mark pages field not written", "vmcnew.c", "	m[0x11] = 0x01;\n", ""),
 ("main folder's room 127 clusters", "vmc.h", "#define VMC_ROOM32		128", "#define VMC_ROOM32		127"),
 ("alloc_end one too low", "vmcnew.c", "{ 32768, 137, 32615, 128,", "{ 32768, 137, 32614, 128,"),
 ("alloc_offset as on an 8 MB card", "vmcnew.c", "{ 32768, 137, 32615, 128,", "{ 32768, 41, 32615, 128,"),
 ("the 8 MB card's value at +0x170", "vmcnew.c", "4095, 4094, 0x7D01,", "4095, 4094, 0x1F41,"),
 ("the 8 MB card's spare blocks", "vmcnew.c", "128, 4095, 4094,", "128, 1023, 1022,"),
 ("room's chain one short", "vmcnew.c", "fat + 1 < g->room ? (0x80000000 | (fat + 1))", "fat + 2 < g->room ? (0x80000000 | (fat + 1))"),
 ("room's chain never ends", "vmcnew.c", ": fat + 1 == g->room || fat >= ALLOC_END", ": fat >= ALLOC_END"),
 ("room's second cluster not zeroed", "vmcnew.c", "	for (c = 1; c < g->room; c++)", "	for (c = 2; c < g->room; c++)"),
 ("main folder's length stays 2", "vmcnew.c", "put32(pg + 4, 2 * g->room);", "put32(pg + 4, 2);"),
 ("vmc_new32 makes an 8 MB card", "vmcnew.c", "	return new_card(dir, name, 2, unix_s, why, why_n);", "	return new_card(dir, name, 0, unix_s, why, why_n);"),
 ("the 8 MB card gets the room", "vmcnew.c", "static const ps2_geo GEO8 = { 8192, 41, 8135, 32, 1023, 1022, 0x1F41, 1 };", "static const ps2_geo GEO8 = { 8192, 41, 8135, 32, 1023, 1022, 0x1F41, 2 };"),
 ("reader counts the mark as card bytes (the 12-24 trap)", "vmc.c", "	n = (int)(VMC_BODY(c) / (c->page + 16));\n	c->spare = (VMC_BODY(c) % (c->page + 16) == 0", "	n = (int)(c->len / (c->page + 16));\n	c->spare = (c->len % (c->page + 16) == 0"),
 ("reader takes the size without the mark", "vmc.c", "if (c->len == VMC_PS2_32_BYTES && !c->ps1 && mark_of(f, &c->busy))", "if (c->len == VMC_PS2_32_BYTES && !c->ps1)"),
 ("reader takes any file over 16 MB", "vmc.c", "(c->len > 16 * 1024 * 1024 && !c->big)", "(c->len > 64 * 1024 * 1024 && !c->big)"),
 ("reader takes the mark under a PS1 ending", "vmc.c", "if (c->len == VMC_PS2_32_BYTES && !c->ps1 && mark_of", "if (c->len == VMC_PS2_32_BYTES && mark_of"),
 ("mark: text not compared", "vmc.c", "if (memcmp(m, VMC_MARK_TEXT, 16) || m[0x10]", "if (m[0x10]"),
 ("mark: pages field not compared", "vmc.c", "|| m[0x10] != 0x00 || m[0x11] != 0x01 || m[0x12] || m[0x13])", ")"),
 ("mark: the zero part not looked at", "vmc.c", "	for (i = 0x18; i < VMC_MARK_LEN; i++)", "	for (i = VMC_MARK_LEN; i < VMC_MARK_LEN; i++)"),
 ("mark: save marker read from the wrong end", "vmc.c", "*busy = m[0x14] || m[0x15] || m[0x16] || m[0x17];", "*busy = m[0x14];"),
 ("vmc_file_is32 by size alone", "vmc.c", "ok = len == VMC_PS2_32_BYTES && mark_of(f, NULL);", "ok = len == VMC_PS2_32_BYTES;"),
 ("a busy card is copied onto", "vmcw.c", "	if (to->busy)\n", "	if (0)\n"),
 ("a busy card is deleted from", "vmcw.c", "	if (c->busy)\n", "	if (0)\n"),
 ("chain lists hold 8192 clusters again", "vmcw.c", "#define MAX_CL		32768", "#define MAX_CL		8192"),
 ("8192 again and no guard (writes past the list)", "vmcw.c", ("#define MAX_CL		32768", "got = n > MAX_CL ? 0 : chain_list("), ("#define MAX_CL		8192", "got = chain_list(")),
 ("no byte limit on the cards kept", "vmc.c", "	while (n > VMC_KEEP || held() > VMC_KEEP_BYTES)", "	while (n > VMC_KEEP)"),
 ("32 MB cards are read ahead", "vmc.c", "	if (vmc_listed32(k))\n		return 0;\n", ""),
 ("a pinned card is given back", "vmc.c", "if (cards[i].loaded && i != k && i != pin1 && i != pin2 &&", "if (cards[i].loaded && i != k && i != pin2 &&"),
 (".psu files over 9 MB are refused again", "vmcw.c", "if (!to->big && len > 9L * 1024 * 1024)", "if (len > 9L * 1024 * 1024)"),
 ("a .psu of any size is read", "vmcw.c", "if (len < 3 * 512 || len > VMC_PS2_32_CARD)", "if (len < 3 * 512)"),
 ("only the first 48 saves are listed again", "vmc.h", "#define MC_SAVES	254", "#define MC_SAVES	48"),
 ("saves past the list are not counted", "vmc.c", "			c->more++;	/* counted", "			/* counted"),
 ("every save gets its icon read", "vmc.c", "ents && iconfile[0] && c->n < MC_ICONS && j < dlen", "ents && iconfile[0] && j < dlen"),
 ("a file length the card cannot hold is let through", "vmcw.c", "		if (len > (u32)VMC_BODY(from))", "		if (0)"),
 ("the length is held against 4 GB only", "vmcw.c", "		if (len > (u32)VMC_BODY(from))", "		if (len > 0xFFFFFFF0u)"),
 ("the guard before the cluster list is gone", "vmcw.c", "got = n > MAX_CL ? 0 : chain_list(", "got = chain_list("),
 ("the save list reads a file of any length", "vmc.c", "u8 *out = length > (u32)VMC_BODY(c) ? NULL : (u8 *)malloc(length + c->cl);", "u8 *out = (u8 *)malloc(length + c->cl);"),
 ("one file is read under any folder count", "vmc.c", "	if (dlen > 256)	/* as the list does (load_ps2).", "	if (0)	/* as the list does (load_ps2)."),
 # the rule for where such a card is made and given to a game (src/card32.h): judged by card32_gate_test.sh
 ("gate: a 32 MB card on a console with PS2 hardware", "card32.h", "	if (!nonbc || hen)\n", "	if (hen)\n", "gate"),
 ("gate: a 32 MB card on HEN", "card32.h", "	if (!nonbc || hen)\n", "	if (!nonbc)\n", "gate"),
 ("gate: an older Prism netemu is not told apart", "card32.h", "	if (ne == NE_OLDER)\n", "	if (0)\n", "gate"),
 ("gate: a stock netemu counts as Prism's", "card32.h", "	if (ne != NE_INSTALLED)\n", "	if (ne < NE_STOCK)\n", "gate"),
 ("gate: installed counts without the exact answer", "card32.h", "return exact ? CARD32_OK : CARD32_UNSURE;", "return CARD32_OK;", "gate"),
 ("gate: the exact answer is read the wrong way round", "card32.h", "return exact ? CARD32_OK : CARD32_UNSURE;", "return !exact ? CARD32_OK : CARD32_UNSURE;", "gate"),
 ("gate: the exact answer alone is enough (an older netemu, a stock one)", "card32.h", "	if (ne != NE_INSTALLED)\n", "	if (ne != NE_INSTALLED && !exact)\n", "gate"),
 ("gate: every kind of start gets a 32 MB card", "card32.h", "return st == CARD32_OK && !ne_start ? CARD32_NO_START : st;", "return st;", "gate"),
 ("gate: on without the build switch", "card32.h", "#ifndef PRISM_NE_CARD32\n", "#if 0\n", "gate"),
 # the game's "Memory card" list (src/cardpick.c cp_scan): judged by card32_pick_test.sh, which runs it
 ("pick: every kind of start gets a 32 MB card", "cardpick.c", CP, CP.replace("ne_route(model_family(chk.model), 1, g->kind, g->where, NULL) == NE_ROUTE_NE);", "1);"), "pick"),
 ("pick: the start is asked the wrong way round", "cardpick.c", CP, CP.replace("== NE_ROUTE_NE);", "!= NE_ROUTE_NE);"), "pick"),
 ("pick: the model's code is given where its family is asked", "cardpick.c", CP, CP.replace("ne_route(model_family(chk.model), 1,", "ne_route(chk.model, 1,"), "pick"),
 ("pick: the exact answer is not asked", "cardpick.c", CP, CP.replace("chk.ne, ne_prism_exact(),\n", "chk.ne, 1,\n"), "pick"),
 ("pick: HEN is not asked", "cardpick.c", CP, CP.replace("(chk.nonbc, chk.hen, chk.ne,", "(chk.nonbc, 0, chk.ne,"), "pick"),
 ("pick: the same file in slot 1 and the XMB's slot 2", "cardpick.c", "			if (!cp_no[i] && cp_xmb2[0] && !strcasecmp(cp[i].file, cp_xmb2))\n", "			if (0)\n", "pick"),
 ("pick: slot 2's name compared with its case", "cardpick.c", "!strcasecmp(cp[i].file, cp_xmb2))", "!strcmp(cp[i].file, cp_xmb2))", "pick"),
 ("pick: a refused 32 MB card can still be chosen", "cardpick.c", "			if (cp_no[i])\n				cp[i].ok = 0;\n", "", "pick"),
 ("pick: 8 MB cards are judged by the 32 MB rule", "cardpick.c", "		if (cp_big[i])\n		{\n			cp_no[i] = (unsigned char)card32_for_start", "		if (1)\n		{\n			cp_no[i] = (unsigned char)card32_for_start", "pick"),
 ("pick: the netemu found is not asked", "cardpick.c", CP, CP.replace("chk.hen, chk.ne, ne_prism_exact(),", "chk.hen, NE_INSTALLED, ne_prism_exact(),"), "pick"),
]
TESTS = {"card": "card32_test.sh", "gate": "card32_gate_test.sh", "pick": "card32_pick_test.sh"}


def run(src, tag, test="card"):
    env = dict(os.environ, CARD32_SRC=src, CARD32_B=os.path.join(WORK, "b_" + tag), CARD32_GB=os.path.join(WORK, "g_" + tag), CARD32_PB=os.path.join(WORK, "p_" + tag))
    p = subprocess.run(["bash", os.path.join(HERE, TESTS[test])], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    fails = [l for l in p.stdout.splitlines() if l.startswith("FAIL") or "ERROR: AddressSanitizer" in l or "runtime error" in l]
    return p.returncode, fails


def main():
    only = sys.argv[1:]
    shutil.rmtree(WORK, ignore_errors=True)
    os.makedirs(WORK)
    for test in sorted(TESTS):
        rc, fails = run(SRC, "base", test)
        print("unchanged source, %s: exit %d" % (TESTS[test], rc))
        if rc != 0:
            print("   the unchanged source must pass first"); [print("   " + f) for f in fails[:5]]
            return 100
    missed = 0
    for k, m in enumerate(M):
        name, fn, old, new = m[:4]
        test = m[4] if len(m) > 4 else "card"
        if only and str(k) not in only:
            continue
        d = os.path.join(WORK, "src")
        shutil.rmtree(d, ignore_errors=True)
        shutil.copytree(SRC, d)        # all of src: vmc.h pulls in other headers
        s = open(os.path.join(d, fn), encoding="utf-8", newline="").read().replace("\r\n", "\n")
        olds, news = (old, new) if isinstance(old, tuple) else ((old,), (new,))
        for o, n in zip(olds, news):
            if s.count(o) != 1:
                print("%2d NOT PLANTED (%d places) %s" % (k, s.count(o), name)); missed += 1; s = None; break
            s = s.replace(o, n)
        if s is None:
            continue
        open(os.path.join(d, fn), "w", encoding="utf-8", newline="").write(s)
        rc, fails = run(d, "m", test)
        if rc == 99:
            print("%2d DID NOT BUILD      %s" % (k, name)); missed += 1
        elif rc == 0:
            print("%2d NOT SEEN           %s" % (k, name)); missed += 1
        else:
            print("%2d caught (%2d lines)  %s   [%s]" % (k, len(fails), name, fails[0][:90] if fails else "exit %d" % rc))
        sys.stdout.flush()
    print("%d of %d mutants not caught" % (missed, len(M) if not only else len(only)))
    shutil.rmtree(WORK, ignore_errors=True)
    return missed


if __name__ == "__main__":
    sys.exit(main())
