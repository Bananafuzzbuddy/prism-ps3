/* host test for src/netcnf.c (12-08):  bash host/netcnf_test.sh
 * Vectors: ifc000.dat and dev000.dat as MGO's own network utility (Sony's module) wrote them under ps2_netemu on
 * the slim's internal card (2026-12-08; only SaveMGO's public DNS in them). The rest is synthetic. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "netcnf.h"

static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s (line %d)\n", m, __LINE__); fails++; } } while (0)

static const uint8_t SONY_IFC[82] = {0xb9,0xbf,0x87,0x59,0x21,0x23,0x0d,0xbf,0x79,0x21,0x25,0x1f,0x15,0x17,0x35,0x1b,0xbf,0x75,0x23,0x17,0x35,0x1b,0x17,0x3d,0x2d,0x23,0x25,0x35,0x23,0x17,0xbf,0x6d,0x23,0x39,0xa3,0x83,0xeb,0xeb,0x17,0x0d,0x1f,0x35,0xbf,0x23,0x2d,0x39,0xeb,0x37,0x2f,0x39,0x1f,0xeb,0x23,0x3d,0x25,0x35,0x19,0x35,0x1b,0x13,0x35,0x1b,0xbf,0x3d,0x37,0x37,0xbf,0x9d,0x9f,0x91,0xa3,0x9d,0x93,0x9d,0xa3,0x8f,0x9f,0xa3,0x9d,0x9b,0x93,0xeb};
static const char SONY_IFC_TXT[] = "# <Sony Computer Entertainment Inc.>\n\ntype nic\ndhcp\nnameserver add 107.161.80.126\n";
static const uint8_t SONY_DEV[113] = {0xb9,0xbf,0x87,0x59,0x21,0x23,0x0d,0xbf,0x79,0x21,0x25,0x1f,0x15,0x17,0x35,0x1b,0xbf,0x75,0x23,0x17,0x35,0x1b,0x17,0x3d,0x2d,0x23,0x25,0x35,0x23,0x17,0xbf,0x6d,0x23,0x39,0xa3,0x83,0xeb,0xeb,0x17,0x0d,0x1f,0x35,0xbf,0x23,0x2d,0x39,0xeb,0x13,0x35,0x23,0x37,0x21,0x1b,0xbf,0xbb,0x59,0x79,0x75,0xbb,0xeb,0x1f,0x1b,0x21,0x37,0x15,0x39,0x17,0xbf,0xbb,0x75,0x17,0x2f,0x35,0x1b,0x23,0x35,0x17,0xbf,0xaf,0x63,0x35,0x17,0x11,0x21,0x1b,0x29,0xbf,0x7d,0x37,0x3d,0x1f,0x17,0x21,0x1b,0xad,0xbb,0xeb,0x1f,0x2f,0x0d,0x41,0x39,0x21,0x23,0x33,0x2d,0x31,0xbf,0x3d,0x15,0x17,0x21,0xeb};

#define HDR "# <Sony Computer Entertainment Inc.>\n\n"
static uint8_t store[16][1024];
static nc_file F[NC_FILES];
static int NF;

static void put(const char *name, const char *txt, int encode)
{
	uint32_t n = (uint32_t)strlen(txt);

	if (encode)
		nc_encode((const uint8_t *)txt, n, store[NF]);
	else
		memcpy(store[NF], txt, n);
	snprintf(F[NF].name, sizeof F[NF].name, "%s", name);
	F[NF].data = store[NF];
	F[NF].len = n;
	NF++;
}

static void folder(void)
{
	NF = 0;
	put("SYS_NET.ICO", "icon bytes", 0);
	put("icon.sys", "PS2D icon", 0);
	put("dev000.dat", "", 0);
	memcpy(store[NF - 1], SONY_DEV, sizeof SONY_DEV);
	F[NF - 1].len = sizeof SONY_DEV;
	put("BWNETCNF", "1,1,ifc000.dat,Setting 1\n2,1,dev000.dat,SCE/Ethernet (Network Adaptor)\n0,1,net001.cnf,Combination2\n"
		       "1,1,ifc001.dat,Setting 2\n0,1,net000.cnf,Combination1\n", 0);
	put("ifc000.dat", "", 0);
	memcpy(store[NF - 1], SONY_IFC, sizeof SONY_IFC);
	F[NF - 1].len = sizeof SONY_IFC;
	put("net000.cnf", HDR "interface \"ifc000.dat + dev000.dat\" \"ifc000.dat\" \"dev000.dat\"\n", 0);
	put("ifc001.dat", HDR "type nic\n-dhcp\naddress \"192.168.1.50\"\nnetmask \"255.255.255.0\"\n"
			  "route add -net 0.0.0.0 gw 192.168.1.1 netmask 0.0.0.0\nnameserver add 107.161.80.126\nwant.prc_nego on\n", 1);
	put("net001.cnf", HDR "interface \"ifc001.dat + dev000.dat\" \"ifc001.dat\" \"dev000.dat\"\n", 0);
}

static const nc_file *of(nc_file *o, int n, const char *name)
{
	int i;

	for (i = 0; i < n; i++)
		if (!strcmp(o[i].name, name))
			return &o[i];
	return NULL;
}

static void txt(const nc_file *f, char *out)
{
	size_t n = strlen(f->name);

	if (n > 4 && !strcmp(f->name + n - 4, ".dat"))
		nc_decode(f->data, f->len, (uint8_t *)out);
	else
		memcpy(out, f->data, f->len);
	out[f->len] = 0;
}

int main(void)
{
	uint8_t b[256];
	char why[160], t[4096];
	nc_cfg cfg, back;
	nc_file out[NC_FILES];
	uint8_t *owned[NC_FILES];
	int nout, nown, i, r, k;

	/* 1. the encoding, against Sony's own bytes, both ways */
	nc_decode(SONY_IFC, sizeof SONY_IFC, b);
	CHECK(!memcmp(b, SONY_IFC_TXT, sizeof SONY_IFC), "decode Sony's ifc000.dat");
	nc_encode((const uint8_t *)SONY_IFC_TXT, sizeof SONY_IFC, b);
	CHECK(!memcmp(b, SONY_IFC, sizeof SONY_IFC), "encode back to Sony's bytes");
	nc_decode(SONY_DEV, sizeof SONY_DEV, b);
	CHECK(!memcmp(b, HDR "type nic\nvendor \"SCE\"\nproduct \"Ethernet (Network Adaptor)\"\nphy_config auto\n", sizeof SONY_DEV),
	      "decode Sony's dev000.dat (odd length)");
	nc_encode(b, sizeof SONY_DEV, b + 128 - 128);
	CHECK(!memcmp(b, SONY_DEV, sizeof SONY_DEV), "odd-length round trip");

	/* 2. ip checks */
	CHECK(nc_ip_ok("193.70.35.100") && nc_ip_ok("0.0.0.0") && !nc_ip_ok("256.1.1.1") && !nc_ip_ok("1.2.3") &&
	      !nc_ip_ok("1.2.3.4.") && !nc_ip_ok("1..2.3") && !nc_ip_ok("a.b.c.d") && !nc_ip_ok("") && !nc_ip_ok("1.2.3.4 "),
	      "nc_ip_ok");

	/* 3. parse */
	folder();
	r = nc_parse(F, NF, &cfg, why, sizeof why);
	CHECK(r == 0 && cfg.n == 2, "parse two combinations");
	CHECK(!strcmp(cfg.c[0].name, "Combination2") && !strcmp(cfg.c[0].ifc, "ifc001.dat") && !strcmp(cfg.c[0].dev, "dev000.dat"),
	      "combination 2 -> ifc001 + dev000");
	CHECK(!cfg.c[0].dhcp && !strcmp(cfg.c[0].addr, "192.168.1.50") && !strcmp(cfg.c[0].mask, "255.255.255.0") &&
	      !strcmp(cfg.c[0].gw, "192.168.1.1") && !strcmp(cfg.c[0].dns1, "107.161.80.126") && !cfg.c[0].dns2[0], "static fields");
	CHECK(cfg.c[1].dhcp && !strcmp(cfg.c[1].dns1, "107.161.80.126") && !cfg.c[1].addr[0], "dhcp + dns fields");

	/* 4. no change -> the very same files, nothing new */
	r = nc_build(F, NF, &cfg, out, &nout, owned, &nown, why, sizeof why);
	CHECK(r == 0 && nout == NF && nown == 0, "unchanged build owns nothing");
	for (i = 0; i < nout && i < NF; i++)
		CHECK(!strcmp(out[i].name, F[i].name) && out[i].data == F[i].data && out[i].len == F[i].len, "unchanged file kept");

	/* 5. edit combination 2 for CoD3 (NetworkMemories): automatic address, their DNS; the unknown line stays */
	cfg.c[0].dhcp = 1;
	snprintf(cfg.c[0].dns1, NC_IP, "193.70.35.100");
	snprintf(cfg.c[0].label, NC_NAME, "CoD3 NetworkMemories");
	r = nc_build(F, NF, &cfg, out, &nout, owned, &nown, why, sizeof why);
	CHECK(r == 0 && nout == NF && nown == 2, "edit: two files change (ifc001 + the index)");
	txt(of(out, nout, "ifc001.dat"), t);
	CHECK(!strcmp(t, HDR "type nic\ndhcp\nnameserver add 193.70.35.100\nwant.prc_nego on\n"), "edited ifc001 text");
	txt(of(out, nout, "BWNETCNF"), t);
	CHECK(strstr(t, "1,1,ifc001.dat,CoD3 NetworkMemories\n") && strstr(t, "0,1,net001.cnf,Combination2\n") &&
	      strstr(t, "0,1,net000.cnf,Combination1\n"), "the label is the connection's name; the combination keeps its");
	CHECK(of(out, nout, "ifc000.dat")->data == of(F, NF, "ifc000.dat")->data &&
	      of(out, nout, "net000.cnf")->data == of(F, NF, "net000.cnf")->data, "other files untouched (same bytes, not copies)");
	r = nc_parse(out, nout, &back, why, sizeof why);
	CHECK(r == 0 && back.c[0].dhcp && !strcmp(back.c[0].dns1, "193.70.35.100") && !strcmp(back.c[0].label, "CoD3 NetworkMemories") &&
	      !strcmp(back.c[0].name, "Combination2"),
	      "edited folder parses back");
	for (i = 0; i < nown; i++)
		free(owned[i]);

	/* 6. add a copy of combination 1 with a new DNS */
	nc_parse(F, NF, &cfg, why, sizeof why);
	r = nc_add_copy(&cfg, 1, "CoD3");
	CHECK(r == 2, "add copy index");
	snprintf(cfg.c[2].dns1, NC_IP, "193.70.35.100");
	r = nc_build(F, NF, &cfg, out, &nout, owned, &nown, why, sizeof why);
	CHECK(r == 0 && nout == NF + 2, "add: two new files");
	CHECK(of(out, nout, "ifc002.dat") && of(out, nout, "net002.cnf"), "new names ifc002 / net002");
	txt(of(out, nout, "ifc002.dat"), t);
	CHECK(!strcmp(t, HDR "type nic\ndhcp\nnameserver add 193.70.35.100\n"), "new ifc text (encoded on the card)");
	txt(of(out, nout, "net002.cnf"), t);
	CHECK(!strcmp(t, HDR "interface \"ifc002.dat + dev000.dat\" \"ifc002.dat\" \"dev000.dat\"\n"), "new net text (plain)");
	CHECK(of(out, nout, "net002.cnf")->data[0] == '#', ".cnf stays plain");
	txt(of(out, nout, "ifc000.dat"), t);
	CHECK(!strcmp(t, SONY_IFC_TXT), "the copied-from connection is unchanged");
	r = nc_parse(out, nout, &back, why, sizeof why);
	CHECK(r == 0 && back.n == 3 && !strcmp(back.c[2].name, "Combination3") && !strcmp(back.c[2].label, "CoD3") &&
	      !strcmp(back.c[2].ifc, "ifc002.dat"), "added: Combination3, labelled CoD3");
	for (i = 0; i < nown; i++)
		free(owned[i]);

	/* 7. delete combination 1: its net and ifc files and both index lines go */
	nc_parse(F, NF, &cfg, why, sizeof why);
	cfg.c[1].deleted = 1;
	r = nc_build(F, NF, &cfg, out, &nout, owned, &nown, why, sizeof why);
	CHECK(r == 0 && nout == NF - 2 && !of(out, nout, "net000.cnf") && !of(out, nout, "ifc000.dat") && of(out, nout, "dev000.dat"),
	      "delete drops net000 + ifc000, keeps the device");
	txt(of(out, nout, "BWNETCNF"), t);
	CHECK(!strstr(t, "net000.cnf") && !strstr(t, "ifc000.dat") && strstr(t, "dev000.dat"), "delete: index lines");
	for (i = 0; i < nown; i++)
		free(owned[i]);

	/* 8. refusals: nothing built */
	nc_parse(F, NF, &cfg, why, sizeof why);
	cfg.c[0].deleted = cfg.c[1].deleted = 1;
	CHECK(nc_build(F, NF, &cfg, out, &nout, owned, &nown, why, sizeof why) < 0 && nout == 0 && nown == 0, "refuses deleting all");
	nc_parse(F, NF, &cfg, why, sizeof why);
	snprintf(cfg.c[0].dns1, NC_IP, "193.70.35");
	CHECK(nc_build(F, NF, &cfg, out, &nout, owned, &nown, why, sizeof why) < 0, "refuses a bad DNS");
	nc_parse(F, NF, &cfg, why, sizeof why);
	snprintf(cfg.c[0].label, NC_NAME, "a,b");
	CHECK(nc_build(F, NF, &cfg, out, &nout, owned, &nown, why, sizeof why) < 0, "refuses a comma in a name");
	nc_parse(F, NF, &cfg, why, sizeof why);
	cfg.c[1].dhcp = 0;
	cfg.c[1].addr[0] = 0;
	CHECK(nc_build(F, NF, &cfg, out, &nout, owned, &nown, why, sizeof why) < 0, "refuses a fixed address with no address");
	nc_parse(F, NF, &cfg, why, sizeof why);
	cfg.c[1].dns1[0] = 0;
	snprintf(cfg.c[1].dns2, NC_IP, "1.1.1.1");
	CHECK(nc_build(F, NF, &cfg, out, &nout, owned, &nown, why, sizeof why) < 0, "refuses DNS 2 without DNS 1");

	/* 8b. 12-08: "Make it the first": its line moves to the top of the index, nothing else changes */
	nc_parse(F, NF, &cfg, why, sizeof why);
	CHECK(cfg.top == -1, "parse: no top");
	cfg.top = 1;	/* Combination1 (net000), second in the index */
	r = nc_build(F, NF, &cfg, out, &nout, owned, &nown, why, sizeof why);
	txt(of(out, nout, "BWNETCNF"), t);
	CHECK(r == 0 && nown == 1 && !strcmp(t, "0,1,net000.cnf,Combination1\n1,1,ifc000.dat,Setting 1\n2,1,dev000.dat,SCE/Ethernet (Network Adaptor)\n"
		"0,1,net001.cnf,Combination2\n1,1,ifc001.dat,Setting 2\n"), "top: net000 first, the rest in order");
	r = nc_parse(out, nout, &back, why, sizeof why);
	CHECK(r == 0 && !strcmp(back.c[0].name, "Combination1"), "top: parses back first");
	for (i = 0; i < nown; i++)
		free(owned[i]);
	nc_parse(F, NF, &cfg, why, sizeof why);
	k = nc_add_copy(&cfg, 0, "CoD");
	cfg.top = k;
	r = nc_build(F, NF, &cfg, out, &nout, owned, &nown, why, sizeof why);
	txt(of(out, nout, "BWNETCNF"), t);
	CHECK(r == 0 && !strncmp(t, "0,1,net002.cnf,Combination3\n", 28), "top: a NEW setting first");
	for (i = 0; i < nown; i++)
		free(owned[i]);

	/* 8c. 12-08 (CoD3 did not offer a setting named "CoD"): any name not Combination1..6 gets the lowest free one;
	 * the 7th setting is refused */
	nc_parse(F, NF, &cfg, why, sizeof why);
	snprintf(cfg.c[0].name, NC_NAME, "CoD");			/* was Combination2 */
	r = nc_build(F, NF, &cfg, out, &nout, owned, &nown, why, sizeof why);
	txt(of(out, nout, "BWNETCNF"), t);
	CHECK(r == 0 && strstr(t, "0,1,net001.cnf,Combination2\n"), "CoD -> Combination2 (the free one)");
	for (i = 0; i < nown; i++)
		free(owned[i]);
	nc_parse(F, NF, &cfg, why, sizeof why);
	snprintf(cfg.c[0].name, NC_NAME, "Combination1");		/* a duplicate */
	r = nc_build(F, NF, &cfg, out, &nout, owned, &nown, why, sizeof why);
	txt(of(out, nout, "BWNETCNF"), t);
	CHECK(r == 0 && strstr(t, "0,1,net001.cnf,Combination1\n") && strstr(t, "0,1,net000.cnf,Combination2\n"),
	      "a duplicate: the first keeps it, the other gets the free one");
	for (i = 0; i < nown; i++)
		free(owned[i]);
	nc_parse(F, NF, &cfg, why, sizeof why);
	for (i = 0; i < 4; i++)
		CHECK(nc_add_copy(&cfg, 0, "x") >= 0, "adds up to six");
	CHECK(nc_add_copy(&cfg, 0, "x") < 0, "a seventh is refused");
	r = nc_build(F, NF, &cfg, out, &nout, owned, &nown, why, sizeof why);
	r = r || nc_parse(out, nout, &back, why, sizeof why);
	CHECK(r == 0 && back.n == 6, "six written and read back");
	for (k = 0; !r && k < back.n; k++)
	{
		char want[32];
		int m, found = 0;

		snprintf(want, sizeof want, "Combination%d", k + 1);
		for (m = 0; m < back.n; m++)
			found |= !strcmp(back.c[m].name, want);
		CHECK(found, "Combination1..6 each once");
	}
	for (i = 0; i < nown; i++)
		free(owned[i]);

	/* 9. automatic DNS: no nameserver line */
	nc_parse(F, NF, &cfg, why, sizeof why);
	cfg.c[1].dns1[0] = 0;
	r = nc_build(F, NF, &cfg, out, &nout, owned, &nown, why, sizeof why);
	txt(of(out, nout, "ifc000.dat"), t);
	CHECK(r == 0 && !strcmp(t, HDR "type nic\ndhcp\n"), "automatic DNS writes no nameserver");
	for (i = 0; i < nown; i++)
		free(owned[i]);

	printf(fails ? "netcnf_test: %d FAILED\n" : "netcnf_test: ok\n", fails);
	return fails ? 1 : 0;
}
