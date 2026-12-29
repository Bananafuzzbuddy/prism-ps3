/* filesrc_core.c on the PC: the file asked for a game, the path asked, what may be kept. Exit code = failures. */
#include <stdio.h>
#include <string.h>
#include "filesrc_core.h"
#include "pn_fetch_core.h"
#include "cht_apply.h"
#include "pnach.h"
static int checks, fails;
static void ok(const char *w, int g) { checks++; if (!g) fails++; printf("%s %s\n", g ? "PASS" : "FAIL", w); }
static int name(int kind, const char *serial, unsigned crc, const char *want) { char o[FS_NAME]; int k = fs_file_name(kind, serial, crc, o, sizeof o); return k == (int)strlen(want) && !strcmp(o, want); }
static int nok(const char *serial) { char o[FS_NAME]; return fs_file_name(FS_PATCH, serial, 1, o, sizeof o) == -1 && fs_file_name(FS_CHEAT, serial, 1, o, sizeof o) == -1; }
#define CHT "Infinite Health\n0019A3C0 00000001\nMoon Jump\n0019A3C4 00000002\n"
#define PNACH "gametitle=Some Game\n\n[Widescreen 16:9]\nauthor=someone\npatch=1,EE,0019A3C0,word,00000001\n"
static int ac(const char *s) { return fs_accept(FS_CHEAT, s, (int)strlen(s)); }
static int ap(const char *s) { return fs_accept(FS_PATCH, s, (int)strlen(s)); }
/* under pn_accept's own size limit the patch rule is pn_accept's */
static int agree(const char *s) { int n = (int)strlen(s); return (fs_accept(FS_PATCH, s, n) == FS_OK) == (pn_accept(s, n) == 0); }
int main(void)
{
	static char big[FS_BODY_MAX + 200];
	char o[300]; cs_addr a; int i, k;

	ok("a patch file's name: the serial without its marks, the program's checksum in 8 capitals", name(FS_PATCH, "SLUS_212.43", 0x01B2FA7F, "SLUS-21243_01B2FA7F.pnach"));
	ok("a small checksum keeps its zeros", name(FS_PATCH, "SCES_500.01", 0xabc, "SCES-50001_00000ABC.pnach"));
	ok("a cheat file's name: the serial as it is", name(FS_CHEAT, "SLUS_212.43", 0x01B2FA7F, "SLUS_212.43.cht"));
	fs_file_name(FS_PATCH, "SLUS_212.43", 0x01B2FA7F, o, sizeof o);
	ok("the pick screen takes that patch name for this game and program, and not for another", pn_file_matches(o, "SLUS_212.43", 0x01B2FA7F) && !pn_file_matches(o, "SLUS_212.43", 0x01B2FA7E) && !pn_file_matches(o, "SLUS_212.44", 0x01B2FA7F));
	fs_file_name(FS_CHEAT, "SLUS_212.43", 0, o, sizeof o);
	ok("the pick screen takes that cheat name for this game", cht_name_serial(o, "SLUS_212.43") && !cht_name_serial(o, "SLUS_212.44"));
	ok("no serial, a short one, a long one", nok("") && nok("SLUS_212.4") && nok("SLUS_212.433"));
	ok("small letters, other marks", nok("slus_212.43") && nok("SLUS-212.43") && nok("SLUS_212_43") && nok("SLUS_21A.43"));
	ok("nothing that walks in a path or an address", nok("../../a.cht") && nok("SLUS_2/2.43") && nok("SLUS_212.4?") && nok("SLU\\_212.43") && nok("SLUS_212.4 "));
	ok("a place too small", fs_file_name(FS_PATCH, "SLUS_212.43", 1, o, 25) == -2 && fs_file_name(FS_PATCH, "SLUS_212.43", 1, o, 26) == 25 && fs_file_name(FS_CHEAT, "SLUS_212.43", 1, o, 15) == -2 && fs_file_name(FS_CHEAT, "SLUS_212.43", 1, o, 16) == 15);

	ok("a folder", !cs_parse("example.com/ps2/patches", &a) && fs_request(&a, "SLUS-21243_01B2FA7F.pnach", o, sizeof o) == 38 && !strcmp(o, "/ps2/patches/SLUS-21243_01B2FA7F.pnach"));
	ok("a question", !cs_parse("example.com/get?k=1&f=", &a) && fs_request(&a, "SLUS_212.43.cht", o, sizeof o) > 0 && !strcmp(o, "/get?k=1&f=SLUS_212.43.cht"));
	ok("a bare host", !cs_parse("example.com", &a) && fs_request(&a, "SLUS_212.43.cht", o, sizeof o) > 0 && !strcmp(o, "/SLUS_212.43.cht"));
	ok("it does not fit: said, not cut", !cs_parse("example.com/abc", &a) && fs_request(&a, "SLUS_212.43.cht", o, 20) == -1 && fs_request(&a, "SLUS_212.43.cht", o, 21) == 20);
	strcpy(o, "a.com/"); memset(o + 6, 'p', 174); o[180] = 0;
	ok("the longest address with the longest name fits the request", !cs_parse(o, &a) && fs_request(&a, "SLUS-21243_01B2FA7F.pnach", big, CS_TEXT + FS_NAME + 8) > 0);

	ok("a cheat file", ac(CHT) == FS_OK && ac("\"Game /ID SLUS-21243\"\r\n" CHT) == FS_OK);
	ok("no bytes", fs_accept(FS_CHEAT, "", 0) == FS_BLANK && fs_accept(FS_CHEAT, NULL, 5) == FS_BLANK && fs_accept(FS_PATCH, "", 0) == FS_BLANK && fs_accept(FS_PATCH, NULL, 5) == FS_BLANK);
	ok("a list without a code, plain words: nothing usable, not a failure", ac("Infinite Health\n") == FS_EMPTY && ac("just some words\nand more\n") == FS_EMPTY && ac(PNACH) == FS_EMPTY);
	ok("a web page, GitHub's not found", ac("<!DOCTYPE html><html>0019A3C0 00000001</html>") == FS_NOT && ac("  \n<html>") == FS_NOT && ac("404: Not Found") == FS_NOT);
	ok("a NUL, another control byte", fs_accept(FS_CHEAT, "Name\n0019A3C0 00000001\n\0", 24) == FS_NOT && ac("Name\n0019A3C0 00000001\n\x01") == FS_NOT);
	ok("a cheat file with CRLF, letters over 0x7F and a byte order mark", ac("\xEF\xBB\xBF" "Vie infinie \xC3\xA9\r\n0019A3C0 00000001\r\n") == FS_OK);
	memset(big, 0, sizeof big); for (i = 0, k = snprintf(big, sizeof big, "Name\n"); k < FS_BODY_MAX - 18; i++) k += snprintf(big + k, sizeof big - (size_t)k, "0019A3C0 %08X\n", i % 7);
	ok("a big one that fits is judged by its text; one byte over the limit is too big", k <= FS_BODY_MAX && fs_accept(FS_CHEAT, big, k) != FS_BIG && fs_accept(FS_CHEAT, big, FS_BODY_MAX + 1) == FS_BIG);
	ok("an encrypted list is not taken", ac("Health\nF1A2B3C4 D5E6F708\nAmmo\nE9A8B7C6 D5C4B3A2\nLives\nFAFBFCFD FEFF0102\n") != FS_OK);

	ok("a patch file", ap(PNACH) == FS_OK && ap("\n  patch=1,EE,0019A3C0,word,00000001\n") == FS_OK);
	ok("titles only, picture settings only, a patch line in a comment, a cheat file: nothing usable, not a failure",
	   ap("gametitle=Some Game\n[Widescreen 16:9]\n") == FS_EMPTY && ap("gsaspectratio=16:9\ngsinterlacemode=1\n") == FS_EMPTY && ap("gametitle=x\n[a]\n// patch=1\n") == FS_EMPTY && ap(CHT) == FS_EMPTY);
	ok("a web page, GitHub's not found", ap("<html>patch=1</html>") == FS_NOT && ap("404: Not Found") == FS_NOT && ap("\n  <!DOCTYPE html><html>patch=1") == FS_NOT);
	ok("a NUL, another control byte", fs_accept(FS_PATCH, PNACH "\0", (int)sizeof PNACH) == FS_NOT && ap(PNACH "\x02") == FS_NOT);
	ok("a patch file with CRLF, letters over 0x7F and a byte order mark", ap("\xEF\xBB\xBFgametitle=Caf\xC3\xA9\r\n[60 FPS]\r\npatch=1,EE,0019A3C0,word,00000001\r\n") == FS_OK);
	memset(big, ' ', sizeof big); memcpy(big, PNACH, sizeof PNACH - 1);
	ok("the largest file known (79,392 bytes) is taken; the limit is the pick screen's", fs_accept(FS_PATCH, big, 79392) == FS_OK && fs_accept(FS_PATCH, big, FS_BODY_MAX) == FS_OK && fs_accept(FS_PATCH, big, FS_BODY_MAX + 1) == FS_BIG && FS_BODY_MAX == 240 * 1024 - 1);
	ok("under the older limit the patch rule is pn_accept's", agree(PNACH) && agree("gametitle=x\n[a]\n// patch=1\n") && agree("gametitle=x\r\npatch=1\r\n") && agree("<html>patch=1</html>") && agree("404: Not Found") && agree("patch=1\x01") && agree(CHT) && agree("gametitle=x\n[a]\n  patch=1,EE,0,word,0\n") && agree(" "));

	ok("words for every answer but a good one", !fs_why(FS_PATCH, FS_OK) && !fs_why(FS_CHEAT, FS_OK));
	for (i = FS_BLANK, k = 1; i <= FS_ENCRYPTED; i++) k &= fs_why(FS_PATCH, i) && fs_why(FS_CHEAT, i) && strlen(fs_why(FS_PATCH, i)) < 120 && strlen(fs_why(FS_CHEAT, i)) < 120;
	ok("each has words, short enough for the message box with its ending", k);
	ok("the words say which", strstr(fs_why(FS_PATCH, FS_BIG), "too big") && strstr(fs_why(FS_PATCH, FS_NOT), "not a patch file") && strstr(fs_why(FS_CHEAT, FS_NOT), "not a cheat file") && strstr(fs_why(FS_PATCH, FS_EMPTY), "no patch line") && strstr(fs_why(FS_CHEAT, FS_EMPTY), "no cheat code") && strstr(fs_why(FS_CHEAT, FS_ENCRYPTED), "encrypted") && strstr(fs_why(FS_CHEAT, FS_BLANK), "empty answer"));
	printf("\n%d checks, %d failed\n", checks, fails);
	return fails;
}
