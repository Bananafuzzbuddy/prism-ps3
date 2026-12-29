/* 0.99: questions to ne_prism_exact() and to the netemu states (src/ne_prism.c) that host/ne_update_test.c does not
 * ask, on the real stock file with the real patches and keys (read, never printed, never written to a disk). From
 * the independent review of 0.99 test 2 (2026-12-25).
 *
 * The stand-in disk is host/ne_update_test.c's, copied, with three faults more:
 *   no_open  = a file that is THERE (stat answers) and cannot be opened for reading
 *   bad_read = a file that opens and whose read fails
 *   swap     = a file whose content is another one after N reads (the record changing in the middle of one look)
 * Every case starts on an empty disk. The checks say what should hold: every damaged case reads as 0.98 did, and
 * nothing is "exact" unless it is.
 *
 * args: old.nepatch new.nepatch stock.self keys ldr_curves [the ne19 SELF of the NE_SHIP test packages] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <lv2/sysfs.h>
#include "ne_gate.h"
#include "ne_install.h"
#include "ne_prism.h"
#include "ne_own.h"
#include "ne_keep.h"
#include "card32.h"
#include "vidset_core.h"
#include "sha256.h"

static int checks, fails;
static void ok(const char *what, int good) { checks++; if (!good) fails++; printf("%s %s\n", good ? "PASS" : "FAIL", what); }

#define NF 32
static struct { char path[200]; unsigned char *d; u64 n; int used; } mf[NF];
static struct { int f; u64 pos; int wr; int bad; } fds[16];
static int blind, fail_flash_write;
static const char *no_open, *bad_read;	/* mine */
static const char *flaky; static int flaky_n;	/* mine: the next flaky_n opens of this file fail, then it reads again */
static const char *swap_path; static int swap_after; static const unsigned char *swap_d; static u64 swap_n;	/* mine: after swap_after more reads the file is swap_d */
static int put(const char *p, const void *d, u64 n);

static const char *real(const char *p, char *b)
{
	if (!strncmp(p, "/dev_blind", 10)) { snprintf(b, 200, "/dev_flash%s", p + 10); return b; }
	return p;
}
static int closed(const char *p) { return !strncmp(p, "/dev_blind", 10) && !blind; }
static int find(const char *p) { char b[200]; int i; if (closed(p)) return -1; p = real(p, b); for (i = 0; i < NF; i++) if (mf[i].used && !strcmp(mf[i].path, p)) return i; return -1; }
static int put(const char *p, const void *d, u64 n)
{
	char b[200]; int i = find(p);
	if (i < 0) { for (i = 0; i < NF && mf[i].used; i++) ; if (i == NF) { printf("BROKEN: disk full\n"); exit(3); } }
	free(mf[i].d); snprintf(mf[i].path, sizeof mf[i].path, "%s", real(p, b));
	mf[i].d = malloc(n ? n : 1); memcpy(mf[i].d, d, n); mf[i].n = n; mf[i].used = 1; return i;
}
static void del(const char *p) { int i = find(p); if (i >= 0) { free(mf[i].d); memset(&mf[i], 0, sizeof mf[i]); } }
static int is(const char *p, const unsigned char *d, u64 n) { int i = find(p); return i >= 0 && mf[i].n == n && !memcmp(mf[i].d, d, n); }

s32 sysFsOpen(const char *path, s32 fl, s32 *fd, const void *a, u64 as)
{
	int i, f = find(path), w = (fl & 3) != SYS_O_RDONLY;
	(void)a; (void)as;
	if (!w && no_open && !strcmp(path, no_open)) return -1;	/* mine */
	if (!w && flaky && flaky_n > 0 && !strcmp(path, flaky)) { flaky_n--; return -1; }	/* mine */
	if (!w && swap_path && !strcmp(path, swap_path))	/* mine */
	{
		if (swap_after > 0) swap_after--;
		else { put(path, swap_d, swap_n); swap_path = NULL; f = find(path); }
	}
	if (w && (closed(path) || !strncmp(path, "/dev_flash", 10))) return -1;
	if (w) f = put(path, "", 0);
	if (f < 0) return -1;
	for (i = 3; i < 16 && fds[i].f; i++) ;
	fds[i].f = f + 1; fds[i].pos = 0; fds[i].wr = w && fail_flash_write && !strncmp(path, "/dev_blind", 10);
	fds[i].bad = !w && bad_read && !strcmp(path, bad_read);	/* mine */
	*fd = i; return 0;
}
s32 sysFsRead(s32 fd, void *p, u64 len, u64 *nr)
{
	int f = fds[fd].f - 1; u64 n = mf[f].n - fds[fd].pos; if (n > len) n = len;
	if (fds[fd].bad) { *nr = 0; return -1; }	/* mine */
	memcpy(p, mf[f].d + fds[fd].pos, n); fds[fd].pos += n; *nr = n; return 0;
}
s32 sysFsWrite(s32 fd, const void *p, u64 n, u64 *w)
{
	int f = fds[fd].f - 1;
	*w = 0; if (fds[fd].wr) return -1;
	mf[f].d = realloc(mf[f].d, mf[f].n + n + 1); memcpy(mf[f].d + mf[f].n, p, n); mf[f].n += n; *w = n; return 0;
}
s32 sysFsClose(s32 fd) { fds[fd].f = 0; return 0; }
s32 sysFsStat(const char *p, sysFSStat *st)
{
	int f = find(p); memset(st, 0, sizeof *st);
	if (f < 0) return !strcmp(p, "/dev_blind/ps2emu") && blind ? 0 : -1;
	st->st_size = mf[f].n; return 0;
}
s32 sysFsMkdir(const char *p, s32 m) { (void)p; (void)m; return 0; }
s32 sysFsUnlink(const char *p) { if (find(p) < 0 || !strncmp(p, "/dev_flash", 10)) return -1; del(p); return 0; }
s32 sysFsChmod(const char *p, s32 m) { (void)p; (void)m; return 0; }
long noship_syscall(int n, unsigned long a, unsigned long b)
{
	char t[200]; int i = find((const char *)a);
	if (n != 812 || i < 0 || closed((const char *)b) || find((const char *)b) >= 0) return -1;
	snprintf(mf[i].path, sizeof mf[i].path, "%s", real((const char *)b, t)); return 0;
}
int wm_get(const char *url, char *resp, int rn) { (void)resp; (void)rn; if (strncmp(url, "/dev_blind?", 11)) return -1; blind = url[11] == '1'; return 200; }

static unsigned char *load(const char *p, u64 *n)
{
	FILE *f = fopen(p, "rb"); unsigned char *d;
	if (!f) { printf("BROKEN: no file %s\n", p); exit(3); }
	fseek(f, 0, SEEK_END); *n = (u64)ftell(f); rewind(f); d = malloc(*n); if (fread(d, 1, *n, f) != *n) exit(3); fclose(f); return d;
}
static int rec_is(const char *want)
{
	int i = find(NE_OWN_RECORD); char t[41];
	return i >= 0 && !ne_own_record_target((const char *)mf[i].d, mf[i].n, t) && !strcmp(t, want);
}
#define KEYS "/dev_usb000/PRISM_KEYS/keys"
#define CURV "/dev_usb000/PRISM_KEYS/ldr_curves"

static u64 on, nn, sn, kn, cn;
static unsigned char *old, *nw, *st, *k, *cv, *cur;
static u64 curn;
static char msg[300], to[41], tn[41];

static const char *sname(int s) { return s == NE_INSTALLED ? "INSTALLED" : s == NE_OLDER ? "OLDER (Update)" : s == NE_STOCK ? "STOCK" : s == NE_UNKNOWN ? "UNKNOWN" : "MISSING"; }
static const char *rname(int r) { return r == NE_ROW_REMOVE ? "Remove" : r == NE_ROW_UPDATE ? "Update" : r == NE_ROW_INSTALL ? "Install" : r == NE_ROW_ABSENT ? "not in this version" : "none"; }
static const char *cname(int c) { return c == CARD32_OK ? "OK" : c == CARD32_UNSURE ? "cannot tell" : c == CARD32_OLD_NETEMU ? "Update first" : c == CARD32_NO_NETEMU ? "Install first" : "other"; }
static const char *vname(int v) { return v == VID_ST_OK ? "OK" : v == VID_ST_UNSURE ? "cannot tell" : v == VID_ST_OLD_NETEMU ? "Update first" : v == VID_ST_NO_NETEMU ? "Install first" : "other"; }

/* ONE look at the flash, and what the app makes of it on a slim with Cobra: the state, the SETTINGS row, exact, the
 * 32 MB card rule, the picture size rule */
static int S, ROW, EXA, C32, VID;
static void look(const char *tag)
{
	S = ne_prism_state(); EXA = ne_prism_exact();
	ROW = ne_row(1, S, ne_prism_shipped(), 0);
	C32 = card32_state(1, 0, S, EXA);
	VID = vid_rule(1, 1, 0, S == NE_INSTALLED, S == NE_OLDER, EXA);
	printf("     %s: state %s, row %s, exact %d, 32 MB card: %s, picture size: %s\n", tag, sname(S), rname(ROW), EXA, cname(C32), vname(VID));
}

/* an empty disk, the stock file in flash, the stick in, this patch in the package, and an Install from it */
static int fresh(const unsigned char *patch, u64 pn, int keep)
{
	int i, r;

	for (i = 0; i < NF; i++) { free(mf[i].d); memset(&mf[i], 0, sizeof mf[i]); }
	memset(fds, 0, sizeof fds);
	blind = fail_flash_write = 0; no_open = bad_read = NULL; flaky = NULL; flaky_n = 0; swap_path = NULL;
	put(NE_FLASH, st, sn); put(NE_SRC_PATCH, patch, pn); put(KEYS, k, kn); put(CURV, cv, cn);
	put(NE_SRC_CHT, "cht", 3); put(NE_SRC_CARRIER, "iso", 3);
	ne_prism_keep_set(keep);
	r = ne_prism_install(msg, sizeof msg);
	i = find(NE_FLASH);
	free(cur); curn = mf[i].n; cur = malloc(curn); memcpy(cur, mf[i].d, curn);
	return r == 1 && ne_prism_state() == NE_INSTALLED && !is(NE_FLASH, st, sn);
}

/* the record on the disk, with its target line changed: NULL = the line taken out, else these 40 characters */
static void rec_target(const char *hex40)
{
	int i = find(NE_OWN_RECORD); char b[400]; char *a;

	memcpy(b, mf[i].d, mf[i].n); b[mf[i].n] = 0;
	a = strstr(b, "target=");
	if (!a) { printf("BROKEN: the record has no target line\n"); exit(3); }
	if (hex40) memcpy(a + 7, hex40, 40); else *a = 0;
	put(NE_OWN_RECORD, b, strlen(b));
}

static void damaged(const char *tag, const char *what, int mode)
{
	int r;
	const int head_whole = mode == 6;	/* the patch's head (its target) is whole: only a later Install can find the damage */

	printf("-- %s. a HEALTHY install on THIS Prism's patch, keys kept; then the packed patch %s\n", tag, what);
	ok("   setup: installed on the new target, keys kept, exact", fresh(nw, nn, 1) && rec_is(tn) && ne_prism_keys_kept() && ne_prism_exact());
	if (mode == 1) no_open = NE_SRC_PATCH;
	else if (mode == 2) bad_read = NE_SRC_PATCH;
	else if (mode == 3) del(NE_SRC_PATCH);
	else if (mode == 4) { unsigned char *bad = malloc(nn); memcpy(bad, nw, nn); bad[0] ^= 0x55; put(NE_SRC_PATCH, bad, nn); free(bad); }
	else if (mode == 5) put(NE_SRC_PATCH, nw, nn / 2);	/* cut in half: an interrupted package install */
	else { unsigned char *bad = malloc(nn); memcpy(bad, nw, nn); bad[nn - 1] ^= 1; put(NE_SRC_PATCH, bad, nn); free(bad); }	/* its last byte */
	look("now");
	ok("   the state is Installed, as 0.98 says (no Update is offered, PS2 games keep starting)", S == NE_INSTALLED);
	if (head_whole)
		ok("   exact all the same: the emulator in flash IS this package's, the record and the patch's head agree (the damage is for an Install to find)", EXA && C32 == CARD32_OK && VID == VID_ST_OK);
	else
	{
		ok("   NOT exact", !EXA);
		ok("   no 32 MB card, no picture size, each with the cannot-tell answer", C32 == CARD32_UNSURE && VID == VID_ST_UNSURE);
	}
	r = ne_prism_install(msg, sizeof msg); printf("     an Install called there: %d: %s\n", r, msg);
	ok("   it changes nothing: flash, record and the kept keys as before", is(NE_FLASH, cur, curn) && rec_is(tn) && is(NE_KEEP_KEYS, k, kn) && is(NE_KEEP_CURVES, cv, cn));
	ok("   and it does not say it installed anything", r != 1 || strstr(msg, "already") != NULL);
	no_open = bad_read = NULL; put(NE_SRC_PATCH, nw, nn);
	look("the file good again");
	ok("   with the file good again: Installed and exact (no one-way door)", S == NE_INSTALLED && EXA && C32 == CARD32_OK && VID == VID_ST_OK);
}

int main(int c, char **v)
{
	int r;

	if (c < 6) return 3;
	old = load(v[1], &on); nw = load(v[2], &nn); st = load(v[3], &sn); k = load(v[4], &kn); cv = load(v[5], &cn);
	if (ne_own_patch_target_hex(old, on, to) || ne_own_patch_target_hex(nw, nn, tn)) { printf("BROKEN: a patch is not good\n"); return 3; }

	ok("before the first look ne_prism_exact() says no", !ne_prism_exact());

	printf("-- C. control: nothing damaged\n");
	ok("   a healthy install on this Prism's patch", fresh(nw, nn, 1) && rec_is(tn));
	look("healthy");
	ok("   Installed, row Remove, exact, 32 MB card OK, picture size OK", S == NE_INSTALLED && ROW == NE_ROW_REMOVE && EXA && C32 == CARD32_OK && VID == VID_ST_OK);
	put(NE_SRC_PATCH, old, on);
	look("another good patch in the package");
	ok("   Update, not exact, both say Update first", S == NE_OLDER && ROW == NE_ROW_UPDATE && !EXA && C32 == CARD32_OLD_NETEMU && VID == VID_ST_OLD_NETEMU);

	damaged("U1", "cannot be opened (it is there)", 1);
	damaged("U2", "opens, and the read fails", 2);
	damaged("M", "is GONE", 3);
	damaged("D1", "has a damaged first byte", 4);
	damaged("D2", "is cut in half", 5);
	damaged("D3", "has ONE bit wrong in its last byte (its head and target are whole)", 6);

	printf("-- D4. an install on the OLD patch, keys kept, the stick out; this Prism's packed patch has ONE bit wrong in its last byte\n      (its head is whole, so the row says Update): the Update must refuse BEFORE the older netemu comes out\n");
	ok("   setup: installed on the old target, keys kept", fresh(old, on, 1) && rec_is(to) && ne_prism_keys_kept());
	{ unsigned char *bad = malloc(nn); memcpy(bad, nw, nn); bad[nn - 1] ^= 1; put(NE_SRC_PATCH, bad, nn); free(bad); }
	del(KEYS); del(CURV);
	look("now");
	ok("   Update is offered, not exact", S == NE_OLDER && ROW == NE_ROW_UPDATE && !EXA);
	r = ne_prism_install(msg, sizeof msg); printf("     Update: %d: %s\n", r, msg);
	ok("   refused", r < 0);
	ok("   the older netemu is still in flash, its record and the kept keys as before", is(NE_FLASH, cur, curn) && rec_is(to) && is(NE_KEEP_KEYS, k, kn) && is(NE_KEEP_CURVES, cv, cn));
	ok("   the refusal does not ask for the key stick (the keys are on the console; the patch is what is wrong)", !strstr(msg, "PRISM_KEYS"));
	look("after the refusal");
	ok("   still Update, PS2 games still start on the older netemu", S == NE_OLDER);

	printf("-- R. the record names another target, or none (0.91 to 0.93 wrote none)\n");
	ok("   setup", fresh(nw, nn, 1) && rec_is(tn));
	rec_target("0000000000000000000000000000000000000000");
	look("another target");
	ok("   Update, not exact", S == NE_OLDER && !EXA && C32 == CARD32_OLD_NETEMU && VID == VID_ST_OLD_NETEMU);
	ok("   setup", fresh(nw, nn, 1) && rec_is(tn));
	rec_target(NULL);
	look("no target line");
	ok("   Update, not exact", S == NE_OLDER && !EXA && C32 == CARD32_OLD_NETEMU && VID == VID_ST_OLD_NETEMU);

	printf("-- X. a HEALTHY exact install; then the firmware is installed again: the STOCK file is back in flash, the record\n      and the kept keys are still on the hard disk, the stick is out\n");
	ok("   setup", fresh(nw, nn, 1) && rec_is(tn) && ne_prism_exact());
	put(NE_FLASH, st, sn); del(KEYS); del(CURV);
	look("after the firmware");
	ok("   the stock file: Install offered, NOT exact, both say Install first", S == NE_STOCK && ROW == NE_ROW_INSTALL && !EXA && C32 == CARD32_NO_NETEMU && VID == VID_ST_NO_NETEMU);
	r = ne_prism_install(msg, sizeof msg); printf("     Install without the stick: %d: %s\n", r, msg);
	look("after that Install");
	ok("   the kept keys do the Install: Installed and exact again", r == 1 && S == NE_INSTALLED && EXA && rec_is(tn));

	printf("-- Y. a HEALTHY exact install; then a file nobody knows is in flash (record still there)\n");
	ok("   setup", fresh(nw, nn, 1) && ne_prism_exact());
	put(NE_FLASH, "not a netemu at all", 19);
	look("unknown file");
	ok("   not Installed, NOT exact, nothing offered", S != NE_INSTALLED && S != NE_OLDER && !EXA && C32 != CARD32_OK && VID != VID_ST_OK);

	printf("-- Z. the record is gone after an exact look\n");
	ok("   setup", fresh(nw, nn, 1) && ne_prism_exact());
	del(NE_OWN_RECORD);
	look("no record");
	ok("   NOT exact, nothing offered", !EXA && C32 != CARD32_OK && VID != VID_ST_OK);

	if (c > 6)
	{
		u64 ln; unsigned char *l = load(v[6], &ln);
		char rec[400];
		int i;

		printf("-- P. the ne19 SELF of the NE_SHIP test packages in flash (the BUILD's own pin), NO record, this Prism's patch packed\n");
		for (i = 0; i < NF; i++) { free(mf[i].d); memset(&mf[i], 0, sizeof mf[i]); }
		memset(fds, 0, sizeof fds); blind = 0;
		put(NE_FLASH, l, ln); put(NE_SRC_PATCH, nw, nn); put(KEYS, k, kn); put(CURV, cv, cn);
		look("ne19, no record");
		ok("   NOT exact: no 32 MB card, no picture size (test 1's point 3)", !EXA && C32 != CARD32_OK && VID != VID_ST_OK);

		printf("-- Q. the same flash file, and a record that READS and does not PARSE (its stock line is damaged), whose target\n      line names this Prism's patch: the pins then come from the build, not from the record\n");
		snprintf(rec, sizeof rec, "stock=THIS-LINE-IS-DAMAGED\ncurrent=THIS-ONE-TOO\ntarget=%s\n", tn);
		put(NE_OWN_RECORD, rec, strlen(rec));
		look("ne19, a record that gave no pins");
		ok("   NOT exact", !EXA && C32 != CARD32_OK && VID != VID_ST_OK);

		printf("-- F. a GOOD record from an install of this Prism's patch, and the ne19 SELF in flash. Then the record's first read\n      of a look fails once (pins_refresh takes the BUILD's pins) and its second read, own_exact's, works\n");
		ok("   setup", fresh(nw, nn, 1) && rec_is(tn));
		put(NE_FLASH, l, ln);
		look("ne19 in flash, the record reads every time");
		ok("   judged by the record's pins the ne19 file is not this install: not exact", !EXA && C32 != CARD32_OK && VID != VID_ST_OK);
		flaky = NE_OWN_RECORD; flaky_n = 1;
		look("the record's first read fails once");
		ok("   NOT exact: the pins that judged the flash file were the build's, not the record's", !EXA && C32 != CARD32_OK && VID != VID_ST_OK);
		flaky = NULL;

		printf("-- G. (test 4's second guard) the ne19 SELF in flash and TWO records. Record A names that ne19 file as its current\n      pin and an OLD target; record B is the true record of an install of this Prism's patch. A alone, then: the\n      first read of a look gives A (the flash file is Installed by A's pins), every later read gives B\n");
		ok("   setup", fresh(nw, nn, 1) && rec_is(tn));
		{
			static unsigned char B[400];
			char A[400], hex[65], *p;
			unsigned char h[32];
			sha256_t sh;
			int ri = find(NE_OWN_RECORD);
			u64 bn = mf[ri].n;

			if (bn >= sizeof A) { printf("BROKEN: the record is %d bytes\n", (int)bn); exit(3); }
			memcpy(B, mf[ri].d, bn);
			memcpy(A, mf[ri].d, bn); A[bn] = 0;
			sha256_init(&sh); sha256_add(&sh, l, ln); sha256_end(&sh, h); sha256_hex(h, hex);
			p = strstr(A, "current=");
			if (!p || strlen(p) < 8 + 64) { printf("BROKEN: the record has no current line\n"); exit(3); }
			memcpy(p + 8, hex, 64);
			put(NE_FLASH, l, ln);
			put(NE_OWN_RECORD, A, strlen(A));
			rec_target(to);
			look("record A alone");
			ok("   A alone: Installed by its pin, its target is an older one: Update, not exact", S == NE_OLDER && !EXA && C32 != CARD32_OK && VID != VID_ST_OK);
			swap_d = B; swap_n = bn; swap_after = 1; swap_path = NE_OWN_RECORD;
			look("the first read gives A, the later ones B");
			ok("   the swap happened (the record on the disk is B now)", swap_path == NULL && rec_is(tn));
			ok("   NOT exact: the record that names this Prism's target is not the one whose pin judged the flash file", !EXA && C32 != CARD32_OK && VID != VID_ST_OK);
		}
		free(l);
	}
	printf("ne_exact_test: %d checks, %d FAILED\n", checks, fails);
	return fails ? 1 : 0;
}
