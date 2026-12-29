/* cfgsrc_core.c and typebox.c's keys, on the PC. Exit code = failures. */
#include <stdio.h>
#include <string.h>
#include "cfgsrc_core.h"
#include "typebox.h"
#include <ppu-types.h>
#include "screens.h"
static int checks, fails;
static void ok(const char *w, int g) { checks++; if (!g) fails++; printf("%s %s\n", g ? "PASS" : "FAIL", w); }
static cs_addr A;
static int good(const char *t, const char *host, const char *req) { char r[300]; if (cs_parse(t, &A)) return 0; cs_request(&A, "SLUS_212.43", r, sizeof r); return !strcmp(A.host, host) && !strcmp(r, req); }
static int bad(const char *t) { const char *w = cs_parse(t, &A); return w && w[0]; }
int main(void)
{
	static unsigned char b[5000];
	char o[300]; typebox_t t; int i, n, seen[128] = { 0 };

	ok("a folder", good("example.com/ps2/configs", "example.com", "/ps2/configs/SLUS_212.43.CONFIG"));
	ok("with https:// and a slash at the end", good("https://Example.COM/a/", "example.com", "/a/SLUS_212.43.CONFIG") && good("HTTPS://example.com/a/", "example.com", "/a/SLUS_212.43.CONFIG"));
	ok("a bare host", good("example.com", "example.com", "/SLUS_212.43.CONFIG"));
	ok("the path keeps its capitals", good("raw.githubusercontent.com/U/R/main/CUSTOM", "raw.githubusercontent.com", "/U/R/main/CUSTOM/SLUS_212.43.CONFIG"));
	ok("a question", good("a-b.example.com/get?k=1&id=", "a-b.example.com", "/get?k=1&id=SLUS_212.43.CONFIG"));
	ok("@ in a path", good("cdn.example.com/gh/u/r@main/CUSTOM", "cdn.example.com", "/gh/u/r@main/CUSTOM/SLUS_212.43.CONFIG"));
	ok("a question that has no place for the serial", bad("example.com/get?id") && bad("example.com/get?id=3"));
	ok("not http, not another kind", bad("http://example.com/") && bad("ftp://example.com/") && bad("https://"));
	ok("http:// is told what to do", cs_parse("http://example.com/", &A) && strstr(cs_parse("HTTP://example.com/", &A), "Prism only uses https") && strstr(cs_parse("http://example.com/", &A), "without http://"));
	ok("another kind too", strstr(cs_parse("ftp://example.com/", &A), "Prism only uses https") != NULL);
	ok("nothing", bad("") && bad("/a"));
	ok("no name and password, no port", bad("u:p@example.com/") && bad("example.com:8443/a"));
	ok("no blanks, line ends, '#', '\\', other letters", bad("example.com/a b") && bad("example.com/a\r\nX: y") && bad("example.com/#a") && bad("example.com/a\\b") && bad("example.com/\xc3\xa4"));
	ok("no way up", bad("example.com/a/../b") && bad("example.com/.."));
	ok("a host needs a dot, and none at an end", bad("localhost/a") && bad(".example.com/") && bad("example.com./") && bad("exa..mple.com/"));
	memset(o, 'a', 60); strcpy(o + 60, ".com"); ok("a host over 63", bad(o)); strcpy(o + 59, ".com"); ok("a host of 63", !bad(o));
	strcpy(o, "a.com/"); memset(o + 6, 'p', 174); o[180] = 0; ok("180 fits", !bad(o)); o[180] = 'p'; o[181] = 0; ok("181 does not", bad(o));
	ok("address file: comment, blank, line", cs_file_line("# mine\r\n\r\n  example.com/x  \r\nb.com\n", o, sizeof o) && !strcmp(o, "example.com/x"));
	ok("address file: nothing in it", !cs_file_line("# a\n\n", o, sizeof o) && !cs_file_line("", o, sizeof o));
	memcpy(b, "\x3d\0\0\0", 4); ok("a config", !cs_accept(b, 68) && !cs_accept(b, 4096));
	ok("too big, empty, too short", cs_accept(b, 4097) && cs_accept(b, 0) && cs_accept(b, 7));
	b[0] = 0x0a; ok("the other start", !cs_accept(b, 212));
	ok("a web page, a text, another file", cs_accept((const unsigned char *)"<!DOCTYPE html><html>", 21) && cs_accept((const unsigned char *)"404: Not Found", 14) && cs_accept((const unsigned char *)"PS2\0\1\0\1\0\1\0", 10));
	ok("another number at the start", cs_accept((const unsigned char *)"\x3c\0\0\0\1\0\0\0", 8) != NULL);
	b[1] = 1; ok("the whole start counts", cs_accept(b, 212) != NULL);

	memset(&t, 0, sizeof t); t.cap = 40;
	for (i = 0; i < TB_ROWS; i++) for (n = 0; n < TB_COLS; n++) { t.row = i; t.col = n; if (tb_char(&t, i, n) >= 'a' && tb_char(&t, i, n) <= 'z') tb_press(&t, PAD_CROSS); }
	ok("the letters stand as on a keyboard", !strcmp(t.s, "qwertyuiopasdfghjklzxcvbnm"));
	for (n = i = 0; i < 10; i++) n += tb_char(&t, 0, i) == "1234567890"[i];
	ok("the digits too, over them", n == 10 && tb_char(&t, 1, 0) == 'q' && tb_char(&t, 2, 0) == 'a' && tb_char(&t, 3, 0) == 'z');
	{	/* held keys: at once, again after 0.4 s, then every 0.09 s (main.c's lists) */
		tb_rep h = { 0, 0 }; const u64 s = TB_HZ; u64 c = 5 * s; int k;
		ok("a new press counts at once", tb_held(&h, PAD_RIGHT, 0, c) == PAD_RIGHT);
		ok("not before 0.4 s", !tb_held(&h, PAD_RIGHT, PAD_RIGHT, c + s * 39 / 100) && tb_held(&h, PAD_RIGHT, PAD_RIGHT, c + s * 4 / 10) == PAD_RIGHT);
		c += s * 4 / 10; ok("then every 0.09 s", !tb_held(&h, PAD_RIGHT, PAD_RIGHT, c + s * 8 / 100) && tb_held(&h, PAD_RIGHT, PAD_RIGHT, c + s * 9 / 100) == PAD_RIGHT);
		c += s; ok("another key starts over", tb_held(&h, PAD_DOWN, PAD_RIGHT, c) == PAD_DOWN && !tb_held(&h, PAD_DOWN, PAD_DOWN, c + s * 2 / 10));
		c += s; tb_held(&h, 0, PAD_DOWN, c); ok("let go: none", !tb_held(&h, 0, 0, c + s));
		c += 2 * s; tb_held(&h, PAD_SQUARE, 0, c); ok("Square repeats", tb_held(&h, PAD_SQUARE, PAD_SQUARE, c + s / 2) == PAD_SQUARE);
		for (k = i = 0; i < 5; i++) { static const unsigned one[5] = { PAD_CROSS, PAD_CIRCLE, PAD_START, PAD_L1, PAD_TRIANGLE }; c += 2 * s; tb_held(&h, one[i], 0, c); k += tb_held(&h, one[i], one[i], c + s) != 0; }
		ok("X, Circle, START, L1 do not", !k);
		c += 2 * s; tb_held(&h, PAD_CROSS | PAD_LEFT, 0, c); ok("X held with an arrow types once", tb_held(&h, PAD_CROSS | PAD_LEFT, PAD_CROSS | PAD_LEFT, c + s) == PAD_LEFT);
	}
	memset(&t, 0, sizeof t); t.cap = 4; t.row = 1;
	tb_press(&t, PAD_CROSS); tb_press(&t, PAD_RIGHT); tb_press(&t, PAD_CROSS); ok("typed", !strcmp(t.s, "qw"));
	tb_press(&t, PAD_L1); tb_press(&t, PAD_CROSS); ok("capitals", !strcmp(t.s, "qwW")); tb_press(&t, PAD_L1); tb_press(&t, PAD_CROSS); tb_press(&t, PAD_CROSS); ok("full: no more", !strcmp(t.s, "qwWw"));
	tb_press(&t, PAD_SQUARE); ok("back", !strcmp(t.s, "qwW")); for (i = 0; i < 9; i++) tb_press(&t, PAD_SQUARE); ok("back at nothing", !t.s[0]);
	t.row = 0; tb_press(&t, PAD_LEFT); tb_press(&t, PAD_LEFT); ok("round the side", t.col == TB_COLS - 1 && t.row == 0); tb_press(&t, PAD_UP); ok("round the top", t.row == TB_ROWS - 1); tb_press(&t, PAD_DOWN); ok("and down", t.row == 0);
	ok("done and leave", tb_press(&t, PAD_START) == 1 && tb_press(&t, PAD_CIRCLE) == -1 && tb_press(&t, 0) == 0);
	for (t.caps = 0; t.caps < 2; t.caps++) for (i = 0; i < TB_ROWS; i++) for (n = 0; n < TB_COLS; n++) seen[(int)tb_char(&t, i, n) & 127] = 1;
	for (i = n = 0; "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_/?=&%+~@:,;!$"[i]; i++) n += !seen[(int)"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_/?=&%+~@:,;!$"[i]];
	ok("every letter an address needs", !n && !seen[0]);
	printf("\n%d checks, %d failed\n", checks, fails);
	return fails;
}
