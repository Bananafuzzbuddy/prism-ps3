"""12-16: cut the console code host/usbcopy_test.c runs out of the app's own source, unchanged but for the time register.
usbcopy_cut.py <src dir> <out dir>. Exit 2 = something was not found (BROKEN, never a pass)."""
import os, sys
S, O = sys.argv[1:3]
rd = lambda n: open(os.path.join(S, n), encoding="utf-8", newline="").read()
def cut(t, a, b):
    if t.count(a) < 1 or b not in t[t.index(a):]: print("BROKEN: not found:", a, "/", b); sys.exit(2)
    i = t.index(a); return t[i:t.index(b, i + len(a))] + "\n"
r, g, m = rd("rip.c"), rd("games.c"), rd("manage.c")
out = {
 "cut_rip.h": cut(r, "static int ps2_img;", "static int batch_d") + cut(r, "static int fat_parts(int i)", "/* the folder on device i") + cut(r, "static const char *sub_on(int i)", "static void draw_pick(")
   + cut(r, "static int verify_parts(", "/* v0.76: the same for a file just written into the card's exFAT part") + cut(r, "static struct\n{\n\tchar dir[220]", "/* ---- v0.15: copy a PS1 / PS3 game from one"),
 "cut_games.h": cut(g, "static int ends_ci(", "\n}\n") + "}\n" + cut(g, "static int rd_ps2p(", "/* v0.13: PS1 and PS3 games on every device"),
 "cut_manage.h": cut(m, "static char del_list[MAX_DEL][256];", "/* ---- webMAN: is a game mounted") + cut(m, "static int exists(", "static void fmt_size(") + cut(m, "static int plan(", "static int busy(")
   + cut(m, "static int gone, failed, stopped;", "static void rm_tree(") + cut(m, "int game_delete(", "/* ---- shortcuts ---- */") + cut(m, "int game_files(", "\n}\n") + "}\n",
}
for n, t in out.items(): open(os.path.join(O, n), "w", newline="").write(t)
