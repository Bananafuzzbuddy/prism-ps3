/* 0.97 test 3: the network settings copy onto a card part at start (src/netcopy.c), on cards made here.
 *   netcopy_test <empty work folder>      exit code = failures */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "vmc.h"
#include "vmcbank.h"
#include "netcopy.h"

static int fails, checks;

static void is(int got, int want, const char *what)
{
	checks++;
	if (got != want)
	{
		printf("FAIL  %s: got %d, want %d\n", what, got, want);
		fails++;
	}
}

static void same(const char *got, const char *want, const char *what)
{
	checks++;
	if (strcmp(got, want))
	{
		printf("FAIL  %s: got [%s], want [%s]\n", what, got, want);
		fails++;
	}
}

static unsigned char *slurp(const char *p, long *n)
{
	FILE *f = fopen(p, "rb");
	unsigned char *d;

	*n = -1;
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	*n = ftell(f);
	fseek(f, 0, SEEK_SET);
	d = (unsigned char *)malloc((size_t)*n + 1);
	if (fread(d, 1, (size_t)*n, f) != (size_t)*n)
		*n = -1;
	fclose(f);
	return d;
}

/* 1 = the two files hold the same bytes */
static int same_file(const char *a, const char *b)
{
	long na, nb;
	unsigned char *da = slurp(a, &na), *db = slurp(b, &nb);
	int r = da && db && na == nb && !memcmp(da, db, (size_t)na);

	free(da);
	free(db);
	return r;
}

static void put16(unsigned char *p, unsigned v) { p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; }
static void put32(unsigned char *p, unsigned v) { put16(p, v & 0xFFFF); put16(p + 2, v >> 16); }

/* a .psu with one save "folder" holding one file "file" of len bytes, each byte = fill */
static void make_psu(const char *path, const char *folder, const char *file, unsigned len, int fill)
{
	FILE *f = fopen(path, "wb");
	unsigned char e[512];
	unsigned pad = (len + 1023) / 1024 * 1024, i;

	memset(e, 0, sizeof e);
	put16(e, 0x8427);
	put32(e + 4, 3);
	strcpy((char *)e + 0x40, folder);
	fwrite(e, 1, 512, f);
	for (i = 0; i < 2; i++)
	{
		memset(e, 0, sizeof e);
		put16(e, 0x8427);
		strcpy((char *)e + 0x40, i ? ".." : ".");
		fwrite(e, 1, 512, f);
	}
	memset(e, 0, sizeof e);
	put16(e, 0x8497);
	put32(e + 4, len);
	strcpy((char *)e + 0x40, file);
	fwrite(e, 1, 512, f);
	for (i = 0; i < pad; i++)
		fputc(i < len ? fill : 0, f);
	fclose(f);
}

static char setup_bak[300];

static int import(const char *dir, const char *card, const char *psu)
{
	card_t *c = (card_t *)calloc(1, sizeof(card_t));
	char p[400], why[200];
	int r;

	const char *was = vmc_bak_dir;

	vmc_bak_dir = setup_bak;	/* the setup's own backups stay out of the copy's */
	snprintf(p, sizeof p, "%s/%s", dir, card);
	r = vmc_load(c, p) == 0 ? vmc_import_psu(psu, c, why, sizeof why) : -2;
	vmc_bak_dir = was;
	if (r)
		printf("  (import %s into %s: %s)\n", psu, card, why);
	vmc_free(c);
	free(c);
	return r;
}

/* the first byte of BWNETCNF/BWNETCNF on dir/card, -1 none */
static int net_byte(const char *dir, const char *card)
{
	card_t *c = (card_t *)calloc(1, sizeof(card_t));
	char p[400];
	int r = -1, si;

	snprintf(p, sizeof p, "%s/%s", dir, card);
	if (vmc_load(c, p) == 0 && (si = netcopy_has(c)) >= 0)
	{
		u32 len = 0;
		u8 *d = vmc_read_file(c, &c->saves[si], "BWNETCNF", &len);

		r = d && len ? d[0] : -2;
		free(d);
	}
	vmc_free(c);
	free(c);
	return r;
}

static int free_kb(const char *dir, const char *card)
{
	card_t *c = (card_t *)calloc(1, sizeof(card_t));
	char p[400];
	int r;

	snprintf(p, sizeof p, "%s/%s", dir, card);
	r = vmc_load(c, p) == 0 ? c->free_kb : -1;
	vmc_free(c);
	free(c);
	return r;
}

static long fsize(const char *p)
{
	struct stat st;

	return stat(p, &st) == 0 ? (long)st.st_size : -1;
}

int main(int argc, char **argv)
{
	char d[300], bak[300], p[400], q[400], used[80], why[200], ln[300], psu[400];
	const char *src[NETCOPY_SRC_MAX];
	int n, r;

	if (argc < 2)
		return 99;
	snprintf(d, sizeof d, "%s/vmc", argv[1]);
	snprintf(bak, sizeof bak, "%s/bak", argv[1]);
	mkdir(d, 0777);
	mkdir(bak, 0777);
	snprintf(setup_bak, sizeof setup_bak, "%s/setup_bak", argv[1]);
	mkdir(setup_bak, 0777);
	vmc_bak_dir = bak;

	/* ---- the order ---- */
	{
		const char *all[] = { "A.VM2", "Big (1 of 4).VM2", "Big (2 of 4).VM2", "Big (3 of 4).VM2", "Big (4 of 4).VM2", "Main.VM2", "P.VM1", "a.vm2" };

		n = netcopy_order("Big (2 of 4).VM2", "Last.VM2", "Main.VM2", all, 8, src, NETCOPY_SRC_MAX);
		is(n, 6, "order: last, XMB, part 1, then the rest (no part, no PS1, no repeats)");
		same(src[0], "Last.VM2", "first: the card the game used last");
		same(src[1], "Main.VM2", "second: the XMB's card");
		same(src[2], "Big (1 of 4).VM2", "third: part 1 of the same card");
		same(src[3], "A.VM2", "then the list");
		same(src[4], "Big (3 of 4).VM2", "the part itself is skipped");
		same(src[5], "Big (4 of 4).VM2", "Main not twice, a.vm2 = A.VM2 not twice, P.VM1 left out");
		n = netcopy_order("Big (2 of 4).VM2", "-", "Main.VM2", all, 8, src, NETCOPY_SRC_MAX);
		same(src[0], "Main.VM2", "last = '-' means the XMB's card");
		same(src[1], "Big (1 of 4).VM2", "the XMB's card not twice");
		n = netcopy_order("Big (2 of 4).VM2", "big (2 OF 4).vm2", "", all, 8, src, NETCOPY_SRC_MAX);
		same(src[0], "Big (1 of 4).VM2", "last = the part itself (any case): skipped; no XMB card known");
		n = netcopy_order("Big (1 of 4).VM2", "", "", all, 8, src, NETCOPY_SRC_MAX);
		same(src[0], "A.VM2", "part 1 itself: no 'part 1' source");
		n = netcopy_order("Plain.VM2", NULL, NULL, all, 8, src, 2);
		is(n, 2, "max kept");
		n = netcopy_order("X.VM2", "../evil/x.VM2", "", all, 0, src, NETCOPY_SRC_MAX);
		is(n, 0, "a name with a slash is never a source");
	}

	/* ---- the cards ---- */
	is(vmc_new(d, "Main", 0, 1797000000ULL, why, sizeof why), 0, "Main card");
	is(vmc_new(d, "Other", 0, 1797000000ULL, why, sizeof why), 0, "Other card");
	is(vmc_new(d, "Empty", 0, 1797000000ULL, why, sizeof why), 0, "Empty card");
	is(vmc_new_bank(d, "Big", 1797000000ULL, why, sizeof why), 0, "32 MB card");
	snprintf(psu, sizeof psu, "%s/main_net.psu", argv[1]);
	make_psu(psu, "BWNETCNF", "BWNETCNF", 3000, 0x4D);
	is(import(d, "Main.VM2", psu), 0, "Main gets network settings (M)");
	snprintf(psu, sizeof psu, "%s/other_net.psu", argv[1]);
	make_psu(psu, "BWNETCNF", "BWNETCNF", 3000, 0x4F);
	is(import(d, "Other.VM2", psu), 0, "Other gets network settings (O)");
	is(net_byte(d, "Main.VM2"), 0x4D, "Main holds M");
	is(net_byte(d, "Big (2 of 4).VM2"), -1, "part 2 has none");
	/* a copy of the source before, to prove it is never written */
	snprintf(p, sizeof p, "%s/Main.VM2", d);
	snprintf(q, sizeof q, "%s/main_before.bin", argv[1]);
	{
		long nn;
		unsigned char *b = slurp(p, &nn);
		FILE *f = fopen(q, "wb");

		fwrite(b, 1, (size_t)nn, f);
		fclose(f);
		free(b);
	}
	{
		char pb[400], pa[400];

		snprintf(pa, sizeof pa, "%s/Big (2 of 4).VM2", d);
		snprintf(pb, sizeof pb, "%s/part2_before.bin", argv[1]);
		{
			long nn;
			unsigned char *b = slurp(pa, &nn);
			FILE *f = fopen(pb, "wb");

			fwrite(b, 1, (size_t)nn, f);
			fclose(f);
			free(b);
		}

		/* copy: last = the XMB's card ("-"), XMB = Main */
		{
			const char *all[] = { "Big (1 of 4).VM2", "Big (2 of 4).VM2", "Big (3 of 4).VM2", "Big (4 of 4).VM2", "Empty.VM2", "Main.VM2", "Other.VM2" };

			n = netcopy_order("Big (2 of 4).VM2", "-", "Main.VM2", all, 7, src, NETCOPY_SRC_MAX);
			r = netcopy(d, "Big (2 of 4).VM2", src, n, used, sizeof used, why, sizeof why);
			is(r, NETCOPY_COPIED, "copied onto part 2");
			same(used, "Main.VM2", "from the XMB's card");
			is(net_byte(d, "Big (2 of 4).VM2"), 0x4D, "part 2 now holds Main's settings");
			is(same_file(p, q), 1, "the source card is not written");
			snprintf(ln, sizeof ln, "%s/Big (2 of 4).VM2.orig", bak);
			is(same_file(ln, pb), 1, ".orig = part 2 before the copy");
			snprintf(ln, sizeof ln, "%s/Big (2 of 4).VM2.last", bak);
			is(fsize(ln) == VMC_PS2_BYTES, 1, ".last kept");
			snprintf(ln, sizeof ln, "%s/Main.VM2.last", bak);
			is(fsize(ln), -1, "no backup of the source: it is not changed");

			/* again: it has one now, nothing written */
			snprintf(ln, sizeof ln, "%s/part2_after.bin", argv[1]);
			{
				long nn;
				unsigned char *b = slurp(pa, &nn);
				FILE *f = fopen(ln, "wb");

				fwrite(b, 1, (size_t)nn, f);
				fclose(f);
				free(b);
			}
			n = netcopy_order("Big (2 of 4).VM2", "Other.VM2", "Main.VM2", all, 7, src, NETCOPY_SRC_MAX);
			r = netcopy(d, "Big (2 of 4).VM2", src, n, used, sizeof used, why, sizeof why);
			is(r, NETCOPY_HAD, "part 2 has one: had one");
			is(same_file(pa, ln), 1, "never overwritten: part 2 unchanged byte for byte");
			is(net_byte(d, "Big (2 of 4).VM2"), 0x4D, "still Main's, not Other's");

			/* the card the game used last comes first */
			n = netcopy_order("Big (3 of 4).VM2", "Other.VM2", "Main.VM2", all, 7, src, NETCOPY_SRC_MAX);
			r = netcopy(d, "Big (3 of 4).VM2", src, n, used, sizeof used, why, sizeof why);
			is(r, NETCOPY_COPIED, "part 3 copied");
			same(used, "Other.VM2", "from the card used last");
			is(net_byte(d, "Big (3 of 4).VM2"), 0x4F, "part 3 holds Other's");

			/* sources without one are passed over: Empty, part 1 (none), then Main */
			{
				const char *s2[] = { "Empty.VM2", "Big (1 of 4).VM2", "Gone.VM2", "Main.VM2" };

				r = netcopy(d, "Big (1 of 4).VM2", s2 + 0, 4, used, sizeof used, why, sizeof why);
				is(r, NETCOPY_COPIED, "part 1: copied past cards with none and a missing file");
				same(used, "Main.VM2", "the first that has one");
			}
		}
	}

	/* ---- no source ---- */
	{
		char d2[300], pa[400], pb[400];
		const char *all[] = { "Lone (1 of 4).VM2", "Lone (2 of 4).VM2", "Lone (3 of 4).VM2", "Lone (4 of 4).VM2" };

		snprintf(d2, sizeof d2, "%s/vmc2", argv[1]);
		mkdir(d2, 0777);
		is(vmc_new_bank(d2, "Lone", 1797000000ULL, why, sizeof why), 0, "a 32 MB card alone");
		snprintf(pa, sizeof pa, "%s/Lone (2 of 4).VM2", d2);
		snprintf(pb, sizeof pb, "%s/lone2.bin", argv[1]);
		{
			long nn;
			unsigned char *b = slurp(pa, &nn);
			FILE *f = fopen(pb, "wb");

			fwrite(b, 1, (size_t)nn, f);
			fclose(f);
			free(b);
		}
		n = netcopy_order("Lone (2 of 4).VM2", "", "", all, 4, src, NETCOPY_SRC_MAX);
		r = netcopy(d2, "Lone (2 of 4).VM2", src, n, used, sizeof used, why, sizeof why);
		is(r, NETCOPY_NOSRC, "no card has one: no source");
		same(used, "", "no source named");
		is(same_file(pa, pb), 1, "nothing written");
		snprintf(pb, sizeof pb, "%s/Lone (2 of 4).VM2.last", bak);
		is(fsize(pb), -1, "no backup made either");
	}

	/* ---- a full part ---- */
	{
		int kb = free_kb(d, "Big (4 of 4).VM2");
		char pa[400], pb[400];
		const char *s1[] = { "Main.VM2" };

		is(kb > 100, 1, "part 4 has room before");
		snprintf(psu, sizeof psu, "%s/filler.psu", argv[1]);
		make_psu(psu, "FILLER", "BIG", (unsigned)(kb - 3) * 1024u, 0x46);
		is(import(d, "Big (4 of 4).VM2", psu), 0, "part 4 filled");
		is(free_kb(d, "Big (4 of 4).VM2") < 4, 1, "part 4 nearly full");
		snprintf(pa, sizeof pa, "%s/Big (4 of 4).VM2", d);
		snprintf(pb, sizeof pb, "%s/full.bin", argv[1]);
		{
			long nn;
			unsigned char *b = slurp(pa, &nn);
			FILE *f = fopen(pb, "wb");

			fwrite(b, 1, (size_t)nn, f);
			fclose(f);
			free(b);
		}
		r = netcopy(d, "Big (4 of 4).VM2", s1, 1, used, sizeof used, why, sizeof why);
		is(r, NETCOPY_FULL, "full part: full");
		is(strstr(why, "not enough room") != NULL, 1, "why says so");
		is(same_file(pa, pb), 1, "full part unchanged");
	}

	/* ---- a part that cannot be read; a PS1 card as the part ---- */
	{
		const char *s1[] = { "Main.VM2" };
		FILE *f;

		snprintf(p, sizeof p, "%s/Junk.VM2", d);
		f = fopen(p, "wb");
		fputs("not a card", f);
		fclose(f);
		r = netcopy(d, "Junk.VM2", s1, 1, used, sizeof used, why, sizeof why);
		is(r, NETCOPY_FAILED, "unreadable part: failed");
		same(why, "the part could not be read", "why");
		r = netcopy(d, "Missing.VM2", s1, 1, used, sizeof used, why, sizeof why);
		is(r, NETCOPY_FAILED, "missing part: failed");
		is(vmc_new(d, "Ps", 1, 1797000000ULL, why, sizeof why), 0, "a PS1 card");
		r = netcopy(d, "Ps.VM1", s1, 1, used, sizeof used, why, sizeof why);
		is(r, NETCOPY_FAILED, "a PS1 card is never a part");
		r = netcopy(d, "Empty.VM2", src, 0, used, sizeof used, why, sizeof why);
		is(r, NETCOPY_NOSRC, "no sources given: no source");
	}

	/* ---- the log line ---- */
	netcopy_line(ln, sizeof ln, "Main.VM2", "Big (2 of 4).VM2", NETCOPY_COPIED, "");
	same(ln, "netcopy: Main.VM2 -> Big (2 of 4).VM2: copied", "line: copied");
	netcopy_line(ln, sizeof ln, "", "P.VM2", NETCOPY_HAD, "");
	same(ln, "netcopy: - -> P.VM2: had one", "line: had one");
	netcopy_line(ln, sizeof ln, NULL, "P.VM2", NETCOPY_NOSRC, "");
	same(ln, "netcopy: - -> P.VM2: no source", "line: no source");
	netcopy_line(ln, sizeof ln, "M.VM2", "P.VM2", NETCOPY_FULL, "not enough room");
	same(ln, "netcopy: M.VM2 -> P.VM2: full", "line: full");
	netcopy_line(ln, sizeof ln, "M.VM2", "P.VM2", NETCOPY_FAILED, "could not write the card");
	same(ln, "netcopy: M.VM2 -> P.VM2: failed could not write the card", "line: failed why");
	netcopy_line(ln, sizeof ln, "M.VM2", "P.VM2", 77, NULL);
	same(ln, "netcopy: M.VM2 -> P.VM2: failed", "line: unknown = failed");

	printf("netcopy test: %d checks, %d failed\n", checks, fails);
	return fails;
}
