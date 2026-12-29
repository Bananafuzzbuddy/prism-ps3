/* The next update (Bananafuzzbuddy 12-24): src/ne_keep.c on the PC, against a stand-in disk whose every step can fail or stop.
 * Run by host/ne_keep_test.sh.
 *
 * The stand-in: files by path; every op (read, write, rename, unlink, mkdir) is numbered; a run can make op k FAIL
 * (an error return), write SHORT (op k says "written" but keeps one byte less), write WRONG (the right length, one byte
 * changed), LIE (op k says "done" and did nothing), or STOP before op k (the power goes: nothing after it happens).
 * What must hold after every fault:
 *   K1  ne_keep_store says 0 only when the kept pair is exactly the keys given;
 *   K2  when both kept files are there, they are ONE pair: the old one or the new one, never one file of each;
 *   K3  a file with key bytes is never deleted before its bytes were overwritten with zeros (when the disk works);
 *   K4  a stick in a port wins over the kept copy; half a pair, anywhere, is no pair;
 *   K5  nothing is kept unless the Install worked AND the player left "keep" on; "keep" off deletes the kept copy. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include "ne_keep.h"

static int checks, fails;
static int no_stops;	/* NE_KEEP_NOSTOP=1: without the "power goes" runs (they jump out of a call and so leak by design), for the leak check */

static void ok(const char *what, int good, const char *detail)
{
	checks++;
	if (!good)
	{
		fails++;
		printf("FAIL %s: %s\n", what, detail);
	}
}

/* ------------------------------------------------------------------ the stand-in disk */
#define NF	24
typedef struct { char key[160]; unsigned char *d; unsigned long long n; int used; } mf_t;
static mf_t mf[NF];
static int opn, fail_at, fail_from, short_at, wrong_at, lie_at, stop_at, unlinked_nonzero, nlog, noread_stick;
static char dirs[4][160];
static jmp_buf stop_jb;

static mf_t *find(const char *k)
{
	int i;

	for (i = 0; i < NF; i++)
		if (mf[i].used && !strcmp(mf[i].key, k))
			return &mf[i];
	return NULL;
}

static void put(const char *k, const unsigned char *d, unsigned long long n)
{
	mf_t *f = find(k);
	int i;

	for (i = 0; i < NF && !f; i++)
		if (!mf[i].used)
			f = &mf[i];
	free(f->d);
	snprintf(f->key, sizeof f->key, "%s", k);
	f->d = malloc(n ? n : 1);
	memcpy(f->d, d, n);
	f->n = n;
	f->used = 1;
}

static void del(const char *k)
{
	mf_t *f = find(k);

	if (f)
	{
		free(f->d);
		memset(f, 0, sizeof *f);
	}
}

static void reset(void)
{
	int i;

	for (i = 0; i < NF; i++)
	{
		free(mf[i].d);
		memset(&mf[i], 0, sizeof mf[i]);
	}
	memset(dirs, 0, sizeof dirs);
	opn = fail_at = fail_from = short_at = wrong_at = lie_at = stop_at = unlinked_nonzero = nlog = noread_stick = 0;
}

static int step(void)	/* 1 = this op fails, 2 = it says "done" and does nothing */
{
	opn++;
	if (stop_at && opn == stop_at)
		longjmp(stop_jb, 1);
	if (lie_at && opn == lie_at)
		return 2;
	return (fail_at && opn == fail_at) || (fail_from && opn >= fail_from);
}

static int t_read(const char *p, unsigned char **d, unsigned long long *n)
{
	mf_t *f = find(p);

	*d = NULL;
	if (step() || !f || (noread_stick && !strncmp(p, "/dev_usb", 8)))
		return -1;
	*d = malloc(f->n ? f->n : 1);
	memcpy(*d, f->d, f->n);
	*n = f->n;
	return 0;
}

static int t_write(const char *p, const unsigned char *d, unsigned long long n)
{
	int bad = step();

	if (!strncmp(p, NE_KEEP_DIR "/", strlen(NE_KEEP_DIR) + 1) && strcmp(dirs[1], NE_KEEP_DIR))
		return -1;	/* no folder, no file */
	if (bad == 2)
		return 0;
	if (bad)
	{
		put(p, d, n / 2);	/* a failed write leaves a part behind */
		return -1;
	}
	if (wrong_at && opn == wrong_at && n)
	{
		put(p, d, n);
		find(p)->d[n / 2] ^= 0x40;
		return 0;
	}
	if (short_at && opn == short_at && n)
	{
		put(p, d, n - 1);
		return 0;
	}
	put(p, d, n);
	return 0;
}

static int t_rename(const char *a, const char *b)
{
	mf_t *f = find(a);
	int bad = step();

	if (bad == 2)
		return 0;
	if (bad || !f || find(b))
		return -1;
	snprintf(f->key, sizeof f->key, "%s", b);
	return 0;
}

static int t_unlink(const char *p)
{
	mf_t *f = find(p);
	unsigned long long i;
	int bad = step();

	if (bad == 2)
		return 0;
	if (bad || !f)
		return -1;
	for (i = 0; i < f->n; i++)
		if (f->d[i])
		{
			unlinked_nonzero++;
			break;
		}
	del(p);
	return 0;
}

static int t_exists(const char *p)
{
	return find(p) != NULL || !strcmp(dirs[0], p) || !strcmp(dirs[1], p);
}

static int t_mkdir(const char *p)
{
	int bad = step();

	if (bad == 2)
		return 0;
	if (bad)
		return -1;
	if (!strcmp(p, NE_BACKUP_DIR))
		snprintf(dirs[0], sizeof dirs[0], "%s", p);
	else if (!strcmp(p, NE_KEEP_DIR) && dirs[0][0])
		snprintf(dirs[1], sizeof dirs[1], "%s", p);
	else
		return -1;
	return 0;
}

static int t_blind(int on)
{
	(void)on;
	return -1;	/* the keys never need the flash open */
}

static void t_log(const char *line)
{
	(void)line;
	nlog++;
}

static const ne_ops_t ops = { NULL, t_read, t_write, t_rename, t_unlink, t_exists, t_mkdir, t_blind, t_log };

/* ------------------------------------------------------------------ helpers */
static const unsigned char OLD_K[] = "[lv2ldr] old keys text, 1", OLD_C[] = "old curves\1\2\3";
static const unsigned char NEW_K[] = "[lv2ldr] NEW keys text, 22 and longer", NEW_C[] = "new curves \4\5\6\7";
#define STICK_K	"/dev_usb000/PRISM_KEYS/keys"
#define STICK_C	"/dev_usb000/PRISM_KEYS/ldr_curves"

#define PRE_OPS	7

static void keys_of(ne_keys_t *K, const unsigned char *k, size_t kn, const unsigned char *c, size_t cn, int from)
{
	memset(K, 0, sizeof *K);
	K->k = malloc(kn);
	memcpy(K->k, k, kn);
	K->kn = kn;
	K->c = malloc(cn);
	memcpy(K->c, c, cn);
	K->cn = cn;
	K->from = from;
}

static void kept_old(void)
{
	snprintf(dirs[0], sizeof dirs[0], "%s", NE_BACKUP_DIR);
	snprintf(dirs[1], sizeof dirs[1], "%s", NE_KEEP_DIR);
	put(NE_KEEP_KEYS, OLD_K, sizeof OLD_K);
	put(NE_KEEP_CURVES, OLD_C, sizeof OLD_C);
}

static int is(const char *path, const unsigned char *d, size_t n)
{
	mf_t *f = find(path);

	return f && f->n == n && !memcmp(f->d, d, n);
}

/* 0 = not kept (not both files), 1 = the old pair, 2 = the new pair, -1 = both files there but NOT one pair */
static int kept_state(void)
{
	if (!find(NE_KEEP_KEYS) || !find(NE_KEEP_CURVES))
		return 0;
	if (is(NE_KEEP_KEYS, OLD_K, sizeof OLD_K) && is(NE_KEEP_CURVES, OLD_C, sizeof OLD_C))
		return 1;
	if (is(NE_KEEP_KEYS, NEW_K, sizeof NEW_K) && is(NE_KEEP_CURVES, NEW_C, sizeof NEW_C))
		return 2;
	return -1;
}

/* ------------------------------------------------------------------ the tests */
static void t_store_clean(void)
{
	ne_keys_t K;
	char d[80];
	int r, ops_first;

	reset();
	keys_of(&K, NEW_K, sizeof NEW_K, NEW_C, sizeof NEW_C, NE_KEYS_STICK);
	r = ne_keep_store(&ops, &K);
	ok("store on an empty disk", r == 0 && kept_state() == 2, "not kept");
	ok("store leaves nothing half-made", !find(NE_KEEP_KEYS ".new") && !find(NE_KEEP_CURVES ".new"), "a .new file stays");
	ok("store makes the folder", !strcmp(dirs[1], NE_KEEP_DIR), "no folder");
	ok("ne_keep_have after a store", ne_keep_have(&ops) == 1, "says not kept");
	ops_first = opn;
	opn = 0;
	r = ne_keep_store(&ops, &K);
	snprintf(d, sizeof d, "%d ops (first store %d)", opn, ops_first);
	ok("the same keys again: nothing is written", r == 0 && opn == 2 && kept_state() == 2, d);

	reset();
	kept_old();
	r = ne_keep_store(&ops, &K);
	ok("store over an older pair", r == 0 && kept_state() == 2, "the kept pair is not the new one");
	ok("the older pair was zeroed before it went", unlinked_nonzero == 0, "a file with key bytes was deleted as it was");
	ne_keys_wipe(&K);
	ok("wipe clears the holder", !K.k && !K.c && !K.kn && !K.cn && K.from == NE_KEYS_NONE, "something stays");
}

static void t_store_refused(void)
{
	ne_keys_t K;
	static unsigned char big[NE_KEEP_MAX + 1];

	reset();
	memset(&K, 0, sizeof K);
	ok("no keys: not stored", ne_keep_store(&ops, &K) == -1 && opn == 0, "stored or touched the disk");
	keys_of(&K, NEW_K, sizeof NEW_K, NEW_C, 0, NE_KEYS_STICK);
	ok("empty curves: not stored", ne_keep_store(&ops, &K) == -1 && opn == 0, "stored or touched the disk");
	ne_keys_wipe(&K);
	memset(big, 'k', sizeof big);
	keys_of(&K, big, sizeof big, NEW_C, sizeof NEW_C, NE_KEYS_STICK);
	ok("a keys file over the limit: not stored", ne_keep_store(&ops, &K) == -1 && opn == 0 && !find(NE_KEEP_KEYS), "stored");
	ne_keys_wipe(&K);
	keys_of(&K, NEW_K, sizeof NEW_K, big, sizeof big, NE_KEYS_STICK);
	ok("a curves file over the limit: not stored", ne_keep_store(&ops, &K) == -1 && opn == 0, "stored");
	ne_keys_wipe(&K);
	keys_of(&K, big, NE_KEEP_MAX, NEW_C, sizeof NEW_C, NE_KEYS_STICK);
	ok("a keys file AT the limit is stored", ne_keep_store(&ops, &K) == 0 && find(NE_KEEP_KEYS) && find(NE_KEEP_KEYS)->n == NE_KEEP_MAX, "refused");
	ne_keys_wipe(&K);
}

/* every op of a store fails / writes short / stops, on an empty disk and over an older pair */
static void t_store_faults(void)
{
	volatile int had, mode, k;
	int total[2] = { 0, 0 };
	ne_keys_t K;
	char w[120], d[120];

	for (had = 0; had < 2; had++)
	{
		reset();
		if (had)
			kept_old();
		keys_of(&K, NEW_K, sizeof NEW_K, NEW_C, sizeof NEW_C, NE_KEYS_STICK);
		ne_keep_store(&ops, &K);
		total[had] = opn;
		ne_keys_wipe(&K);
	}
	for (had = 0; had < 2; had++)
		for (mode = 0; mode < (no_stops ? 4 : 5); mode++)
			for (k = 1; k <= total[had]; k++)
			{
				volatile int r = -9, stopped = 0;
				int st;

				reset();
				if (had)
					kept_old();
				keys_of(&K, NEW_K, sizeof NEW_K, NEW_C, sizeof NEW_C, NE_KEYS_STICK);
				if (mode == 0)
					fail_at = k;
				else if (mode == 1)
					short_at = k;
				else if (mode == 2)
					wrong_at = k;
				else if (mode == 3)
					lie_at = k;
				else
					stop_at = k;
				if (!setjmp(stop_jb))
					r = ne_keep_store(&ops, &K);
				else
					stopped = 1;
				fail_at = short_at = wrong_at = lie_at = stop_at = 0;
				st = kept_state();
				snprintf(w, sizeof w, "%s, op %d %s", had ? "over an older pair" : "empty disk", k,
					 mode == 0 ? "fails" : mode == 1 ? "writes short" : mode == 2 ? "writes a wrong byte" : mode == 3 ? "lies" : "stops");
				snprintf(d, sizeof d, "store said %d, kept state %d", (int)r, st);
				ok(w, st != -1, "K2: both kept files are there but they are not one pair");
				if (!stopped && r == 0)
					ok(w, st == 2, d);	/* K1 */
				if (!stopped && r != 0)
					ok(w, st == 0 || st == 1, d);	/* said "not kept": then it is the old pair or none */
				if (!had)
					ok(w, st == 0 || st == 2, d);
				/* over an older pair, a fault while the NEW files are made and read back (ops 1 to PRE_OPS: the look at
				 * the old keys, two folders, two writes, two read-backs) leaves the older pair as it was */
				if (had && k <= PRE_OPS && (stopped || r != 0))
					ok(w, st == 1, "the older kept pair was lost to a fault before the swap");
				if (!stopped && r != 0)
					ok(w, !find(NE_KEEP_KEYS ".new") && !find(NE_KEEP_CURVES ".new"), "a store that failed left a half-made file");
				/* afterwards, on a working disk: a store works, and a forget leaves nothing */
				opn = 0;
				r = ne_keep_store(&ops, &K);
				ok(w, r == 0 && kept_state() == 2, "a clean store afterwards does not keep the keys");
				ne_keep_forget(&ops);
				ok(w, !find(NE_KEEP_KEYS) && !find(NE_KEEP_CURVES) && !find(NE_KEEP_KEYS ".new") && !find(NE_KEEP_CURVES ".new")
				      && !find(NE_KEEP_KEYS ".old"),
				   "a forget afterwards leaves a file");
				ne_keys_wipe(&K);
			}
	printf("store faults: %d + %d ops, each failing, short, wrong, lying and stopped\n", total[0], total[1]);
}

static void t_forget(void)
{
	int fr;

	reset();
	kept_old();
	put(NE_KEEP_KEYS ".new", NEW_K, sizeof NEW_K);
	put(NE_KEEP_CURVES ".new", NEW_C, sizeof NEW_C);
	put(NE_KEEP_KEYS ".old", OLD_K, sizeof OLD_K);	/* left by a stop in an earlier forget */
	fr = ne_keep_forget(&ops);
	ok("forget says deleted (1) when files were there and none is left", fr == 1, "another answer");
	ok("forget deletes all five", !find(NE_KEEP_KEYS) && !find(NE_KEEP_CURVES) && !find(NE_KEEP_KEYS ".new") && !find(NE_KEEP_CURVES ".new")
	   && !find(NE_KEEP_KEYS ".old"), "a file stays");
	ok("forget zeroes before it deletes (K3)", unlinked_nonzero == 0, "a file with key bytes was deleted as it was");
	ok("ne_keep_have after a forget", ne_keep_have(&ops) == 0, "says kept");
	reset();
	fr = ne_keep_forget(&ops);
	ok("forget with nothing kept touches nothing and says so (0)", opn == 0 && fr == 0, "an op ran, or another answer");
	/* only the half-made files of a stopped keep are there: deleted, and it says so */
	reset();
	put(NE_KEEP_KEYS ".new", NEW_K, sizeof NEW_K);
	put(NE_KEEP_CURVES ".new", NEW_C, sizeof NEW_C);
	fr = ne_keep_forget(&ops);
	ok("forget deletes half-made files that are the only ones", fr == 1 && !find(NE_KEEP_KEYS ".new") && !find(NE_KEEP_CURVES ".new"), "they stay, or another answer");
	/* nothing can be written or deleted: every byte is still there, and forget must NOT say deleted */
	reset();
	kept_old();
	fail_from = 1;
	fr = ne_keep_forget(&ops);
	fail_from = 0;
	ok("forget says -1 when the disk refuses everything", fr == -1 && find(NE_KEEP_CURVES) != NULL, "it says deleted with the files still there");
	reset();
	kept_old();
	del(NE_KEEP_CURVES);
	ok("one file alone is not kept", ne_keep_have(&ops) == 0, "says kept");
	ne_keep_forget(&ops);
	ok("forget deletes a lone file too", !find(NE_KEEP_KEYS), "it stays");
}

/* every op of a forget fails or stops: what is left never counts as a kept pair unless it is the whole old one */
static void t_forget_faults(void)
{
	volatile int mode, k, stale;
	int total;

	reset();
	kept_old();
	ne_keep_forget(&ops);
	total = opn;
	for (stale = 0; stale < 2; stale++)
	for (mode = 0; mode < (no_stops ? 1 : 2); mode++)
		for (k = 1; k <= total + 3 * stale; k++)
		{
			char w[80];
			static const char w0[] = "forget under a fault";
			volatile int fr;
			int st;

			reset();
			kept_old();
			if (stale)
				put(NE_KEEP_KEYS ".old", NEW_K, sizeof NEW_K);	/* left by a stop in an earlier forget or store */
			if (mode)
				stop_at = k;
			else
				fail_at = k;
			fr = 9;
			if (!setjmp(stop_jb))
				fr = ne_keep_forget(&ops);
			fail_at = stop_at = 0;
			st = kept_state();
			if (fr != 9)	/* it came back: its answer must match the disk */
				ok(w0, (fr == -1) == (find(NE_KEEP_KEYS) || find(NE_KEEP_CURVES) || find(NE_KEEP_KEYS ".old")
				   || find(NE_KEEP_KEYS ".new") || find(NE_KEEP_CURVES ".new")), "forget's answer does not match what is on the disk");
			snprintf(w, sizeof w, "forget%s, op %d %s", stale ? " with an old renamed file" : "", k, mode ? "stops" : "fails");
			ok(w, st == 0 || st == 1, "K2: a broken pair still counts as kept");
			ne_keep_forget(&ops);
			ok(w, !find(NE_KEEP_KEYS) && !find(NE_KEEP_CURVES) && !find(NE_KEEP_KEYS ".old"), "a second forget leaves a file");
		}
	printf("forget faults: %d ops, each failing and stopped\n", total);
}

static void t_get(void)
{
	ne_keys_t K;

	reset();
	ok("nothing anywhere: none", ne_keys_get(&ops, &K) == NE_KEYS_NONE && !K.k && !K.c, "something held");
	kept_old();
	ok("kept only: the kept copy", ne_keys_get(&ops, &K) == NE_KEYS_KEPT && K.kn == sizeof OLD_K && !memcmp(K.k, OLD_K, sizeof OLD_K)
	   && K.cn == sizeof OLD_C && !memcmp(K.c, OLD_C, sizeof OLD_C), "not the kept bytes");
	ne_keys_wipe(&K);
	put(STICK_K, NEW_K, sizeof NEW_K);
	ok("half a stick (keys only): the kept copy", ne_keys_get(&ops, &K) == NE_KEYS_KEPT, "not the kept copy");
	ne_keys_wipe(&K);
	put(STICK_C, NEW_C, sizeof NEW_C);
	ok("stick and kept: the stick wins (K4)", ne_keys_get(&ops, &K) == NE_KEYS_STICK && K.kn == sizeof NEW_K && !memcmp(K.k, NEW_K, sizeof NEW_K)
	   && K.cn == sizeof NEW_C && !memcmp(K.c, NEW_C, sizeof NEW_C), "not the stick's bytes");
	ne_keys_wipe(&K);
	noread_stick = 1;
	ok("a stick that cannot be read: the kept copy", ne_keys_get(&ops, &K) == NE_KEYS_KEPT && !memcmp(K.k, OLD_K, sizeof OLD_K), "not the kept copy");
	ok("and the log says so", nlog == 1, "no line");
	ne_keys_wipe(&K);
	noread_stick = 0;
	del(NE_KEEP_CURVES);
	del(STICK_K);
	del(STICK_C);
	ok("half a kept pair: none (K4)", ne_keys_get(&ops, &K) == NE_KEYS_NONE && !K.k && !K.c, "used half a pair");
	reset();
	put("/dev_usb006/PRISM_KEYS/keys", NEW_K, sizeof NEW_K);
	put("/dev_usb006/PRISM_KEYS/ldr_curves", NEW_C, sizeof NEW_C);
	ok("a stick in the seventh port", ne_keys_get(&ops, &K) == NE_KEYS_STICK, "not found");
	ne_keys_wipe(&K);
	reset();
	put(STICK_K, NEW_K, 0);
	put(STICK_C, NEW_C, sizeof NEW_C);
	ok("an empty keys file on the stick: none", ne_keys_get(&ops, &K) == NE_KEYS_NONE && !K.c, "used");
}

static void t_after(void)
{
	ne_keys_t K;
	int r;

	/* keep off, a kept copy the disk will not let go: -2, never "deleted" */
	reset();
	kept_old();
	keys_of(&K, NEW_K, sizeof NEW_K, NEW_C, sizeof NEW_C, NE_KEYS_STICK);
	fail_from = 1;
	r = ne_keep_after(&ops, &K, 0);
	fail_from = 0;
	ok("after: keep off, the delete fails = -2", r == -2 && find(NE_KEEP_CURVES) != NULL, "it says deleted (2) with the files still there");
	ne_keys_wipe(&K);
	/* from the stick, keep on: kept */
	reset();
	keys_of(&K, NEW_K, sizeof NEW_K, NEW_C, sizeof NEW_C, NE_KEYS_STICK);
	r = ne_keep_after(&ops, &K, 1);
	ok("after: stick + keep = kept", r == 1 && kept_state() == 2, "not kept");
	/* from the stick, keep off, nothing kept: nothing */
	reset();
	r = ne_keep_after(&ops, &K, 0);
	ok("after: stick + no keep = nothing kept (K5)", r == 0 && !find(NE_KEEP_KEYS) && !find(NE_KEEP_CURVES) && opn == 0, "something was written");
	/* from the stick, keep off, an older pair kept: deleted */
	reset();
	kept_old();
	r = ne_keep_after(&ops, &K, 0);
	ok("after: no keep deletes the kept copy (K5)", r == 2 && !find(NE_KEEP_KEYS) && !find(NE_KEEP_CURVES) && unlinked_nonzero == 0, "it stays, or was not zeroed");
	/* from the stick, keep on, an older pair kept: replaced */
	reset();
	kept_old();
	r = ne_keep_after(&ops, &K, 1);
	ok("after: a newer stick replaces the kept copy", r == 1 && kept_state() == 2, "the old pair stays");
	/* from the stick, keep on, the disk refuses: says so, nothing half-made */
	reset();
	fail_at = 3;
	r = ne_keep_after(&ops, &K, 1);
	fail_at = 0;
	ok("after: a store that fails says -1", r == -1 && kept_state() == 0 && nlog == 1, "said kept, or kept half");
	ne_keys_wipe(&K);
	/* from the kept copy, keep on: stays, nothing written */
	reset();
	kept_old();
	keys_of(&K, OLD_K, sizeof OLD_K, OLD_C, sizeof OLD_C, NE_KEYS_KEPT);
	r = ne_keep_after(&ops, &K, 1);
	ok("after: kept + keep = stays, untouched", r == 1 && kept_state() == 1 && opn == 0, "rewritten or gone");
	/* from the kept copy, keep off: deleted */
	r = ne_keep_after(&ops, &K, 0);
	ok("after: kept + no keep = deleted", r == 2 && !find(NE_KEEP_KEYS) && !find(NE_KEEP_CURVES), "it stays");
	ne_keys_wipe(&K);
	/* no keys at all (never called so by ne_prism.c): nothing */
	reset();
	memset(&K, 0, sizeof K);
	ok("after: no keys = nothing", ne_keep_after(&ops, &K, 1) == 0 && opn == 0, "something happened");
}

static void t_line(void)
{
	const char *l[4] = { ne_keep_line(0, 1), ne_keep_line(0, 0), ne_keep_line(1, 1), ne_keep_line(1, 0) };
	int i, j;
	char w[80];

	for (i = 0; i < 4; i++)
	{
		snprintf(w, sizeof w, "the box's line %d", i);
		ok(w, strlen(l[i]) <= 56 &&	/* the box holds about 57 letters (host/keep_render.sh measures the real width) */
		    strstr(l[i], "Triangle") && !strncmp(l[i], "Keys: ", 6), l[i]);
		for (j = i + 1; j < 4; j++)
			ok(w, strcmp(l[i], l[j]) != 0, "two states read the same");
	}
	ok("nothing kept, keep: names the stick and the keeping", strstr(l[0], "PRISM_KEYS") && strstr(l[0], "then kept") != NULL, l[0]);
	ok("nothing kept, no keep: says not kept", strstr(l[1], "PRISM_KEYS") && strstr(l[1], "not kept") != NULL, l[1]);
	ok("kept, keep: says kept", strstr(l[2], "kept on this console") != NULL, l[2]);
	ok("kept, no keep: says deleted", strstr(l[3], "deleted") != NULL, l[3]);
	ok("any other value reads as yes", ne_keep_line(5, 7) == l[2], "not");
}

int main(void)
{
	no_stops = getenv("NE_KEEP_NOSTOP") != NULL;
	t_store_clean();
	t_store_refused();
	t_store_faults();
	t_forget();
	t_forget_faults();
	t_get();
	t_after();
	t_line();
	printf("ne_keep_test%s: %d checks, %d FAILED\n", no_stops ? " (no stops, leak check on)" : "", checks, fails);
	return fails ? 1 : 0;
}
