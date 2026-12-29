/* The launch-file I/O-discipline core (src/cht_launch.c), on the PC, with planted faults. Run by cht_launch_test.sh.
 * arg1: a writable work dir. Exit code = failures. Never blocks, never a console call. */
#include "cht_launch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

static int checks, fails;
static void ok(const char *w, int g) { checks++; if (!g) { fails++; printf("FAIL %s\n", w); } else printf("PASS %s\n", w); }

static char WD[300];
static char P[320];	/* the launch path under the work dir */

/* ---- ops: good ones use the real filesystem; the fault stubs force a failure ----
 * remove() returns nonzero when the file is absent; the contract wants "gone or never there" = 0. */
static int u_good(const char *p) { errno = 0; if (remove(p) == 0) return 0; return (errno == ENOENT) ? 0 : 1; }
static int r_good(const char *from, const char *to) { remove(to); return rename(from, to) == 0 ? 0 : 1; }

static int u_fail(const char *p) { (void)p; return 1; }			/* pretend the remove failed */
static int r_fail(const char *from, const char *to) { (void)from; (void)to; return 1; } /* pretend the rename failed */

/* a "written" hook that corrupts the tmp between write and read-back */
static void w_trunc(const char *tmp) { FILE *f = fopen(tmp, "wb"); if (f) { fputc('X', f); fclose(f); } }

/* helpers */
static int exists(const char *p) { FILE *f = fopen(p, "rb"); if (f) { fclose(f); return 1; } return 0; }
static int read_all(const char *p, char *buf, int cap) { FILE *f = fopen(p, "rb"); int n; if (!f) return -1; n = (int)fread(buf, 1, (size_t)cap, f); fclose(f); return n; }
static void put(const char *p, const char *s) { FILE *f = fopen(p, "wb"); if (f) { fputs(s, f); fclose(f); } }

int main(int argc, char **argv)
{
	cl_ops good = { u_good, r_good, NULL };
	cl_ops good_trunc = { u_good, r_good, w_trunc };
	cl_ops urm = { u_fail, r_good, NULL };
	cl_ops rnm = { u_good, r_fail, NULL };
	cl_rec rec;
	char buf[512];
	const char *body = "/ID SLUS_212.43\nmaster\n00100000 00000001\n";
	int blen = (int)strlen(body), r, n;
	char tmp[340];

	if (argc < 2) { printf("BROKEN need a work dir\n"); return 99; }
	snprintf(WD, sizeof WD, "%s", argv[1]);
	snprintf(P, sizeof P, "%s/prism_cheats.cht", WD);
	snprintf(tmp, sizeof tmp, "%s.new", P);

	/* 1. fresh write, no old file */
	remove(P); remove(tmp);
	rec.wrote = 7; rec.size = 7; rec.hash = 7;
	r = cht_launch_place(&good, P, body, blen, &rec);
	ok("fresh write returns 1", r == 1);
	n = read_all(P, buf, sizeof buf);
	ok("file holds exactly the body", n == blen && memcmp(buf, body, (size_t)blen) == 0);
	ok("rec marks wrote", rec.wrote == 1 && rec.size == blen);
	ok("rec hash matches cl_hash", rec.hash == cl_hash(body, blen));
	ok("no .new left behind", !exists(tmp));

	/* 2. replace an existing file */
	put(P, "stale old cheats that must not survive");
	r = cht_launch_place(&good, P, body, blen, &rec);
	ok("replace returns 1", r == 1);
	n = read_all(P, buf, sizeof buf);
	ok("old content fully replaced", n == blen && memcmp(buf, body, (size_t)blen) == 0);

	/* 3. nothing picked, old file present -> removed, returns 0 */
	put(P, "stale");
	rec.wrote = 9;
	r = cht_launch_place(&good, P, "", 0, &rec);
	ok("len 0 returns 0", r == 0);
	ok("len 0 removed the old file", !exists(P));
	ok("len 0 clears rec", rec.wrote == 0 && rec.size == 0 && rec.hash == 0);

	/* 4. nothing picked, no file -> returns 0 */
	remove(P);
	r = cht_launch_place(&good, P, "", 0, NULL);
	ok("len 0 with no file returns 0", r == 0);

	/* 5. old file cannot be removed, body wanted -> CL_E_RM, nothing written */
	put(P, "locked");
	r = cht_launch_place(&urm, P, body, blen, &rec);
	ok("unlink-fail + body = CL_E_RM", r == CL_E_RM);
	ok("CL_E_RM wrote no .new", !exists(tmp));
	ok("CL_E_RM clears rec", rec.wrote == 0);
	remove(P);

	/* 6. old file cannot be removed, nothing picked -> CL_E_RM (stale must not be left to apply) */
	r = cht_launch_place(&urm, P, "", 0, NULL);
	ok("unlink-fail + len 0 = CL_E_RM", r == CL_E_RM);

	/* 7. read-back mismatch (written hook corrupts tmp) -> CL_E_BACK, and OLD already gone so nothing stale applies */
	remove(P); remove(tmp);
	r = cht_launch_place(&good_trunc, P, body, blen, &rec);
	ok("corrupted read-back = CL_E_BACK", r == CL_E_BACK);
	ok("CL_E_BACK leaves no live file", !exists(P));
	ok("CL_E_BACK cleans the .new", !exists(tmp));
	ok("CL_E_BACK clears rec", rec.wrote == 0);

	/* 8. rename fails -> CL_E_RENAME, tmp cleaned, no live file */
	remove(P); remove(tmp);
	r = cht_launch_place(&rnm, P, body, blen, &rec);
	ok("rename-fail = CL_E_RENAME", r == CL_E_RENAME);
	ok("CL_E_RENAME cleans the .new", !exists(tmp));
	ok("CL_E_RENAME leaves no live file", !exists(P));

	/* 9. body over CL_MAX -> CL_E_SIZE (old already removed) */
	{
		int big = CL_MAX + 1;
		char *b = malloc((size_t)big);
		memset(b, 'x', (size_t)big);
		put(P, "stale");
		r = cht_launch_place(&good, P, b, big, &rec);
		ok("oversize body = CL_E_SIZE", r == CL_E_SIZE);
		ok("oversize still removed the old file", !exists(P));
		free(b);
	}

	/* 10. hash is FNV-1a 32 of the body */
	{
		unsigned h = 2166136261u; int i;
		for (i = 0; i < blen; i++) { h ^= (unsigned char)body[i]; h *= 16777619u; }
		ok("cl_hash is FNV-1a 32", cl_hash(body, blen) == h);
	}

	printf("\n%d checks, %d failed\n", checks, fails);
	return fails;
}
