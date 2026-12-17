/* 0.96: Prism's own Install / Update / Remove of the PS2 netemu, whole, on the PC: src/ne_prism.c + ne_install.c + ne_own.c on a
 * writable stand-in disk, with the real stock file and two real patches. A console on the OLD patch must be offered Update by a
 * Prism that carries the NEW one, and the Update must end on the NEW target.
 * args: old.nepatch new.nepatch stock.self keys ldr_curves [old target, 8 hex] [new target, 8 hex]. Keys are read, never printed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <lv2/sysfs.h>
#include "ne_gate.h"
#include "ne_install.h"
#include "ne_prism.h"
#include "ne_own.h"

static int checks, fails;
static void ok(const char *what, int good) { checks++; if (!good) fails++; printf("%s %s\n", good ? "PASS" : "FAIL", what); }

#define NF 32
static struct { char path[200]; unsigned char *d; u64 n; int used; } mf[NF];
static struct { int f; u64 pos; int wr; } fds[16];
static int blind, fail_flash_write;	/* 1 = a write under /dev_blind fails */

static const char *real(const char *p, char *b)	/* /dev_blind = the same partition as /dev_flash */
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
	if (w && (closed(path) || !strncmp(path, "/dev_flash", 10))) return -1;	/* dev_flash is read-only */
	if (w) f = put(path, "", 0);
	if (f < 0) return -1;
	for (i = 3; i < 16 && fds[i].f; i++) ;
	fds[i].f = f + 1; fds[i].pos = 0; fds[i].wr = w && fail_flash_write && !strncmp(path, "/dev_blind", 10); *fd = i; return 0;
}
s32 sysFsRead(s32 fd, void *p, u64 len, u64 *nr)
{
	int f = fds[fd].f - 1; u64 n = mf[f].n - fds[fd].pos; if (n > len) n = len;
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
long noship_syscall(int n, unsigned long a, unsigned long b)	/* 812 = rename */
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
static int rec_is(const char *want)	/* the record names this target */
{
	int i = find(NE_OWN_RECORD); char t[41];
	return i >= 0 && !ne_own_record_target((const char *)mf[i].d, mf[i].n, t) && !strcmp(t, want);
}
#define KEYS "/dev_usb000/PRISM_KEYS/keys"
#define CURV "/dev_usb000/PRISM_KEYS/ldr_curves"

int main(int c, char **v)
{
	u64 on, nn, sn, kn, cn, fn; unsigned char *old, *nw, *st, *k, *cv, *was; char msg[300], to[41], tn[41]; int r, i;

	if (c < 6) return 3;
	old = load(v[1], &on); nw = load(v[2], &nn); st = load(v[3], &sn); k = load(v[4], &kn); cv = load(v[5], &cn);
	ok("both patches are good", !ne_own_patch_target_hex(old, on, to) && !ne_own_patch_target_hex(nw, nn, tn));
	printf("     old target %s\n     new target %s\n", to, tn);
	ok("the two targets differ (or Update is never offered)", strcmp(to, tn));
	if (c > 6) ok("old target as named", !strncmp(to, v[6], 8));
	if (c > 7) ok("new target as named", !strncmp(tn, v[7], 8));
	put(NE_FLASH, st, sn); put(NE_SRC_PATCH, old, on); put(KEYS, k, kn); put(CURV, cv, cn);
	put(NE_SRC_CHT, "cht", 3); put(NE_SRC_CARRIER, "iso", 3);

	ok("stock console: Install offered", ne_prism_state() == NE_STOCK && ne_row(1, NE_STOCK, 1) == NE_ROW_INSTALL);
	r = ne_prism_install(msg, sizeof msg); printf("     %d: %s\n", r, msg);
	ok("Install with the old patch, on its target", r == 1 && rec_is(to) && ne_prism_state() == NE_INSTALLED && !blind);

	put(NE_SRC_PATCH, nw, nn);	/* the Prism update was installed */
	ok("new Prism: Update offered", ne_prism_state() == NE_OLDER && ne_row(1, NE_OLDER, 1) == NE_ROW_UPDATE);
	i = find(NE_FLASH); fn = mf[i].n; was = malloc(fn); memcpy(was, mf[i].d, fn);
	del(KEYS); r = ne_prism_install(msg, sizeof msg); printf("     %d: %s\n", r, msg);
	ok("no key stick: refused, flash and record as before, Update still offered", r < 0 && is(NE_FLASH, was, fn) && rec_is(to) && ne_prism_state() == NE_OLDER);
	put(KEYS, k, kn); fail_flash_write = 1; r = ne_prism_install(msg, sizeof msg); fail_flash_write = 0;
	ok("flash write fails: refused, the old netemu still there, Update still offered", r < 0 && is(NE_FLASH, was, fn) && ne_prism_state() == NE_OLDER);
	r = ne_prism_install(msg, sizeof msg); printf("     %d: %s\n", r, msg);
	ok("Update done: installed, on the NEW target", r == 1 && rec_is(tn) && ne_prism_state() == NE_INSTALLED && !is(NE_FLASH, was, fn) && !blind);
	ok("no Update offered after it", ne_row(1, ne_prism_state(), 1) == NE_ROW_REMOVE);
	ok("the kept original is the stock file", is(NE_BACKUP, st, sn));
	ok("nothing left half done in flash", find(NE_FLASH_OLD) < 0 && find(NE_FLASH_NEW) < 0);
	r = ne_prism_remove(msg, sizeof msg); printf("     %d: %s\n", r, msg);
	ok("Remove puts the stock file back", r == 1 && is(NE_FLASH, st, sn) && ne_prism_state() == NE_STOCK);
	printf("ne_update: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
