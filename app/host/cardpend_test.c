/* 0.98 item 24 (b): src/cardpend.h on the PC. bash host/i2324_test.sh */
#include <stdio.h>
#include <string.h>
#include "cardpend.h"

static int checks, fails;

static void ok(const char *what, int good)
{
	checks++;
	if (!good)
		fails++, printf("FAIL %s\n", what);
}

int main(void)
{
	cardpend_t p;
	char want[80], g207[300], g208[300], w79[100], w80[100];
	int sel = -5;

	memset(&p, 0xA5, sizeof p);	/* whatever was there */
	cardpend_clear(&p);
	strcpy(want, "keep");
	ok("N01 nothing noted: nothing to do, outputs untouched", !cardpend_take(&p, "/a.iso", 9, &sel, want, 80) && sel == -5 && !strcmp(want, "keep"));
	ok("N02 a note is taken for its own game", cardpend_set(&p, "/a.iso", 3, "Card.VM2") == 0 && cardpend_take(&p, "/a.iso", 9, &sel, want, 80) == 1
		&& sel == 3 && !strcmp(want, "Card.VM2"));
	sel = -5;
	ok("N03 and only once", !cardpend_take(&p, "/a.iso", 9, &sel, want, 80) && sel == -5);
	cardpend_set(&p, "/a.iso", 3, "Card.VM2");
	ok("N04 another game gets nothing", !cardpend_take(&p, "/b.iso", 9, &sel, want, 80) && sel == -5);
	ok("N05 and that note is gone: the first game does not get it later either", !cardpend_take(&p, "/a.iso", 9, &sel, want, 80));
	cardpend_set(&p, "/a.iso", 3, "Card.VM2");
	ok("N06 a game whose path only starts the same gets nothing", !cardpend_take(&p, "/a.iso2", 9, &sel, want, 80));
	cardpend_set(&p, "/a.iso2", 3, "Card.VM2");
	ok("N06b nor the shorter one", !cardpend_take(&p, "/a.iso", 9, &sel, want, 80));
	cardpend_set(&p, "/a.iso", 9, "x");
	ok("N07 a row past the end of the list is not used", !cardpend_take(&p, "/a.iso", 9, &sel, want, 80));
	cardpend_set(&p, "/a.iso", 8, "x");
	ok("N08 the last row is", cardpend_take(&p, "/a.iso", 9, &sel, want, 80) == 1 && sel == 8);
	cardpend_set(&p, "/a.iso", 0, "x");
	ok("N09 an empty list: not used", !cardpend_take(&p, "/a.iso", 0, &sel, want, 80));
	ok("N10 row -1, no game, an empty game, no choice: not noted", cardpend_set(&p, "/a.iso", -1, "x") == -1 && cardpend_set(&p, NULL, 1, "x") == -1
		&& cardpend_set(&p, "", 1, "x") == -1 && cardpend_set(&p, "/a.iso", 1, NULL) == -1 && !p.have);
	memset(g207, 'g', 207);
	g207[0] = '/';
	g207[207] = 0;
	memset(g208, 'g', 208);
	g208[0] = '/';
	g208[208] = 0;
	ok("N11 a 207-byte path is kept whole", cardpend_set(&p, g207, 2, "x") == 0 && cardpend_take(&p, g207, 9, &sel, want, 80) == 1 && sel == 2);
	ok("N12 a 208-byte path is not noted (never cut short)", cardpend_set(&p, g208, 2, "x") == -1 && !cardpend_take(&p, g208, 9, &sel, want, 80)
		&& !cardpend_take(&p, g207, 9, &sel, want, 80));
	memset(w79, 'w', 79);
	w79[79] = 0;
	memset(w80, 'w', 80);
	w80[80] = 0;
	ok("N13 a 79-byte choice is kept, an 80-byte one is not noted", cardpend_set(&p, "/a.iso", 1, w79) == 0 && cardpend_take(&p, "/a.iso", 9, &sel, want, 80) == 1
		&& !strcmp(want, w79) && cardpend_set(&p, "/a.iso", 1, w80) == -1);
	cardpend_set(&p, "/a.iso", 1, w79);
	strcpy(want, "keep");
	ok("N14 a choice that does not fit the caller's buffer: nothing, buffer untouched", !cardpend_take(&p, "/a.iso", 9, &sel, want, 79) && !strcmp(want, "keep"));
	cardpend_set(&p, "/a.iso", 1, "one");
	cardpend_set(&p, "/b.iso", 2, "two");
	ok("N15 a second note replaces the first", !cardpend_take(&p, "/a.iso", 9, &sel, want, 80));
	cardpend_set(&p, "/a.iso", 1, "one");
	cardpend_set(&p, "/b.iso", 2, "two");
	ok("N15b and is the one taken", cardpend_take(&p, "/b.iso", 9, &sel, want, 80) == 1 && sel == 2 && !strcmp(want, "two"));
	cardpend_set(&p, "/a.iso", 1, "one");
	ok("N16 a note that could not be made wipes the one before it", cardpend_set(&p, g208, 2, "x") == -1 && !cardpend_take(&p, "/a.iso", 9, &sel, want, 80));
	cardpend_set(&p, "/a.iso", 1, "one");
	cardpend_clear(&p);
	ok("N17 dropped: nothing to do", !cardpend_take(&p, "/a.iso", 9, &sel, want, 80));
	cardpend_set(&p, "/a.iso", 1, "one");
	ok("N18 no game given at the take: nothing", !cardpend_take(&p, NULL, 9, &sel, want, 80));
	printf("cardpend: %d checks, %d FAILED\n", checks, fails);
	return fails ? 1 : 0;
}
