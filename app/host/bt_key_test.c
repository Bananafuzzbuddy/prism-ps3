/* src/bt_key.c on the PC. Synthetic registries always; with args "<xRegistry.sys> <key made by make_bt_key.py>" ...
 * also the real copies, compared BYTE FOR BYTE with the PC script's file. Prints verdicts and counts only, never a key
 * or an address. Run by host/bt_key.sh. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bt_key.h"

static int checks, fails;
static void ok(const char *what, int good) { checks++; fails += !good; printf("%s %s\n", good ? "PASS" : "FAIL", what); }

static uint8_t reg[0x20000];
static size_t at;

static void name(size_t off, const char *s) { memcpy(reg + off, s, strlen(s)); }
/* one data record: id, value of len bytes made by fill */
static void rec(uint16_t flags, uint16_t id, int len, int used, int lenbyte, int keyfill)
{
	uint8_t *p = reg + at, *v = p + 9;
	int i;

	p[0] = (uint8_t)(flags >> 8); p[1] = (uint8_t)flags; p[2] = (uint8_t)(id >> 8); p[3] = (uint8_t)id;
	p[6] = (uint8_t)(len >> 8); p[7] = (uint8_t)len;
	for (i = 0; i < len; i++) v[i] = (uint8_t)(0x40 + i);
	if (len >= 30)
	{
		v[12] = (uint8_t)used; v[13] = (uint8_t)lenbyte;
		for (i = 14; i < 30; i++) v[i] = (uint8_t)(keyfill < 0 ? 0 : keyfill + i);
	}
	at += 9 + (size_t)len + 1;
}
static void reset(void) { memset(reg, 0, sizeof reg); at = 0x10004; }
static uint16_t id_of(size_t off) { return (uint16_t)(off - 5 - 0x10); }

static size_t slurp(const char *p, uint8_t *b, size_t max)
{
	FILE *f = fopen(p, "rb");
	size_t n = f ? fread(b, 1, max, f) : 0;

	if (f) fclose(f);
	return n;
}

int main(int argc, char **argv)
{
	uint8_t out[BT_KEY_BYTES + 8];
	int r, found, i;

	reset();
	r = bt_key_make(reg, sizeof reg, out, sizeof out, &found);
	ok("no names, no records: 0, nothing to write", r == 0 && found == 0);

	reset();
	name(0x200, "/setting/bt/hid0/linkkey");
	name(0x300, "/setting/bt/hid1/linkkey");
	name(0x400, "/setting/bt/hid12/linkkey");
	name(0x500, "/setting/bt/hid2/name");
	rec(1, id_of(0x500), 40, 1, 0x10, 1);		/* another setting: not a key */
	rec(1, id_of(0x200), 40, 1, 0x10, 0x10);	/* key 1 */
	rec(1, id_of(0x300), 40, 0, 0x10, 0x20);	/* not in use (+12 != 1) */
	rec(1, id_of(0x300), 40, 1, 0x0f, 0x20);	/* wrong length byte */
	rec(1, id_of(0x300), 40, 1, 0x10, -1);		/* all-zero key */
	rec(1, id_of(0x400), 28, 1, 0x10, 0x30);	/* too short */
	rec(1, id_of(0x400), 46, 1, 0x10, 0x30);	/* key 2 (hid12: two digits) */
	rec(0xAABB, 0, 0, 0, 0, 0);
	rec(1, id_of(0x300), 40, 1, 0x10, 0x50);	/* after the end mark: ignored */
	r = bt_key_make(reg, sizeof reg, out, sizeof out, &found);
	ok("two good keys out of eight records", r == 12 + 48 && found == 2);
	ok("header PRISMBT1 + count 2", !memcmp(out, "PRISMBT1\0\0\0\2", 12));
	ok("first: BD_ADDR_T from +4..+11 and the key from +14..+29", out[12] == 0x44 && out[19] == 0x4b && out[20] == 0x10 + 14 && out[35] == 0x10 + 29);
	ok("second: the hid12 key", out[36 + 8] == 0x30 + 14);
	r = bt_key_make(reg, sizeof reg, out, 12 + 24, &found);
	ok("an out buffer too small for both: refused (-1)", r == -1);

	reset();
	for (i = 0; i < 6; i++)
	{
		char s[40];

		snprintf(s, sizeof s, "/setting/bt/hid%d/linkkey", i);
		name(0x200 + 0x40 * (size_t)i, s);
		rec(1, id_of(0x200 + 0x40 * (size_t)i), 40, 1, 0x10, i + 1);
	}
	r = bt_key_make(reg, sizeof reg, out, sizeof out, &found);
	ok("six keys: four stored, count byte 4 (the PC script wrote 6 here)", r == 12 + 96 && out[11] == 4 && found == 6);

	reset();
	name(0x200, "/setting/bt/hid0/linkkey");
	at = sizeof reg - 20;	/* a record whose value runs past the end */
	rec(1, id_of(0x200), 0, 0, 0, 0);
	reg[sizeof reg - 20 + 7] = 40;
	r = bt_key_make(reg, sizeof reg, out, sizeof out, &found);
	ok("a record cut off by the end of the file: no read past it, nothing found", r == 0);

	reset();
	name(0xFFF0, "/setting/bt/hid0/linkkey");	/* runs past the 64 KB name table */
	r = bt_key_make(reg, sizeof reg, out, sizeof out, &found);
	ok("a name cut by the end of the name table is not taken", r == 0);
	ok("NULL registry refused", bt_key_make(NULL, 10, out, sizeof out, NULL) == -1);

	/* 12-13: the controller list (bt_ctl_list) */
	{
		uint8_t list[BT_CTL_BYTES];
		static const uint8_t z[8];
		int u, j;

		reset();
		name(0x200, "/setting/bt/controller1/linkkey");
		name(0x240, "/setting/bt/controller2/linkkey");
		name(0x280, "/setting/bt/controller3/linkkey");
		name(0x2C0, "/setting/bt/controller17/linkkey");
		name(0x300, "/setting/bt/hid1/linkkey");
		name(0x340, "/setting/bt/hid2/linkkey");
		name(0x380, "/setting/bt/hid3/linkkey");
		rec(1, id_of(0x200), 40, 0, 0, -1);		/* controller1: +12 = 0 as on the console, still listed */
		rec(1, id_of(0x280), 40, 0, 0, -1);		/* controller3 (controller2 has no record): slot 2, slot 1 empty */
		reg[at - 41 + 4 + 2] = 0x99;			/* make controller3's address differ from controller1's */
		rec(1, id_of(0x2C0), 40, 0, 0, -1);		/* controller17: past 16 slots, ignored */
		rec(1, id_of(0x240), 0, 0, 0, 0);		/* controller2: an empty record */
		rec(1, id_of(0x300), 40, 1, 0x10, 0x10);	/* hid1: paired, a new address -> the first free slot (1) */
		reg[at - 41 + 5] = 0xAA;
		rec(1, id_of(0x340), 40, 1, 0x10, 0x20);	/* hid2: paired, the SAME address as hid1 -> not twice */
		reg[at - 41 + 5] = 0xAA;
		rec(1, id_of(0x380), 40, 0, 0x10, 0x30);	/* hid3: not in use -> not listed */
		reg[at - 41 + 5] = 0xBB;
		u = bt_ctl_list(reg, sizeof reg, list);
		ok("ctl: controllerN -> slot N-1 (+4..+11), the empty / missing controller2 slot taken by the paired DS4",
			u == 3 && list[0 * 8 + 1] == 0x45 && list[2 * 8 + 2] == 0x99 && list[1 * 8 + 1] == 0xAA);
		ok("ctl: a DS4 already listed is not listed twice; an unpaired hid is not listed; controller17 ignored", u == 3);
		for (j = 3; j < 16 && !memcmp(list + 8 * j, z, 8); j++)
			;
		ok("ctl: slots 3..15 empty", j == 16);
		ok("ctl: NULL refused", bt_ctl_list(NULL, 1, list) == -1);
	}

	/* the real copies, against the PC script: byte for byte, no key shown */
	for (i = 1; i + 1 < argc; i += 2)
	{
		static uint8_t real[0x80000], want[256];
		size_t n = slurp(argv[i], real, sizeof real), wn = slurp(argv[i + 1], want, sizeof want);
		char what[160];

		r = bt_key_make(real, n, out, sizeof out, &found);
		snprintf(what, sizeof what, "real registry %d: same bytes as make_bt_key.py (%d key(s), %d bytes)", (i + 1) / 2, found, r);
		ok(what, n > 0 && found <= 4 && r > 0 && (size_t)r == wn && !memcmp(out, want, wn));
	}
	memset(out, 0, sizeof out);
	printf("bt_key: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
