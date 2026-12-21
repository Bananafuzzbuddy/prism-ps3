"""Planted mistakes in src/bt_pads.c: each must make bt_pads_test.sh fail. python3 bt_pads_mut.py"""
import os, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
SRC = open(os.path.join(HERE, "..", "src", "bt_pads.c")).read()
M = [
    ("grow check gone", "if (n < 11 || n + GROW > DESC_MAX)", "if (n < 11 || n > DESC_MAX)"),
    ("two hats fixed", "if (hits != 1)\n\t\treturn 0;", "if (hits < 1)\n\t\treturn 0;"),
    ("wrapper not checked", "if (memcmp(s, w, 11))\n\t\treturn 0;", "if (0)\n\t\treturn 0;"),
    ("hat in the wrapper accepted", "if (at < 11)\n\t\treturn -1;", "if (at < 10)\n\t\treturn -1;"),
    ("tail not zeroed", "memset(b + DESC_AT + m, 0, (size_t)(REC_END - DESC_AT - m));", ";"),
    ("crc poly", "0xEDB88320u", "0xEDB88321u"),
    ("dup not refused", "return BT_PADS_E_DUP;", "break;"),
    ("unused key not refused", "if (!k[8])\n\t\t\treturn BT_PADS_E_KEY_UNUSED;", "if (0)\n\t\t\treturn BT_PADS_E_KEY_UNUSED;"),
    ("desc len off by one", "if (dlen == 0 || dlen > DESC_MAX)", "if (dlen == 0 || dlen >= DESC_MAX)"),
    ("4d26 not skipped", "\t\ti += 2;\n\twhile", "\t\t;\n\twhile"),
    ("last record wins", "!w[k].found && j < w[k].nid", "j < w[k].nid"),
    ("unused link key taken", "|| !lk->val[0xC])", ")"),
    ("short sdpinfo taken", "sd->len != 0x274", "sd->len < 0x274"),
    ("any pad taken", "if (!is_wanted(be16(rec + 2), be16(rec + 4)))", "if (0)"),
    ("class of device from the wrong place", "lk->val + 0x54, 4", "lk->val + 0x50, 4"),
    ("invalid file written", "if (bt_pads_check(out, len) != BT_PADS_OK)", "if (0)"),
    ("long names not stopping", "ln == 0 || ln > 300)", "ln == 0)"),
    ("no hat fix", "if (bt_pads_fix_hat(e + BT_PADS_KEY) < 0)", "if (0)"),
    ("cut name entry read", "if (i + 5 > n)\n\t\t\treturn -1;", "if (i + 5 > n)\n\t\t\tbreak;"),
    ("refused blob kept", "goto done;\t\t\t\t\t/* build(): bad blob size */", ";"),
]
caught = 0
for name, a, b in M:
    if SRC.count(a) != 1:
        print("BROKEN  %s: the text to change is not there once" % name); continue
    d = tempfile.mkdtemp()
    open(os.path.join(d, "bt_pads.c"), "w").write(SRC.replace(a, b))
    r = subprocess.run(["bash", os.path.join(HERE, "bt_pads_test.sh")], env=dict(os.environ, BT_PADS_SRC=d), capture_output=True, text=True)
    last = (r.stdout.strip().splitlines() or ["?"])[-1]
    ok = r.returncode != 0 and " 0 failed" not in last
    caught += ok
    print("%s  %s | %s" % ("caught " if ok else "MISSED ", name, last))
print("bt_pads planted mistakes: %d, caught %d" % (len(M), caught))
sys.exit(0 if caught == len(M) else 1)
