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
#include "ne_keep.h"
#include "card32.h"	/* the 32 MB card rule (built here with PRISM_NE_CARD32, as 0.99 is) */
#include "vidset_core.h"	/* the picture size rule */

static int checks, fails;
static void ok(const char *what, int good) { checks++; if (!good) fails++; printf("%s %s\n", good ? "PASS" : "FAIL", what); }

#define NF 32
static struct { char path[200]; unsigned char *d; u64 n; int used; } mf[NF];
static struct { int f; u64 pos; int wr; } fds[16];
static int blind, fail_flash_write;	/* 1 = a write under /dev_blind fails */
static const char *no_read, *bad_read;	/* a file that is there and cannot be opened / opens and cannot be read */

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
	if (!w && no_read && !strcmp(path, no_read)) return -1;
	if (w) f = put(path, "", 0);
	if (f < 0) return -1;
	for (i = 3; i < 16 && fds[i].f; i++) ;
	fds[i].f = f + 1; fds[i].pos = 0; fds[i].wr = w && fail_flash_write && !strncmp(path, "/dev_blind", 10); *fd = i; return 0;
}
s32 sysFsRead(s32 fd, void *p, u64 len, u64 *nr)
{
	int f = fds[fd].f - 1; u64 n = mf[f].n - fds[fd].pos; if (n > len) n = len;
	if (bad_read && !strcmp(mf[f].path, bad_read)) { *nr = 0; return -1; }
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
/* what 0.99 offers on a console without PS2 hardware, from the two answers of ONE look at the flash: the 32 MB card
 * rule and the picture size rule. Both are OK only on exactly this package's emulator */
static int c32(void) { const int k = ne_prism_state(); return card32_state(1, 0, k, ne_prism_exact()); }
static int vid(void) { const int k = ne_prism_state(); return vid_rule(1, 1, 0, k == NE_INSTALLED, k == NE_OLDER, ne_prism_exact()); }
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

	ok("stock console: Install offered", ne_prism_state() == NE_STOCK && ne_row(1, NE_STOCK, 1, 0) == NE_ROW_INSTALL);
	ok("a stock console is not exact", !ne_prism_exact());
	ok("a stock console: a 32 MB card and the picture size need the Install", c32() == CARD32_NO_NETEMU && vid() == VID_ST_NO_NETEMU);
	/* the box says yes (the default) and the write to flash fails: the keys did not work, so none is kept */
	fail_flash_write = 1; r = ne_prism_install(msg, sizeof msg); fail_flash_write = 0; printf("     %d: %s\n", r, msg);
	ok("a first Install that fails at the flash write: refused, stock file still there, NO key kept", r < 0 && is(NE_FLASH, st, sn)
	   && find(NE_KEEP_KEYS) < 0 && find(NE_KEEP_CURVES) < 0 && ne_prism_state() == NE_STOCK && !ne_prism_exact());
	/* 0.99 (ne_keep.h): the keys may be kept on the console. This Install is the 0.98 one: nothing kept (the box said no) */
	ne_prism_keep_set(0);
	r = ne_prism_install(msg, sizeof msg); printf("     %d: %s\n", r, msg);
	ok("Install with the old patch, on its target", r == 1 && rec_is(to) && ne_prism_state() == NE_INSTALLED && !blind);
	ok("the box said no: no key is kept on the console", find(NE_KEEP_KEYS) < 0 && find(NE_KEEP_CURVES) < 0 && !ne_prism_keys_kept());
	ok("installed from the package's own patch: exact", ne_prism_exact());
	ok("there a 32 MB card and the picture size are offered", c32() == CARD32_OK && vid() == VID_ST_OK);

	put(NE_SRC_PATCH, nw, nn);	/* the Prism update was installed */
	ok("new Prism: Update offered", ne_prism_state() == NE_OLDER && ne_row(1, NE_OLDER, 1, 0) == NE_ROW_UPDATE);
	i = find(NE_FLASH); fn = mf[i].n; was = malloc(fn); memcpy(was, mf[i].d, fn);
	del(KEYS); r = ne_prism_install(msg, sizeof msg); printf("     %d: %s\n", r, msg);
	ok("no key stick: refused, flash and record as before, Update still offered", r < 0 && is(NE_FLASH, was, fn) && rec_is(to) && ne_prism_state() == NE_OLDER);
	put(KEYS, k, kn); fail_flash_write = 1; r = ne_prism_install(msg, sizeof msg); fail_flash_write = 0;
	ok("flash write fails: refused, the old netemu still there, Update still offered", r < 0 && is(NE_FLASH, was, fn) && ne_prism_state() == NE_OLDER);
	ok("a refused Update keeps no key", find(NE_KEEP_KEYS) < 0 && find(NE_KEEP_CURVES) < 0);
	{
		/* 0.99: ne_prism_exact (ne_prism.h). The state is what 0.98 says in every one of these cases; what only THIS
		 * package's emulator can do (a 32 MB card, the picture size) asks the exact question, and gets no whenever
		 * the answer cannot be had. NOTHING here may change flash or the record */
		unsigned char *bad = malloc(nn);

		ok("an older Prism's netemu (Update offered): not exact", ne_prism_state() == NE_OLDER && !ne_prism_exact());
		ok("an older Prism's netemu: both say Update first", c32() == CARD32_OLD_NETEMU && vid() == VID_ST_OLD_NETEMU);
		put(NE_SRC_PATCH, old, on);
		ok("the package's patch is the installed one: Installed AND exact", ne_prism_state() == NE_INSTALLED && ne_prism_exact());
		memcpy(bad, old, on < nn ? on : nn); bad[0] ^= 0x55; put(NE_SRC_PATCH, bad, on < nn ? on : nn);
		ok("a damaged packed patch: Installed as up to 0.98, NOT exact", ne_prism_state() == NE_INSTALLED && !ne_prism_exact());
		ok("a damaged packed patch: no 32 MB card, no picture size (cannot tell)", c32() == CARD32_UNSURE && vid() == VID_ST_UNSURE);
		r = ne_prism_install(msg, sizeof msg); printf("     %d: %s\n", r, msg);
		ok("an Install there changes nothing", is(NE_FLASH, was, fn) && rec_is(to));
		put(NE_SRC_PATCH, bad, 0);
		ok("an empty packed patch: Installed, NOT exact", ne_prism_state() == NE_INSTALLED && !ne_prism_exact());
		ok("an empty packed patch: cannot tell", c32() == CARD32_UNSURE && vid() == VID_ST_UNSURE);
		put(NE_SRC_PATCH, old, on); no_read = NE_SRC_PATCH;
		ok("a packed patch that is there and cannot be opened: Installed, NOT exact", ne_prism_state() == NE_INSTALLED && !ne_prism_exact());
		ok("a packed patch that cannot be opened: cannot tell", c32() == CARD32_UNSURE && vid() == VID_ST_UNSURE);
		r = ne_prism_install(msg, sizeof msg); printf("     %d: %s\n", r, msg);
		ok("an Install there changes nothing: the working netemu stays in flash, the record stays", is(NE_FLASH, was, fn) && rec_is(to));
		no_read = NULL; bad_read = NE_SRC_PATCH;
		ok("a packed patch that opens and whose read fails: Installed, NOT exact", ne_prism_state() == NE_INSTALLED && !ne_prism_exact());
		ok("a packed patch whose read fails: cannot tell", c32() == CARD32_UNSURE && vid() == VID_ST_UNSURE);
		r = ne_prism_install(msg, sizeof msg); printf("     %d: %s\n", r, msg);
		ok("an Install there changes nothing either", is(NE_FLASH, was, fn) && rec_is(to));
		bad_read = NULL; no_read = NE_OWN_RECORD;
		ne_prism_state();
		ok("the record cannot be opened: never exact", !ne_prism_exact());
		ok("the record cannot be opened: never a 32 MB card, never the picture size", c32() != CARD32_OK && vid() != VID_ST_OK);
		no_read = NULL;
		del(NE_SRC_PATCH);
		ok("NO packed patch at all: Installed as up to 0.98, NOT exact", ne_prism_state() == NE_INSTALLED && !ne_prism_exact());
		ok("NO packed patch at all: cannot tell", c32() == CARD32_UNSURE && vid() == VID_ST_UNSURE);
		put(NE_SRC_PATCH, old, on);
		{
			/* the record gone and the flash file one the BUILD's own pin names (an NE_SHIP test package's emulator):
			 * whatever the state says then, it is not exact */
			int ri = find(NE_OWN_RECORD); u64 rn = mf[ri].n; unsigned char *rc = malloc(rn);

			memcpy(rc, mf[ri].d, rn); del(NE_OWN_RECORD);
			ne_prism_state();
			ok("no record: never exact", !ne_prism_exact());
			ok("no record: never a 32 MB card, never the picture size", c32() != CARD32_OK && vid() != VID_ST_OK);
			put(NE_OWN_RECORD, rc, rn); free(rc);
		}
		ok("everything back: Installed and exact again (no one-way door)", ne_prism_state() == NE_INSTALLED && ne_prism_exact() && is(NE_FLASH, was, fn) && rec_is(to));
		put(NE_SRC_PATCH, nw, nn);
		ok("and with the new patch in the package: Update offered, not exact", ne_prism_state() == NE_OLDER && !ne_prism_exact());
		free(bad);
	}
	r = ne_prism_install(msg, sizeof msg); printf("     %d: %s\n", r, msg);
	ok("Update done: installed, on the NEW target", r == 1 && rec_is(tn) && ne_prism_state() == NE_INSTALLED && !is(NE_FLASH, was, fn) && !blind);
	ok("and exact", ne_prism_exact());
	ok("after the Update a 32 MB card and the picture size are offered", c32() == CARD32_OK && vid() == VID_ST_OK);
	ok("this Update kept the keys on the console, the same bytes as the stick's", is(NE_KEEP_KEYS, k, kn) && is(NE_KEEP_CURVES, cv, cn) && ne_prism_keys_kept());
	{
		/* the next Prism update, with no stick in the console: the kept keys do it. Stand-in: the flash goes back to the
		 * OLD patch's state by a Remove and an Install from the old patch, the stick is pulled, then the Update */
		ne_prism_keep_set(1);
		put(NE_SRC_PATCH, old, on);
		ok("an older patch in the package again: Update offered", ne_prism_state() == NE_OLDER);
		del(KEYS); del(CURV);
		r = ne_prism_install(msg, sizeof msg); printf("     %d: %s\n", r, msg);
		ok("Update WITHOUT the stick, from the kept keys: on the old target", r == 1 && rec_is(to) && ne_prism_state() == NE_INSTALLED);
		put(NE_SRC_PATCH, nw, nn);
		r = ne_prism_install(msg, sizeof msg); printf("     %d: %s\n", r, msg);
		ok("and again without the stick: on the NEW target, keys still kept", r == 1 && rec_is(tn) && ne_prism_state() == NE_INSTALLED && is(NE_KEEP_KEYS, k, kn) && is(NE_KEEP_CURVES, cv, cn));
		put(KEYS, k, kn); put(CURV, cv, cn);
	}
	ok("no Update offered after it", ne_row(1, ne_prism_state(), 1, 0) == NE_ROW_REMOVE);
	ok("the kept original is the stock file", is(NE_BACKUP, st, sn));
	ok("nothing left half done in flash", find(NE_FLASH_OLD) < 0 && find(NE_FLASH_NEW) < 0);
	r = ne_prism_remove(msg, sizeof msg); printf("     %d: %s\n", r, msg);
	ok("Remove puts the stock file back", r == 1 && is(NE_FLASH, st, sn) && ne_prism_state() == NE_STOCK);
	ok("the stock file is not exact", !ne_prism_exact());
	ok("after Remove neither is offered", c32() == CARD32_NO_NETEMU && vid() == VID_ST_NO_NETEMU);
	ok("Remove deletes the kept keys", find(NE_KEEP_KEYS) < 0 && find(NE_KEEP_CURVES) < 0 && !ne_prism_keys_kept());
	printf("ne_update: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
