"""12-19: btfix lines follow chk.fw_mods & FW_BTFIX (fwrow.h), not the version number. 12-15: the REAL onxmb.bat functions of src/setup.c (cut out by name) on a fake disk: an older Prism block gets the btfix lines.
   wsl -d PSBBN -- python3 host/btfix_block_test.py [--mutants]"""
import os, re, subprocess, sys, tempfile
H = os.path.dirname(os.path.abspath(__file__)); SRC = open(os.path.join(H, "../src/setup.c"), encoding="utf-8").read()
OLD = open(os.path.join(H, "../backup_2026-12-15_pre_btfix/setup.c"), encoding="utf-8").read()
def fn(s, name):
    m = re.search(r"^(?:static )?(?:const char \*|int |void )%s\([^;]*?\)[^\n;]*\n\{.*?^\}\n" % re.escape(name), s, re.S | re.M)
    assert m, name; return m.group(0)
def defs(s): return "\n".join(m.group(0) for m in re.finditer(r"^#define (?:SRC_STAGE2|DST_STAGE2|ONXMB|ONXMB_NEW|ONXMB_OLD|PENDING|MAP_LINE|MARK_BEGIN|MARK_END|BAT_MAX|BLOCK_MAX|BTFIX_PRX|APP_SETUP)\s.*$", s, re.M))
SHIM = r'''
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <sys/stat.h>
#include <unistd.h>
typedef int s32; typedef uint64_t u64; typedef unsigned char u8; typedef struct stat sysFSStat;
#define SYS_O_RDONLY 0
#define SYS_O_WRONLY 1
#define SYS_O_CREAT 2
#define SYS_O_TRUNC 4
static char root[400]; static FILE *F[64]; static int fail_ren, fail_wr, writes;
static const char *P(const char *p){ static char b[4][900]; static int i; i=(i+1)&3; snprintf(b[i],900,"%s/%s",root,p); for(char*c=b[i]+strlen(root)+1;*c;c++) if(*c=='/')*c='!'; return b[i]; }
static int sysFsOpen(const char*p,int fl,s32*fd,void*a,int n){ (void)a;(void)n; FILE*f; if(fl&1){writes++; if(fail_wr&&strstr(p,"before_update"))return -1;} f=fopen(P(p),(fl&1)?"wb":"rb"); if(!f)return -1; for(int i=1;i<64;i++)if(!F[i]){F[i]=f;*fd=i;return 0;} return -1; }
static int sysFsRead(s32 fd,void*b,u64 n,u64*r){*r=fread(b,1,n,F[fd]);return 0;}
static int sysFsWrite(s32 fd,const void*b,u64 n,u64*r){*r=fwrite(b,1,n,F[fd]);return 0;}
static int sysFsClose(s32 fd){fclose(F[fd]);F[fd]=0;return 0;}
static int sysFsChmod(const char*p,int m){(void)p;(void)m;return 0;}
static int sysFsStat(const char*p,sysFSStat*s){return stat(P(p),s);}
static int sysFsUnlink(const char*p){return unlink(P(p));}
static int sysLv2FsRename(const char*a,const char*b){return fail_ren?-1:rename(P(a),P(b));}
enum { SU_NONE, SU_APP, SU_BENCH, SU_CONFLICT };
#include "fwrow.h"
static struct { int a01, fw_num, fw_mods; } chk; static struct { int state; char line[120]; } su;
'''
MAIN = r'''
int main(int c,char**v){ snprintf(root,sizeof root,"%s",v[1]); chk.a01=strchr(v[2],'a')!=0; chk.fw_num=strchr(v[2],'o')?488:strchr(v[2],'n')?492:strchr(v[2],'u')?0:493; chk.fw_mods=strchr(v[2],'o')||strchr(v[2],'n')||strchr(v[2],'u')||strchr(v[2],'d')?0:strchr(v[2],'b')?(FW_ALL&~FW_BTFIX):FW_ALL; if(strchr(v[2],'t')){fputs(block_text(),stdout);return 0;}
 fail_ren=strchr(v[2],'r')!=0; fail_wr=strchr(v[2],'w')!=0; bat_read(); classify(); int r=block_refresh(); printf("%d %d %d",su.state,r,writes); return 0; }
'''
NAMES = ["read_all", "write_all", "exists", "block_text", "map_full"]
def build(s, d, refresh=True):
    body = SHIM + defs(s) + "\n" + "".join(fn(s, n) for n in NAMES) + "static char bat[BAT_MAX + 1];\n" + "".join(fn(s, n) for n in ["bat_read", "bat_write", "classify"])
    body += fn(s, "block_refresh") if refresh else "static int block_refresh(void){return 0;}\n"
    c = os.path.join(d, "t%d.c" % refresh); open(c, "w").write(body + MAIN); x = c[:-2]
    subprocess.run(["gcc", "-O1", "-Wall", "-Wno-unused-function", "-Wno-format-truncation", "-fsanitize=address,undefined", "-I", os.path.join(H, "../src"), "-o", x, c], check=True, capture_output=True); return x
BAT, NEWF, BAK = "!dev_hdd0!onxmb.bat", "!dev_hdd0!onxmb.bat.prism_new", "!dev_hdd0!tmp!prism_onxmb_before_update.bat"
def text_fw(x, d, fl): return subprocess.run([x, d, "t" + fl], capture_output=True, text=True, check=True).stdout
def run(s, quiet=False):
    bad = n = 0
    with tempfile.TemporaryDirectory() as d:
        x, o = build(s, d), build(OLD, d, False)
        for a01 in ("", "a"):
            text = lambda b: subprocess.run([b, d, "t" + a01], capture_output=True, text=True, check=True).stdout
            new, old = text(x), text(o); a, z = "# mine\nif exist /x\ncall /y\nend if\n", "# after\nmap /a=/b\n"
            T = [  # name, file, flags, btfix there, want state, want result, want file
              ("0.95 block alone", old, "", 1, 1, 1, new), ("own lines before", a + old, "", 1, 1, 1, a + new), ("before and after", a + old + z, "", 1, 1, 1, a + new + z),
              ("CRLF file", (a + old + z).replace("\n", "\r\n"), "", 1, 1, 1, a.replace("\n", "\r\n") + new + z.replace("\n", "\r\n")), ("no last newline", a + old[:-1], "", 1, 1, 1, a + new),
              ("already today's", a + new + z, "", 1, 1, 0, None), ("no btfix in the package", a + old, "", 0, 1, 0, None), ("not set up", a + z, "", 1, 0, 0, None),
              ("two blocks", old + old, "", 1, 1, -1, None), ("end before begin", "# PRISM-APP-SETUP end\n" + old.split("# PRISM-APP-SETUP end")[0], "", 1, 1, -1, None),
              ("zero byte after", a + old + "x\0y\n", "", 1, 1, -1, None), ("too big", a + old + "#" * 70000, "", 1, 1, -1, None), ("just no room", old + "#" * (60 * 1024 - len(old) - 20), "", 1, 1, -2, None),
              ("backup cannot be written", a + old, "w", 1, 1, -3, None), ("rename fails", a + old + z, "r", 1, 1, -13, None)]
            cf = "map /dev_flash/ps2emu/ps2%semu_stage2.bin=/other\n" % ("hw" if a01 else "gx"); by = "/loadprx_ps3?prx=/dev_hdd0/game/PRSM00001/USRDIR/btfix.sprx\n"
            for w in "onudb":   # 4.88, 4.92, not readable, 4.93 with another vsh.self (d: fw_num 493, no bits), a row without FW_BTFIX (b): the lines come out, none go in (12-17, 12-19)
                T += [(w + " lines out", a + new + z, w, 1, 1, 1, a + old + z), (w + " lines out, btfix not in the package", a + new, w, 0, 1, 1, a + old), (w + " nothing to take out", a + old + z, w, 1, 1, 0, None),
                  (w + " CRLF", (a + new + z).replace("\n", "\r\n"), w, 1, 1, 1, a.replace("\n", "\r\n") + old + z.replace("\n", "\r\n")), (w + " another tool's stage2 too", a + new + cf, w, 1, 3, 1, a + old + cf),
                  (w + " not set up", a + z, w, 1, 0, 0, None), (w + " a line of the user's own", a + by, w, 1, 0, -1, None), (w + " two blocks", new + new, w, 1, 1, -1, None),
                  (w + " backup cannot be written", a + new, w + "w", 1, 1, -3, None), (w + " rename fails", a + new + z, w + "r", 1, 1, -13, None)]
                n += 1; ok = text_fw(x, d, w + a01) == old; bad += not ok
                if not ok and not quiet: print("FAIL text on", w)
            T += [("4.93 and another tool's stage2", a + new + cf, "", 1, 3, 0, None)]
            for name, f, fl, has, ws, wr, wf in T:
                for q in os.listdir(d):
                    if q.startswith("!"): os.remove(os.path.join(d, q))
                f = f.encode(); open(os.path.join(d, BAT), "wb").write(f)
                if has: open(os.path.join(d, "!dev_hdd0!game!PRSM00001!USRDIR!btfix.sprx"), "wb").write(b"x")
                p = subprocess.run([x, d, fl + a01 + "-"], capture_output=True, text=True); got = p.stdout.split()
                now = open(os.path.join(d, BAT), "rb").read() if os.path.exists(os.path.join(d, BAT)) else None
                ok = p.returncode == 0 and got[:2] == [str(ws), str(wr)] and now == (f if wf is None else wf.encode())
                if wr == 1: ok = ok and open(os.path.join(d, BAK), "rb").read() == f and not os.path.exists(os.path.join(d, NEWF))
                if wr == 0: ok = ok and got[2] == "0"
                n += 1; bad += not ok
                if not ok and not quiet: print("FAIL", name, a01, got, p.stderr[-300:], now and now[-200:])
            # the text: one load-once line for btfix, guarded, inside the markers; everything else as 0.95 wrote it
            L, g = new.split("\n"), "/dev_hdd0/game/PRSM00001/USRDIR/btfix.sprx"; k = L.index("if exist " + g) if "if exist " + g in L else -1
            ok = k > 0 and L[k:k + 4] == ["if exist " + g, "/loadprx_ps3?prx=" + g, "end if", "# PRISM-APP-SETUP end"] and "\n".join(L[:k] + L[k + 3:]) == old
            n += 1; bad += not ok
            if not ok and not quiet: print("FAIL text", new)
    return n, bad
if "--mutants" in sys.argv:
    M = [("\\n/loadprx_ps3?prx=\"", "\\n/loadprx.ps3?prx=\""), ("|| !exists(BTFIX_PRX)))", "))"), ("(chk.fw_mods & FW_BTFIX) ? ", "chk.fw_num != 488 ? "), ("(chk.fw_mods & FW_BTFIX) ? ", "chk.fw_num >= 492 ? "), ("(chk.fw_mods & FW_BTFIX) ? ", "chk.fw_num ? "),
         ("(chk.fw_mods & FW_BTFIX) ? ", "chk.fw_num == 493 ? "), ("(chk.fw_mods & FW_BTFIX) ? ", "chk.fw_mods ? "), ("(chk.fw_mods & FW_BTFIX) ? ", "(chk.fw_mods & FW_VMCREG) ? "), ("(chk.fw_mods & FW_BTFIX) ? ", "1 ? "), ("(chk.fw_mods & FW_BTFIX) ? ", "0 ? "),
         ("if ((chk.fw_mods & FW_BTFIX) && (su.state", "if ((su.state"), ("if ((chk.fw_mods & FW_BTFIX) && (su.state", "if (chk.fw_num == 493 && (su.state"), ("if ((chk.fw_mods & FW_BTFIX) && (su.state", "if ((chk.fw_mods & FW_VMCREG) && (su.state"),
         ("\tif (!(chk.fw_mods & FW_BTFIX) && !strstr(bat, \"prx=\" BTFIX_PRX))\n\t\treturn 0;\n", ""), ("!(chk.fw_mods & FW_BTFIX) && !strstr", "chk.fw_num != 493 && !strstr"), ("!(chk.fw_mods & FW_BTFIX) && !strstr", "!strstr"), ("strstr(b + 1, MARK_BEGIN) ||", ""), ("len >= BAT_MAX ||", ""), ("|| (int)strlen(bat) != len)", ")"),
         ("b ? strstr(b, MARK_END) : NULL", "strstr(bat, MARK_END)"), ("if (len - (int)(e - b) + (int)strlen(block) > BAT_MAX)\n\t\treturn -2;", ""), ("bat, block, e);\n\tif (write_all(ONXMB_OLD", "bat, block, \"\");\n\tif (write_all(ONXMB_OLD"),
         ("if (r && !exists(ONXMB))\n\t\twrite_all(ONXMB, back, len);", ""), ("&& !memcmp(b, block, strlen(block)))\n\t\treturn 0;", "&& 0)\n\t\treturn 0;"), ("\treturn -3;\n\tr = bat_write", "\t;\n\tr = bat_write")]
    for a, b in M:
        c = SRC.count(a); r = "BROKEN %d" % c
        if c == 1:
            try: r = "killed" if run(SRC.replace(a, b), True)[1] else "SURVIVED"
            except subprocess.CalledProcessError as e: r = "BROKEN " + str(e.stderr)[-200:]
        print(r, "|", a[:60].replace("\n", " "))
else:
    n, bad = run(SRC); print("btfix_block_test: %d checks, %d failed" % (n, bad)); sys.exit(bad != 0)
