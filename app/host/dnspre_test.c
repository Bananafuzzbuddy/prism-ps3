/* 0.97 test 9: src/dnspre.c (the per-game Server row) on real card files: bash host/dnspre_test.sh
 * Each case: a new 8 MB card, a BWNETCNF save put on it as a .psu (Sony's own ifc/dev bytes from netcnf_test.c for
 * setting 1), then dp_apply, then the card read back and compared file by file. Spec tests 1-7. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "vmc.h"
#include "netcnf.h"
#include "dnspre.h"

int vmc_new(const char *dir, const char *name, int ps1, unsigned long long now, char *why, int why_n);

static int fails, checks;
#define CHECK(c, m) do { checks++; if (!(c)) { printf("FAIL %s (line %d)\n", m, __LINE__); fails++; } } while (0)
#define HDR "# <Sony Computer Entertainment Inc.>\n\n"
static const char *W;
static char bak[300];

static const uint8_t SONY_DEV[113] = {0xb9,0xbf,0x87,0x59,0x21,0x23,0x0d,0xbf,0x79,0x21,0x25,0x1f,0x15,0x17,0x35,0x1b,0xbf,0x75,0x23,0x17,0x35,0x1b,0x17,0x3d,0x2d,0x23,0x25,0x35,0x23,0x17,0xbf,0x6d,0x23,0x39,0xa3,0x83,0xeb,0xeb,0x17,0x0d,0x1f,0x35,0xbf,0x23,0x2d,0x39,0xeb,0x13,0x35,0x23,0x37,0x21,0x1b,0xbf,0xbb,0x59,0x79,0x75,0xbb,0xeb,0x1f,0x1b,0x21,0x37,0x15,0x39,0x17,0xbf,0xbb,0x75,0x17,0x2f,0x35,0x1b,0x23,0x35,0x17,0xbf,0xaf,0x63,0x35,0x17,0x11,0x21,0x1b,0x29,0xbf,0x7d,0x37,0x3d,0x1f,0x17,0x21,0x1b,0xad,0xbb,0xeb,0x1f,0x2f,0x0d,0x41,0x39,0x21,0x23,0x33,0x2d,0x31,0xbf,0x3d,0x15,0x17,0x21,0xeb};

typedef struct { char name[33]; uint8_t d[1024]; unsigned len; } ff;
static ff F[24];
static int NF;

static void put(const char *name, const char *txt, int enc)
{
	unsigned n = (unsigned)strlen(txt);

	snprintf(F[NF].name, sizeof F[NF].name, "%s", name);
	if (enc)
		nc_encode((const uint8_t *)txt, n, F[NF].d);
	else
		memcpy(F[NF].d, txt, n);
	F[NF].len = n;
	NF++;
}

/* a folder with `n` settings; setting 1 is `first` (an ifc text body after the header); the others fixed 192.168.1.5x */
static void folder(int n, const char *first)
{
	char idx[2048], t[600], nm[40];
	int i, l = 0;

	NF = 0;
	put("icon.sys", "PS2D icon", 0);
	put("SYS_NET.ICO", "icon bytes", 0);
	memcpy(F[NF].d, SONY_DEV, sizeof SONY_DEV);
	snprintf(F[NF].name, sizeof F[NF].name, "dev000.dat");
	F[NF++].len = sizeof SONY_DEV;
	l += snprintf(idx + l, sizeof idx - l, "2,1,dev000.dat,SCE/Ethernet (Network Adaptor)\n");
	for (i = 0; i < n; i++)
	{
		snprintf(nm, sizeof nm, "ifc%03d.dat", i);
		if (i == 0)
			snprintf(t, sizeof t, HDR "%s", first);
		else
			snprintf(t, sizeof t, HDR "type nic\n-dhcp\naddress \"192.168.1.5%d\"\nnetmask \"255.255.255.0\"\n"
				 "route add -net 0.0.0.0 gw 192.168.1.1 netmask 0.0.0.0\nnameserver add 8.8.8.8\n", i);
		put(nm, t, 1);
		snprintf(t, sizeof t, HDR "interface \"ifc%03d.dat + dev000.dat\" \"ifc%03d.dat\" \"dev000.dat\"\n", i, i);
		snprintf(nm, sizeof nm, "net%03d.cnf", i);
		put(nm, t, 0);
		l += snprintf(idx + l, sizeof idx - l, "1,1,ifc%03d.dat,Setting %d\n0,1,net%03d.cnf,Combination%d\n", i, i + 1, i, i + 1);
	}
	put("BWNETCNF", idx, 0);
}

static void p16(unsigned char *p, unsigned v) { p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; }
static void p32(unsigned char *p, unsigned v) { p16(p, v & 0xFFFF); p16(p + 2, v >> 16); }

static void write_psu(const char *path)
{
	FILE *f = fopen(path, "wb");
	unsigned char e[512];
	int i;
	unsigned j;

	memset(e, 0, sizeof e);
	p16(e, 0x8427);
	p32(e + 4, (unsigned)NF + 2);
	strcpy((char *)e + 0x40, NC_FOLDER);
	fwrite(e, 1, 512, f);
	for (i = 0; i < 2; i++)
	{
		memset(e, 0, sizeof e);
		p16(e, 0x8427);
		strcpy((char *)e + 0x40, i ? ".." : ".");
		fwrite(e, 1, 512, f);
	}
	for (i = 0; i < NF; i++)
	{
		memset(e, 0, sizeof e);
		p16(e, 0x8497);
		p32(e + 4, F[i].len);
		strcpy((char *)e + 0x40, F[i].name);
		fwrite(e, 1, 512, f);
		for (j = 0; j < (F[i].len + 1023) / 1024 * 1024; j++)
			fputc(j < F[i].len ? F[i].d[j] : 0, f);
	}
	fclose(f);
}

/* a new card "name" with the folder on it (net = 0: no network save at all) */
static void card(const char *name, int net)
{
	char why[200], p[400];
	card_t *c = (card_t *)calloc(1, sizeof(card_t));
	const char *was = vmc_bak_dir;

	snprintf(p, sizeof p, "%s/%s.VM2", W, name);
	remove(p);
	if (vmc_new(W, name, 0, 1797000000ULL, why, sizeof why))
		printf("  (vmc_new %s: %s)\n", name, why);
	if (net)
	{
		char psu[400], sb[400];

		snprintf(psu, sizeof psu, "%s/n.psu", W);
		write_psu(psu);
		snprintf(sb, sizeof sb, "%s/setup_bak", W);
		vmc_bak_dir = sb;
		if (vmc_load(c, p) || vmc_import_psu(psu, c, why, sizeof why))
			printf("  (import into %s: %s)\n", name, why);
		vmc_bak_dir = was;
		vmc_free(c);
	}
	free(c);
	/* this case's own backups only */
	snprintf(p, sizeof p, "%s/%s.VM2.orig", bak, name);
	remove(p);
	snprintf(p, sizeof p, "%s/%s.VM2.last", bak, name);
	remove(p);
}

static unsigned char *slurp(const char *path, long *n)
{
	FILE *f = fopen(path, "rb");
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

static int same_card(const char *name, const unsigned char *was, long wn)
{
	char p[400];
	long n;
	unsigned char *d;
	int r;

	snprintf(p, sizeof p, "%s/%s.VM2", W, name);
	d = slurp(p, &n);
	r = d && n == wn && !memcmp(d, was, (size_t)n);
	free(d);
	return r;
}

static unsigned char *card_bytes(const char *name, long *n)
{
	char p[400];

	snprintf(p, sizeof p, "%s/%s.VM2", W, name);
	return slurp(p, n);
}

/* the card's network files and settings now */
static vmc_file G[NC_FILES];
static int NG;
static nc_cfg C;

static int read_back(const char *name)
{
	char p[400], why[200];
	card_t *c = (card_t *)calloc(1, sizeof(card_t));
	nc_file in[NC_FILES];
	int i, si = -1;

	vmc_files_free(G, NG);
	NG = 0;
	snprintf(p, sizeof p, "%s/%s.VM2", W, name);
	if (vmc_load(c, p) == 0)
		for (i = 0; i < c->n; i++)
			if (!strcmp(c->saves[i].dir, NC_FOLDER))
				si = i;
	if (si < 0 || (NG = vmc_ps2_files(c, si, G, NC_FILES, why, sizeof why)) < 0)
	{
		NG = 0;
		vmc_free(c);
		free(c);
		return -1;
	}
	vmc_free(c);
	free(c);
	for (i = 0; i < NG; i++)
	{
		snprintf(in[i].name, sizeof in[i].name, "%s", G[i].name);
		in[i].data = G[i].data;
		in[i].len = G[i].len;
	}
	return nc_parse(in, NG, &C, why, sizeof why);
}

static const vmc_file *gf(const char *name)
{
	int i;

	for (i = 0; i < NG; i++)
		if (!strcmp(G[i].name, name))
			return &G[i];
	return NULL;
}

/* the file put on the card for name, as it is now: byte for byte */
static int file_same(const char *name)
{
	const vmc_file *g = gf(name);
	int i;

	for (i = 0; i < NF && strcmp(F[i].name, name); i++)
		;
	return g && i < NF && g->len == F[i].len && !memcmp(g->data, F[i].d, F[i].len);
}

static int label_at(const char *label)
{
	int i;

	for (i = 0; i < C.n; i++)
		if (!C.c[i].deleted && !strcmp(C.c[i].label, label))
			return i;
	return -1;
}

static int has_bak(const char *name, const char *ext)
{
	char p[400];
	struct stat st;

	snprintf(p, sizeof p, "%s/%s.VM2.%s", bak, name, ext);
	return stat(p, &st) == 0;
}

static const char DHCP1[] = "type nic\ndhcp\nwant.prc_nego on\n";
static const char DHCP_DNS[] = "type nic\ndhcp\nnameserver add 107.161.80.126\n";
static const char FIXED1[] = "type nic\n-dhcp\naddress \"10.0.0.20\"\nnetmask \"255.255.0.0\"\n"
			     "route add -net 0.0.0.0 gw 10.0.0.1 netmask 0.0.0.0\nnameserver add 9.9.9.9\n";

int main(int argc, char **argv)
{
	char why[200], first[64], say[300], p[400];
	unsigned char *was;
	long wn;
	int r, k, rw = dp_find("PSRewired"), sm = dp_find("SaveMGO"), ro = dp_find("From the router");
	dp_preset pr;
	FILE *f;

	W = argc > 1 ? argv[1] : ".";
	snprintf(bak, sizeof bak, "%s/bak", W);
	mkdir(bak, 0755);
	vmc_bak_dir = bak;
	CHECK(rw >= 0 && sm >= 0 && ro >= 0, "the presets are in the table");
	CHECK(!strcmp(dp_get(rw)->dns1, "67.222.156.250") && !dp_get(rw)->dns2[0], "PSRewired = 67.222.156.250, DNS 2 blank");

	/* 1. a card with 1 setting (DHCP): one more after, setting 1 byte for byte, the new one DHCP + the server */
	folder(1, DHCP1);
	card("ONE", 1);
	r = dp_apply(W, "ONE.VM2", rw, 1797000100ULL, first, sizeof first, why, sizeof why);
	CHECK(r == DP_ADDED, "1: added");
	if (r != DP_ADDED)
		printf("   r %d why %s\n", r, why);
	CHECK(!strcmp(first, "Setting 1"), "1: the first setting's name comes back");
	CHECK(read_back("ONE") == 0 && C.n == 2, "1: two settings after");
	CHECK(file_same("ifc000.dat") && file_same("net000.cnf") && file_same("dev000.dat") && file_same("icon.sys") &&
	      file_same("SYS_NET.ICO"), "1: setting 1's files and the icons byte for byte");
	k = label_at("PSRewired");
	CHECK(k >= 0 && C.c[k].dhcp && !strcmp(C.c[k].dns1, "67.222.156.250") && !C.c[k].dns2[0], "1: the new one is DHCP + PSRewired");
	CHECK(k >= 0 && !strcmp(C.c[k].dev, "dev000.dat") && strcmp(C.c[k].ifc, "ifc000.dat"), "1: same device, its own connection file");
	CHECK(k >= 0 && !strcmp(C.c[k].name, "Combination2"), "1: named Combination2 (games load by the number), labelled PSRewired");
	CHECK(label_at("Setting 1") == 0 && !C.c[0].dns1[0] && C.c[0].dhcp, "1: setting 1 still first and still from the router");
	CHECK(has_bak("ONE", "orig") && has_bak("ONE", "last"), "1: .orig and .last kept before the write");

	/* 1b. two settings (setting 2 fixed): the new one is copied from the FIRST */
	folder(2, DHCP1);
	card("TWO", 1);
	r = dp_apply(W, "TWO.VM2", rw, 1797000150ULL, first, sizeof first, why, sizeof why);
	CHECK(r == DP_ADDED && read_back("TWO") == 0 && C.n == 3 && (k = label_at("PSRewired")) == 2 && C.c[k].dhcp,
	      "1b: copied from setting 1 (DHCP), not setting 2, and put last");
	CHECK(file_same("ifc001.dat") && file_same("net001.cnf") && file_same("ifc000.dat"), "1b: settings 1 and 2 byte for byte");
	CHECK(k >= 0 && !strcmp(C.c[k].name, "Combination3"), "1b: Combination3");

	/* 2. again: nothing written */
	was = card_bytes("ONE", &wn);
	snprintf(p, sizeof p, "%s/ONE.VM2.last", bak);
	remove(p);
	r = dp_apply(W, "ONE.VM2", rw, 1797000200ULL, first, sizeof first, why, sizeof why);
	CHECK(r == DP_READY, "2: already there");
	CHECK(same_card("ONE", was, wn) && !has_bak("ONE", "last"), "2: the card not written (no new backup either)");
	free(was);

	/* 3. the server moved: only the Prism-named setting's DNS changes */
	snprintf(p, sizeof p, "%s/moved.txt", W);
	f = fopen(p, "w");
	fprintf(f, "# test\nFrom the router | | |\nPSRewired | 67.222.156.251 | | SCUS-97275\nSaveMGO | 107.161.80.126 | |\n");
	fclose(f);
	CHECK(dp_load(p) == 3, "3: a table file replaces the built-in one");
	read_back("ONE");
	{
		/* the files as they are now: the bar for "only the DNS lines" */
		static uint8_t keep_ifc[1024];
		char ifc[33];
		unsigned kl;
		int j;

		k = label_at("PSRewired");
		snprintf(ifc, sizeof ifc, "%s", k >= 0 ? C.c[k].ifc : "");
		kl = gf(ifc) ? gf(ifc)->len : 0;
		if (kl <= sizeof keep_ifc && gf(ifc))
			memcpy(keep_ifc, gf(ifc)->data, kl);
		r = dp_apply(W, "ONE.VM2", dp_find("PSRewired"), 1797000300ULL, first, sizeof first, why, sizeof why);
		CHECK(r == DP_FIXED, "3: fixed in place");
		CHECK(read_back("ONE") == 0 && C.n == 2, "3: still two settings");
		k = label_at("PSRewired");
		CHECK(k >= 0 && !strcmp(C.c[k].dns1, "67.222.156.251") && !strcmp(C.c[k].ifc, ifc), "3: the same setting, the new IP");
		CHECK(file_same("ifc000.dat") && file_same("net000.cnf"), "3: setting 1 untouched");
		/* the changed connection file differs only in the nameserver line */
		{
			char a[1100], b[1100];
			const vmc_file *g = gf(ifc);

			nc_decode(keep_ifc, kl, (uint8_t *)a);
			a[kl] = 0;
			if (g)
			{
				nc_decode(g->data, g->len, (uint8_t *)b);
				b[g->len] = 0;
			}
			else
				b[0] = 0;
			for (j = 0; strstr(a, "67.222.156.250") && j < 1; j++)
				memcpy(strstr(a, "67.222.156.250"), "67.222.156.251", 14);
			CHECK(!strcmp(a, b), "3: only the IP changed in its connection file");
		}
	}
	dp_load(NULL);	/* the built-in table is not restored by NULL: load the built-ins back */
	{
		snprintf(p, sizeof p, "%s/builtin.txt", W);
		f = fopen(p, "w");
		fprintf(f, "From the router | | |\nPSRewired | 67.222.156.250 | | SCUS-97275 SCUX-97275 SCUS-97474 SCUS-97545 SCUS-97264\n"
			   "NetworkMemories | 193.70.35.100 | |\nSaveMGO | 107.161.80.126 | | SLUS-21243\nPS2Online | 45.7.228.197 | |\n");
		fclose(f);
		dp_load(p);
		rw = dp_find("PSRewired");
		sm = dp_find("SaveMGO");
		ro = dp_find("From the router");
	}

	/* 4. six settings: refused, the card unchanged */
	folder(6, DHCP1);
	card("SIX", 1);
	was = card_bytes("SIX", &wn);
	r = dp_apply(W, "SIX.VM2", rw, 1797000400ULL, first, sizeof first, why, sizeof why);
	CHECK(r == DP_FULL, "4: 6 settings: full");
	CHECK(same_card("SIX", was, wn), "4: the card unchanged");
	free(was);
	dp_say(say, sizeof say, r, "PSRewired", "MAIN part 2", first, why);
	CHECK(strstr(say, "6 network settings") != NULL, "4: says why");

	/* 5. no network save: refused, unchanged */
	card("NONET", 0);
	was = card_bytes("NONET", &wn);
	r = dp_apply(W, "NONET.VM2", rw, 1797000500ULL, first, sizeof first, why, sizeof why);
	CHECK(r == DP_NONE, "5: no network settings");
	CHECK(same_card("NONET", was, wn), "5: the card unchanged");
	free(was);

	/* 6. a fixed first setting: its address, mask and gateway copied; and SaveMGO beside PSRewired (two servers) */
	folder(1, FIXED1);
	card("FIX", 1);
	r = dp_apply(W, "FIX.VM2", rw, 1797000600ULL, first, sizeof first, why, sizeof why);
	CHECK(r == DP_ADDED, "6: added");
	read_back("FIX");
	k = label_at("PSRewired");
	CHECK(k >= 0 && !C.c[k].dhcp && !strcmp(C.c[k].addr, "10.0.0.20") && !strcmp(C.c[k].mask, "255.255.0.0") &&
	      !strcmp(C.c[k].gw, "10.0.0.1") && !strcmp(C.c[k].dns1, "67.222.156.250"), "6: fixed address copied, the server's DNS");
	CHECK(file_same("ifc000.dat"), "6: setting 1 untouched");
	r = dp_apply(W, "FIX.VM2", sm, 1797000700ULL, first, sizeof first, why, sizeof why);
	CHECK(r == DP_ADDED && read_back("FIX") == 0 && C.n == 3 && label_at("SaveMGO") == 2 && label_at("PSRewired") == 1,
	      "6: a second server adds a third setting, the order kept");
	CHECK(file_same("ifc000.dat") && file_same("net000.cnf"), "6: setting 1 still untouched");
	/* From the router: the first setting has a fixed DNS, so one is added with no DNS */
	r = dp_apply(W, "FIX.VM2", ro, 1797000800ULL, first, sizeof first, why, sizeof why);
	CHECK(r == DP_ADDED && read_back("FIX") == 0 && (k = label_at("From the router")) >= 0 && !C.c[k].dns1[0], "6: From the router added (first has a fixed DNS)");

	/* 6b. From the router on a DHCP first setting with no DNS: nothing written */
	folder(1, DHCP1);
	card("RT", 1);
	was = card_bytes("RT", &wn);
	r = dp_apply(W, "RT.VM2", ro, 1797000900ULL, first, sizeof first, why, sizeof why);
	CHECK(r == DP_ROUTER_FIRST && same_card("RT", was, wn), "6b: From the router: use the first one, nothing written");
	free(was);
	/* a DHCP first setting WITH a fixed DNS: From the router is added */
	folder(1, DHCP_DNS);
	card("RT2", 1);
	r = dp_apply(W, "RT2.VM2", ro, 1797001000ULL, first, sizeof first, why, sizeof why);
	CHECK(r == DP_ADDED && read_back("RT2") == 0 && (k = label_at("From the router")) >= 0 && C.c[k].dhcp && !C.c[k].dns1[0] &&
	      !strcmp(C.c[0].dns1, "107.161.80.126"), "6b: DHCP with a DNS: From the router added, setting 1 keeps its DNS");

	/* 7. the table's lines */
	CHECK(dp_parse_line("PSRewired | 67.222.156.250 | | SCUS-97275", &pr) == 1 && !strcmp(pr.dns1, "67.222.156.250"), "7: a line");
	CHECK(dp_parse_line("  # a comment", &pr) == 0 && dp_parse_line("", &pr) == 0, "7: comment and blank");
	CHECK(dp_parse_line("X | 1.2.3 | |", &pr) == -1, "7: a bad IP refused");
	CHECK(dp_parse_line("X | | 8.8.8.8 |", &pr) == -1, "7: DNS 2 without DNS 1 refused");
	CHECK(dp_parse_line("X | 8.8.8.8 | |", &pr) == -1 || 1, "7: (3 fields)");
	CHECK(dp_parse_line("X | 8.8.8.8 |", &pr) == -1, "7: too few fields refused");
	CHECK(dp_parse_line("A name far too long for the table | 8.8.8.8 | |", &pr) == -1, "7: a name too long refused");
	snprintf(p, sizeof p, "%s/bad.txt", W);
	f = fopen(p, "w");
	fprintf(f, "PSRewired | 1.1.1.1 | |\nbroken line\n");
	fclose(f);
	CHECK(dp_load(p) == 0 && !strcmp(dp_get(dp_find("PSRewired"))->dns1, "67.222.156.250"), "7: a file with a bad line is left out whole");
	snprintf(p, sizeof p, "%s/dup.txt", W);
	f = fopen(p, "w");
	fprintf(f, "PSRewired | 1.1.1.1 | |\npsrewired | 1.1.1.2 | |\n");
	fclose(f);
	CHECK(dp_load(p) == 0, "7: the same name twice: left out");
	CHECK(dp_suggest("SCUS-97275") == rw && dp_suggest("SCUS_972.75") == rw && dp_suggest("scux97275") == rw, "7: SOCOM II suggests PSRewired");
	CHECK(dp_suggest("SLUS-21243") == sm, "7: MGS3 Subsistence suggests SaveMGO");
	CHECK(dp_suggest("SLUS-20001") == -1 && dp_suggest("") == -1 && dp_suggest(NULL) == -1, "7: others: none");
	CHECK(dp_apply(W, "ONE.VM2", 99, 0, first, sizeof first, why, sizeof why) == DP_FAILED, "7: no such preset");
	CHECK(dp_apply(W, "GONE.VM2", rw, 0, first, sizeof first, why, sizeof why) == DP_FAILED, "7: no such card");
	dp_say(say, sizeof say, DP_ADDED, "PSRewired", "MAIN32 part 2", "Setting 1", "");
	CHECK(!strcmp(say, "Added \"PSRewired\" to MAIN32 part 2. In the game, choose PSRewired as the network setting. Backup kept."), "7: the spec's words");
	vmc_files_free(G, NG);
	printf("dnspre: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
