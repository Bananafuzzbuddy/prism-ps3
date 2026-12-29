/* The pure gather core (src/cht_apply.c), on the PC. Run by cht_apply_test.sh. Exit code = failures. */
#include "cht_apply.h"
#include "pnach.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, fails, why, sk;
static char out[CA_BODY], big[400000];
static void ok(const char *w, int g) { checks++; if (!g) fails++; printf("%s %s\n", g ? "PASS" : "FAIL", w); }

#define SER "SLUS_212.43"
#define PN "SLUS-21243_01B2FA7F.pnach"
static const char *CHT = "Infinite Health\n0019A3C0 00000001\nMoon Jump\n0019A3C4 00000002\n";
/* place 0 = once, place 1 = every frame */
static const char *PNA = "[Wide]\npatch=0,EE,20123450,extended,00000063\npatch=1,EE,20123460,extended,00000064\n";

static int go(const char *key, const char *picks, const char *src, const char *serial)
{
	why = sk = -1;
	memset(out, 0, sizeof out);
	return cht_apply_build(key, picks, picks ? (int)strlen(picks) : 0, src, src ? (int)strlen(src) : 0, serial, out, sizeof out, &sk, &why);
}
static int none(int n, int w) { return n == 0 && why == w; }
static int at(const char *s) { char *p = strstr(out, s); return p ? (int)(p - out) : -1; }

int main(void)
{
	const char *C = SER ".cht", *cp = SER ".cht\n0\tInfinite Health\n";
	const char *pp = PN "\n@crc 01B2FA7F\n@wait 00100000 27BD8000\n@wait 00100008 03E00008\n0\tWide\n";
	int n, i, k;

	ok("no key", none(go(0, cp, CHT, SER), CA_NOKEY) && none(go("", cp, CHT, SER), CA_NOKEY));
	ok("no picks file", none(go(C, 0, CHT, SER), CA_NOPICKS));
	ok("line 1 is another file", none(go(C, "other.cht\n0\tInfinite Health\n", CHT, SER), CA_NAMEDIFF));
	ok("line 1 only starts like it", none(go(C, SER ".chtx\n0\tInfinite Health\n", CHT, SER), CA_NAMEDIFF));
	ok("line 1 is only its start", none(go(C, SER "\n0\tInfinite Health\n", CHT, SER), CA_NAMEDIFF));
	ok("source gone", none(go(C, cp, 0, SER), CA_NOSRC));
	ok("no serial", none(go(C, cp, CHT, ""), CA_NOSERIAL));
	ok("nothing on", none(go(C, SER ".cht\n", CHT, SER), CA_NONEON));
	ok("neither .cht nor .pnach", none(go("a.txt", "a.txt\n0\tInfinite Health\n", CHT, SER), CA_BADSRC));

	n = go(C, cp, CHT, SER);
	ok("a .cht applies", n > 0 && why == CA_OK && sk == 0 && n == (int)strlen(out));
	ok("only the picked cheat is in it", at("0019A3C0 00000001") > 0 && at("0019A3C4") < 0);
	ok("CRLF picks", go(C, SER ".cht\r\n0\tInfinite Health\r\n", CHT, SER) > 0);
	ok("a .cht of another game", none(go("SLUS_207.65.cht", "SLUS_207.65.cht\n0\tInfinite Health\n", CHT, SER), CA_NOMATCH));
	ok("a longer serial is another game", none(go("SLUS_212.431.cht", "SLUS_212.431.cht\n0\tInfinite Health\n", CHT, SER), CA_NOMATCH));
	snprintf(big, sizeof big, "\"Game /ID SLUS-21243\"\n%s", CHT);
	ok("free name, right /ID", go("my.cht", "my.cht\n0\tInfinite Health\n", big, SER) > 0);
	snprintf(big, sizeof big, "\"Game /ID SLUS-20765\"\n%s", CHT);
	ok("free name, wrong /ID", none(go("my.cht", "my.cht\n0\tInfinite Health\n", big, SER), CA_NOMATCH));
	snprintf(big, sizeof big, "%s20123456 00000063\n", CHT);
	n = go(C, SER ".cht\n0\tInfinite Health\n0\tMoon Jump\n", big, SER);
	ok("a cheat the engine cannot run is counted", n > 0 && sk == 1);

	n = go(PN, pp, PNA, SER);
	ok("a .pnach applies", n > 0 && why == CA_OK);
	ok("both wait words come before any code", at("@wait 00100000 27BD8000") > 0 && at("@wait 00100008 03E00008") > 0
		&& at("@wait 00100008") < at("20123450") && at("@wait 00100008") < at("20123460"));
	ok("the wait lines are under this game's header", out[0] == '"' && at(SER) > 0 && at(SER) < at("@wait"));
	ok("the once line is after @once", at("@once") > 0 && at("@once") < at("20123450"));
	ok(".pnach, no wait words", none(go(PN, PN "\n@crc 01B2FA7F\n0\tWide\n", PNA, SER), CA_NOWAIT));
	ok(".pnach, no @crc", none(go(PN, PN "\n@wait 00100000 27BD8000\n0\tWide\n", PNA, SER), CA_NOMATCH));
	ok("no @crc is not checksum 0", none(go("SLUS-21243_00000000.pnach", "SLUS-21243_00000000.pnach\n@wait 00100000 27BD8000\n0\tWide\n", PNA, SER), CA_NOMATCH));
	ok(".pnach, other program", none(go(PN, PN "\n@crc 01B2FA7E\n@wait 00100000 27BD8000\n0\tWide\n", PNA, SER), CA_NOMATCH));
	ok("bad wait word", none(go(PN, PN "\n@crc 01B2FA7F\n@wait 0010000G 27BD8000\n0\tWide\n", PNA, SER), CA_NOWAIT));
	ok("wait word not aligned", none(go(PN, PN "\n@crc 01B2FA7F\n@wait 00100002 27BD8000\n0\tWide\n", PNA, SER), CA_NOWAIT));
	ok("wait word past 32 MB", none(go(PN, PN "\n@crc 01B2FA7F\n@wait 02000000 27BD8000\n0\tWide\n", PNA, SER), CA_NOWAIT));
	ok("five wait words", none(go(PN, PN "\n@crc 01B2FA7F\n@wait 00100000 00000001\n@wait 00100000 00000001\n@wait 00100000 00000001\n@wait 00100000 00000001\n@wait 00100000 00000001\n0\tWide\n", PNA, SER), CA_NOWAIT));

	for (k = 1024; k <= 1025; k++)
	{
		int o = sprintf(big, "Big\n");

		for (i = 0; i < k; i++)
			o += sprintf(big + o, "%08X 00000001\n", 0x100000 + i);
		n = go(C, SER ".cht\n0\tBig\n", big, SER);
		ok(k == 1024 ? "1024 lines fit the module" : "1025 lines are refused whole", k == 1024 ? n > 0 && n < CA_BODY : none(n, CA_TOOBIG));
	}
	why = 0;
	ok("no room is a refusal", cht_apply_build(C, cp, (int)strlen(cp), CHT, (int)strlen(CHT), SER, out, 30, &sk, &why) == 0 && why == CA_TOOBIG);

	printf("\n%d checks, %d failed\n", checks, fails);
	return fails;
}
