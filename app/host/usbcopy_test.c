/* 12-16: a PS2 disc copied to a USB drive, listed, started by its whole name, copied back and deleted, with the app's own
 * code (usbcopy_cut.py) on a pretend FAT32 drive. A file here is (which image, where in it, how long): what is written is
 * compared with the image as it comes, so a 5 GB disc is copied at full size without storing it. The image is a real
 * ISO 9660 volume whose SYSTEM.CNF lies past 4 GiB: in the SECOND part. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <lv2/sysfs.h>
#include "ps2parts.h"
#include "ripcore.h"
#include "usbps2.h"
#include "discid.h"
typedef struct { char name[104], path[208]; u64 size; u8 kind, where, shortcut, slot, exfat; char id[12], shown[100]; } game_t;
#define P_PS1 0
#define P_PS2 1
#define P_PS3 2
#define P_PSP 3
#define KIND_OPL 6
#define MAX_GAMES 256
static game_t games[4][MAX_GAMES];
static int n_games[4];

static int checks, fails;
static void ok(const char *w, int good) { checks++; fails += !good; printf("%s  %s\n", good ? "PASS" : "FAIL", w); }

/* ---- the image ---- */
#define SEC 2048ull
static u64 cnf_lba;	/* 0 = no volume */
static void put32(u8 *p, u32 v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; p[4] = v >> 24; p[5] = v >> 16; p[6] = v >> 8; p[7] = v; }
static void special(u64 lba, u8 *s)
{
	static const char cnf[] = "BOOT2 = cdrom0:\\SLUS_212.43;1\r\nVER = 1.00\r\n";

	memset(s, 0, SEC);
	if (lba == 16) { s[0] = 1; memcpy(s + 1, "CD001", 5); s[6] = 1; put32(s + 80, 2400000); s[156] = 34; put32(s + 158, 20); put32(s + 166, 4096); s[156 + 25] = 2; s[156 + 32] = 1; }
	else if (lba == 20)
	{
		u8 *d = s; int k;
		for (k = 0; k < 2; k++, d += 34) { d[0] = 34; put32(d + 2, 20); put32(d + 10, 2048); d[25] = 2; d[32] = 1; d[33] = (u8)k; }
		d[0] = 46; put32(d + 2, (u32)cnf_lba); put32(d + 10, sizeof cnf - 1); d[32] = 12; memcpy(d + 33, "SYSTEM.CNF;1", 12);
	}
	else memcpy(s, cnf, sizeof cnf - 1);
}
static void gen(u64 off, u8 *b, u64 n)
{
	static const u64 fixed[2] = { 16, 20 };
	u64 i = 0, w; int k;
	for (; i < n && (off + i) % 8; i++) { w = ((off + i) / 8 + 1) * 0x9E3779B97F4A7C15ull; b[i] = ((u8 *)&w)[(off + i) % 8]; }
	for (; i + 8 <= n; i += 8) { w = ((off + i) / 8 + 1) * 0x9E3779B97F4A7C15ull; memcpy(b + i, &w, 8); }
	for (; i < n; i++) { w = ((off + i) / 8 + 1) * 0x9E3779B97F4A7C15ull; b[i] = ((u8 *)&w)[(off + i) % 8]; }
	for (k = 0; cnf_lba && k < 3; k++)
	{
		u64 a = (k < 2 ? fixed[k] : cnf_lba) * SEC, j; u8 s[SEC];
		if (a + SEC <= off || a >= off + n) continue;
		special(a / SEC, s);
		for (j = 0; j < SEC; j++) if (a + j >= off && a + j < off + n) b[a + j - off] = s[j];
	}
}

/* ---- the drive ---- */
typedef struct { char p[300]; u64 base, size; int used, bad; } vf_t;
static vf_t vf[64];
static struct { int f; u64 pos; } vd[16];
static u64 room = ~0ull;	/* bytes the drive still takes */
static char unlinked[64][300];
static int n_unl, unl_fail_at = -1, biggest_bad, wrote_log_n;
static int ci(const char *a, const char *b) { return strcasecmp(a, b); }	/* FAT names */
static vf_t *vfind(const char *p) { int i; for (i = 0; i < 64; i++) if (vf[i].used && !ci(vf[i].p, p)) return &vf[i]; return NULL; }
static vf_t *vput(const char *p, u64 base, u64 size) { int i; for (i = 0; vf[i].used; i++); memset(&vf[i], 0, sizeof vf[i]); snprintf(vf[i].p, 300, "%s", p); vf[i].used = 1; vf[i].base = base; vf[i].size = size; return &vf[i]; }
static int count(const char *has) { int i, n = 0; for (i = 0; i < 64; i++) n += vf[i].used && strstr(vf[i].p, has) != NULL; return n; }
static void wipe(void) { memset(vf, 0, sizeof vf); memset(vd, 0, sizeof vd); n_unl = 0; unl_fail_at = -1; room = ~0ull; biggest_bad = 0; }
static u64 part_base(const char *p)
{
	const char *s = strstr(p, ".iso."); if (!s) s = strstr(p, ".bin.");
	return s && s[5] >= '0' && s[5] <= '9' ? strtoull(s + 5, NULL, 10) * RC_PART_MAX : 0;
}
s32 sysFsOpen(const char *p, s32 fl, s32 *fd, const void *a, u64 an)
{
	vf_t *f = vfind(p); int i;
	(void)a; (void)an;
	if (fl & SYS_O_CREAT) { if (!f) f = vput(p, 0, 0); f->size = 0; f->base = part_base(p); f->bad = 0; }
	if (!f) return -1;
	for (i = 1; vd[i].f; i++);
	vd[i].f = (int)(f - vf) + 1; vd[i].pos = 0; *fd = i;
	return 0;
}
s32 sysFsRead(s32 fd, void *b, u64 n, u64 *got)
{
	vf_t *f = &vf[vd[fd].f - 1];
	if (!vd[fd].f || !f->used) return -1;
	if (vd[fd].pos + n > f->size) n = f->size - vd[fd].pos;
	gen(f->base + vd[fd].pos, b, n); if (f->bad && n) ((u8 *)b)[0] ^= 1;
	vd[fd].pos += n; *got = n;
	return 0;
}
s32 sysFsWrite(s32 fd, const void *b, u64 n, u64 *w)
{
	static u8 t[1 << 21]; vf_t *f = &vf[vd[fd].f - 1];
	if (!vd[fd].f || n > sizeof t) return -1;
	if (n > room) { *w = room; f->size += room; room = 0; return 0x8001002B; }
	gen(f->base + f->size, t, n); if (memcmp(t, b, n)) f->bad = 1;
	f->size += n; room -= n; *w = n;
	if (!strncmp(f->p, "/dev_usb", 8) && f->size > 0xFFFFFFFFull) biggest_bad = 1;	/* FAT32's limit */
	return 0;
}
s32 sysFsClose(s32 fd) { if (!vd[fd].f) return -1; vd[fd].f = 0; return 0; }
s32 sysFsLseek(s32 fd, s64 o, s32 wh, u64 *pos) { (void)wh; vd[fd].pos = (u64)o; *pos = (u64)o; return 0; }
s32 sysFsStat(const char *p, sysFSStat *st) { vf_t *f = vfind(p); if (!f) return -1; memset(st, 0, sizeof *st); st->st_mode = 0100777; st->st_size = f->size; return 0; }
s32 sysFsUnlink(const char *p) { vf_t *f = vfind(p); if (!f) return -1; if (n_unl == unl_fail_at) { unl_fail_at = -1; return -1; } snprintf(unlinked[n_unl++], 300, "%s", p); f->used = 0; return 0; }
s32 sysFsChmod(const char *p, s32 m) { (void)p; (void)m; return 0; }
static int ren_left = 99; static char ren_last[300];
static s32 sysLv2FsRename(const char *a, const char *b) { vf_t *f = vfind(a); if (!f || vfind(b) || ren_left-- <= 0) return -1; snprintf(f->p, 300, "%s", b); snprintf(ren_last, 300, "%s", b); return 0; }
static int dirpos; static char dirname_[200];
s32 sysFsOpendir(const char *p, s32 *fd) { snprintf(dirname_, 200, "%s/", p); dirpos = 0; *fd = 99; return 0; }
s32 sysFsClosedir(s32 fd) { (void)fd; return 0; }
static s32 sysFsReaddir(s32 fd, sysFSDirent *e, u64 *rd)
{
	(void)fd; *rd = 0;
	for (; dirpos < 64; dirpos++)
		if (vf[dirpos].used && !strncmp(vf[dirpos].p, dirname_, strlen(dirname_)) && !strchr(vf[dirpos].p + strlen(dirname_), '/'))
		{ snprintf(e->d_name, 256, "%s", vf[dirpos++].p + strlen(dirname_)); *rd = 1; return 0; }
	return 0;
}

/* ---- the rest of the app, as far as the cut code calls it ---- */
#define BUF_SZ (1u << 20)
#define TB_HZ 79800000ULL
#define PAD_CIRCLE 1
#define DOT "."
#define MAX_DEL 600
#define EXF0 12
#define IS_EXF(i) ((i) >= EXF0)
#define EXF_SLOT(i) ((i) - EXF0)
#define FAT32_MAX 0xFFFFFFFFull
static struct { const char *path, *name; int fat, present; u64 free; } devs[15];
static u64 total, done, t_shown, clk;
static int bigfile, stop, src_dev = -1, pick_many, exf_ok[3];
static char title[100], first_bad[300], dest_sub[16] = "PS2ISO";
static u8 *buf;
static u64 stop_at = ~0ull;
static u64 tb(void) { return clk += TB_HZ; }
static void logf_(const char *f, ...) { (void)f; wrote_log_n++; }
static void show(const char *w) { (void)w; }
static void progress(void *a, const char *h, const char *t, float f, const char *l) { (void)a; (void)h; (void)t; (void)f; (void)l; }
int app_events(void) { return 0; }
static unsigned pressed(void) { return done >= stop_at ? PAD_CIRCLE : 0; }
static void lr_fs_forget(void) { }
static int slot_dev(int i) { return i == 0 || i == 10 || i == 11; }
static int ps3_dest(void) { return 0; }
static int opl_is_carrier(const char *p) { return strstr(p, "Prism OPL.iso") != NULL; }
static int has_marker(const char *p) { (void)p; return 0; }
static void walk(const char *d, int k) { (void)d; (void)k; }
static int folder_ok(const char *p) { (void)p; return 0; }
static void split_path(const char *p, char *d, int n, const char **nm) { (void)d; (void)n; *nm = p; }
static void cue_files(const char *c, const char *d) { (void)c; (void)d; }
static int busy(const game_t *g, char *w, int n) { (void)g; (void)w; (void)n; return 0; }
static int slot_bad_msg(int s, const char *a, char *w, int n) { (void)s; (void)a; (void)w; (void)n; return 0; }
static int slot_of_game(const game_t *g) { (void)g; return -1; }
static const char *job_title; static u64 t_drawn;
static void tick(const char *h, float d, const char *w, int f) { (void)h; (void)d; (void)w; (void)f; (void)t_drawn; (void)job_title; }
static void rm_tree(const char *d, int k) { (void)d; (void)k; }
static int exfat_delete(int p, const game_t *g, char *m, int n) { (void)p; (void)g; (void)m; (void)n; return -1; }
#include "cut_rip.h"
#define tb tb2
#define ends_ci ends_ci2
#define exists exists2
#include "cut_games.h"
#include "cut_manage.h"

/* ---- the disc copy, as rip_image.h does it ---- */
static int rd2048(void *c, uint32_t lba, uint32_t n, uint8_t *b) { (void)c; gen(lba * SEC, b, n * SEC); return 0; }
static rc_parts ip;
static int wr(void *c, const uint8_t *b, uint32_t n) { (void)c; return rc_parts_write(&ip, b, n); }
static int tk(void *c, uint64_t d, uint64_t t) { (void)c; (void)t; return d >= stop_at; }
static int rip(u32 sectors, const char *dir, const char *name, int fat)
{
	rc_io io; rc_stats st; int r; u8 *b = malloc(256 * SEC);
	memset(&io, 0, sizeof io); memset(&st, 0, sizeof st);
	io.read_2048 = rd2048; io.write = wr; io.tick = tk;
	pk_begin(&ip, dir, name);
	if (rc_parts_begin(&ip, sectors * SEC, RC_PART_MAX, fat ? RC_WHOLE_MAX : 0)) { free(b); return -99; }
	r = rc_rip_dvd(sectors, &io, b, 256, &st);
	if (rc_parts_end(&ip) && !r) r = -5;
	if (pk_finish(&ip, r == 0) && !r) r = -6;
	free(b);
	return r;
}
static void scan(void) { n_games[P_PS2] = 0; scan_fs_ps2("/dev_usb000/PS2ISO", 3); }
static unsigned nopad(void) { return 0; }
static unsigned circle_n; static unsigned circles(void) { return circle_n++ & 1; }

int main(void)
{
	const u32 BIG = 2400000, SMALL = 1464448;	/* 4.9 GB; 3.0 GB */
	const char *D = "/dev_usb000/PS2ISO", *H = "/dev_hdd0/PS2ISO";
	char m[300], fl[64][256]; game_t g; u64 sz; int r, np, i;
	ps2p_t f; u8 x[4096], y[4096]; u64 got;

	buf = malloc(BUF_SZ);
	cnf_lba = 2300000;	/* past 4 GiB */

	/* the rule's edges */
	ok("edge: 4 GiB - 1 is one file, 4 GiB is two", rc_parts_begin(&ip, 0xFFFFFFFFull, RC_PART_MAX, RC_WHOLE_MAX) == 0 && !ip.split && rc_parts_begin(&ip, 0x100000000ull, RC_PART_MAX, RC_WHOLE_MAX) == 0 && ip.split);

	/* the chooser */
	devs[0].fat = devs[2].fat = devs[10].fat = 1; devs[0].present = devs[1].present = devs[2].present = devs[10].present = 1;
	devs[0].free = devs[1].free = devs[2].free = devs[10].free = 8ull << 30;
	total = BIG * SEC; bigfile = 1; ps2_img = 1;
	ok("chooser: a PS2 disc over 4 GB is taken by a USB drive, into PS2ISO", usable(2) && !strcmp(sub_on(2), "PS2ISO"));
	ok("chooser: the SD card as before (PS2PRISM); the Memory Stick's FAT32 part still not", usable(0) && !strcmp(sub_on(0), "PS2PRISM") && !usable(10));
	devs[2].free = total + (64u << 20) - 1; ok("chooser: not without room for all of it and 64 MB", !usable(2));
	devs[2].free++; ok("chooser: with exactly that room, yes", usable(2));
	src_dev = 2; ok("chooser: not the drive it is on", !usable(2)); src_dev = -1;
	devs[2].free = 8ull << 30; ps2_img = 0; ok("chooser: a PS3 or PS1 file over 4 GB is still refused on a USB drive", !usable(2));
	bigfile = 0; total = 1 << 20; ok("chooser: a small one is taken", usable(2)); ps2_img = 1;

	/* under 4 GB */
	wipe(); r = rip(SMALL, D, "Small.iso", 1);
	ok("disc under 4 GB: one file, whole, nothing else", r == 0 && vfind("/dev_usb000/PS2ISO/Small.iso") && vfind("/dev_usb000/PS2ISO/Small.iso")->size == SMALL * SEC && !vf[0].bad && count("/") == 1);
	/* over 4 GB */
	wipe(); r = rip(BIG, D, "Big.iso", 1);
	ok("disc over 4 GB: .0 gets its name last", !strcmp(ren_last, "/dev_usb000/PS2ISO/Big.iso.0"));
	ok("a hidden part is no game", !ps2p_first(".Hid.iso.0", m, sizeof m) && ps2p_first("a.BIN.0", m, sizeof m) && !strcmp(m, "a.BIN"));
	{ vf_t *a = vfind("/dev_usb000/PS2ISO/Big.iso.0"), *b = vfind("/dev_usb000/PS2ISO/Big.iso.1");
	  ok("disc over 4 GB: .0 and .1, every byte right, no file FAT32 cannot hold, no .part left", r == 0 && a && b && a->size == RC_PART_MAX && a->size + b->size == BIG * SEC && !a->bad && !b->bad && count("/") == 2 && !biggest_bad); }
	vput("/dev_usb000/PS2ISO/Other.iso", 0, 700000 * SEC); vput("/dev_usb000/PS2ISO/.Hid.iso.0", 0, 2048); vput("/dev_usb000/PS2ISO/Big.iso.2.part", 0, 2048); vput("/dev_usb000/PS2ISO/note.txt.0", 0, 5);
	scan();
	ok("list: the split game ONCE, by its whole name, with the size of both parts, beside the other game", n_games[P_PS2] == 2 && !strcmp(games[P_PS2][0].path, "/dev_usb000/PS2ISO/Big.iso") && !strcmp(games[P_PS2][0].name, "Big.iso") && games[P_PS2][0].size == BIG * SEC && !strcmp(games[P_PS2][1].name, "Other.iso"));
	ok("list: its ID and kind read although SYSTEM.CNF is in the second part", !strcmp(games[P_PS2][0].id, "SLUS_212.43") && games[P_PS2][0].kind == 0);
	ok("start: the path netemu gets has no .0", !strcmp(usbps2_rel(games[P_PS2][0].path), "/PS2ISO/Big.iso"));
	g = games[P_PS2][0]; snprintf(g.shown, sizeof g.shown, "Big");
	/* the reader across the seam */
	ok("read: across the seam between the parts", ps2p_open(&f, g.path) == 0 && ps2p_pread(&f, RC_PART_MAX - 100, x, 4096, &got) == 0 && got == 4096 && (gen(RC_PART_MAX - 100, y, 4096), !memcmp(x, y, 4096)));
	ok("read: the end is short, not an error", ps2p_pread(&f, BIG * SEC - 10, x, 4096, &got) == 0 && got == 10); ps2p_close(&f);
	/* files for a copy */
	vput("/dev_usb000/PS2ISO/Big.iso.CONFIG", 0, 10);
	r = game_files(P_PS2, &g, fl, 64);
	ok("copy back: one item by the whole's name, then what came with it", r == 2 && !strcmp(fl[0], g.path) && strstr(fl[1], ".CONFIG") && ps2p_stat(fl[0], &sz, &np) == 0 && sz == BIG * SEC && np == 2);
	done = 0; r = copy_to_parts(g.path, H, "Big.iso", sz, 0);
	{ vf_t *a = vfind("/dev_hdd0/PS2ISO/Big.iso"); ok("copy back to the hard disk: ONE whole file, every byte right", r == 0 && a && a->size == BIG * SEC && !a->bad && count("/dev_hdd0") == 1); }
	ok("copy back: read back the same", verify_parts(g.path, H, "Big.iso", sz) == 0);
	vfind("/dev_usb000/PS2ISO/Big.iso.1")->bad = 1; ok("copy back: a difference in the second part is seen", verify_parts(g.path, H, "Big.iso", sz) == -7); vfind("/dev_usb000/PS2ISO/Big.iso.1")->bad = 0;
	done = 0; r = copy_to_parts("/dev_hdd0/PS2ISO/Big.iso", "/dev_usb001/PS2ISO", "Big.iso", sz, RC_WHOLE_MAX);
	ok("hard disk to USB over 4 GB: in parts, read back the same", r == 0 && count("/dev_usb001") == 2 && verify_parts("/dev_hdd0/PS2ISO/Big.iso", "/dev_usb001/PS2ISO", "Big.iso", sz) == 0);
	done = 0; stop_at = 4500000000ull; r = copy_to_parts(g.path, "/dev_usb002/PS2ISO", "Big.iso", sz, RC_WHOLE_MAX); stop_at = ~0ull;
	ok("file copy stopped in the second part: nothing kept", r == -9 && count("/dev_usb002") == 0 && count("/dev_usb000/PS2ISO/Big.iso.") == 4); stop = 0;
	/* delete */
	vput("/dev_usb000/PS2ISO/Big.iso.7", 0, 2048);	/* left from an older copy */
	vfind("/dev_usb000/PS2ISO/Big.iso.2.part")->used = 0; n_unl = 0;
	r = game_delete(nopad, P_PS2, &g, m, sizeof m);
	ok("delete: no part left, the .CONFIG gone too, the other game and the copies elsewhere stay", r == 0 && count("/dev_usb000/PS2ISO/Big") == 0 && vfind("/dev_usb000/PS2ISO/Other.iso") && count("/dev_hdd0") == 1 && count("/dev_usb001") == 2);
	ok("delete: .0 goes after every other part", !strcmp(unlinked[2], "/dev_usb000/PS2ISO/Big.iso.0"));

	/* delete, stopped or failing */
	wipe(); vput("/dev_usb000/PS2ISO/Big.iso.0", 0, 4096); vput("/dev_usb000/PS2ISO/Big.iso.1", 4096, 10);
	circle_n = 0; r = game_delete(circles, P_PS2, &g, m, sizeof m);
	ok("delete: Circle in the middle does not leave one part behind", count("Big") == 0);
	wipe(); vput("/dev_usb000/PS2ISO/Big.iso.0", 0, 4096); vput("/dev_usb000/PS2ISO/Big.iso.1", 4096, 10); unl_fail_at = 0;
	r = game_delete(nopad, P_PS2, &g, m, sizeof m); scan();
	ok("delete: a part that will not go: said, and the game is still listed so it can be tried again", r != 0 && count("Big") == 2 && n_games[P_PS2] == 1);

	/* stop and a full drive, in each part */
	for (i = 0; i < 2; i++)
	{
		wipe(); vput("/dev_usb000/PS2ISO/Keep.iso", 0, 2048); stop_at = i ? 4500000000ull : 1000000000ull; r = rip(BIG, D, "Big.iso", 1); stop_at = ~0ull; scan();
		ok(i ? "disc copy stopped in .1: nothing kept, nothing listed" : "disc copy stopped in .0: nothing kept, nothing listed", r == RC_STOP && count("Big") == 0 && n_games[P_PS2] == 1);
		wipe(); room = i ? 4500000000ull : 1000000000ull; r = rip(BIG, D, "Big.iso", 1); scan();
		ok(i ? "drive full in .1: an error, nothing kept" : "drive full in .0: an error, nothing kept", r == RC_EWRITE && count("Big") == 0 && n_games[P_PS2] == 0);
	}
	/* a copy over an older one */
	wipe(); for (i = 0; i < 3; i++) { snprintf(m, sizeof m, "/dev_usb000/PS2ISO/Big.iso.%d", i); vput(m, 0, 2048); }
	r = rip(BIG, D, "Big.iso", 1); scan(); ok("over an older split copy: its extra part is gone, one game", r == 0 && count("Big") == 2 && n_games[P_PS2] == 1 && games[P_PS2][0].size == BIG * SEC);
	r = rip(1000, D, "Big.iso", 1); ok("a small one over a split one: one file, no old part", r == 0 && count("Big") == 1);
	/* naming cut short: .1 has its name, .0 has not */
	wipe(); vput("/dev_usb000/PS2ISO/Big.iso.0.part", 0, 4096); vput("/dev_usb000/PS2ISO/Big.iso.1", 4096, 10); scan(); ok("power cut while the parts get their names: no short game is listed", n_games[P_PS2] == 0);
	wipe(); ren_left = 1; r = rip(BIG, D, "Big.iso", 1); ren_left = 99; ok("a part that cannot be named: an error, nothing kept", r == -6 && count("Big") == 0);
	/* sets that are not one disc */
	wipe(); vput("/dev_usb000/PS2ISO/Gap.iso.0", 0, 4096); vput("/dev_usb000/PS2ISO/Gap.iso.2", 0, 10); vput("/dev_usb000/PS2ISO/Odd.iso.0", 0, 4097); vput("/dev_usb000/PS2ISO/Odd.iso.1", 0, 10); vput("/dev_usb000/PS2ISO/Nul.iso.0", 0, 0);
	for (i = 0; i < 17; i++) { snprintf(m, sizeof m, "/dev_usb000/PS2ISO/Many.iso.%d", i); vput(m, 0, 2048); }
	scan(); ok("list: a gap, an odd part, an empty part, 17 parts: left out, as netemu's module refuses them", n_games[P_PS2] == 0);
	vfind("/dev_usb000/PS2ISO/Many.iso.16")->used = 0; scan(); ok("list: 16 parts are fine", n_games[P_PS2] == 1 && games[P_PS2][0].size == 16 * 2048);
	wipe(); vput("/dev_usb000/PS2ISO/Both.ISO.0", 0, 2048); vput("/dev_usb000/PS2ISO/Both.ISO", 0, 8192); scan(); ok("list: whole and parts of one name: once, the whole", n_games[P_PS2] == 1 && games[P_PS2][0].size == 8192);
	wipe(); vput("/dev_hdd0/PS2ISO/H.iso.0", 0, 2048); n_games[P_PS2] = 0; scan_fs_ps2(H, 2); ok("list: parts on the hard disk are not listed (webMAN mounts whole files there)", n_games[P_PS2] == 0);
	printf("usbcopy: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
