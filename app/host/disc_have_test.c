/* 0.97 test 12: src/disc_have.c (DH_SRC overrides, for the planted mistakes) */
#include <stdio.h>
#include "../src/disc_have.h"
static int n, bad;
static void ck(int got, int want, const char *what) { n++; if (got != want) { bad++; printf("FAIL %s: got %d want %d\n", what, got, want); } }
int main(void)
{
	ck(dh_same_id("SLUS_213.59", "SLUS-21359"), 1, "_ . vs -");
	ck(dh_same_id("slus_213.59", "SLUS_213.59"), 1, "case");
	ck(dh_same_id("SLUS_213.59", "SLUS_213.59"), 1, "same");
	ck(dh_same_id("SLUS_213.59", "SLUS_213.60"), 0, "other disc of a set");
	ck(dh_same_id("SLUS_213.59", "SLUS_213.5"), 0, "one shorter");
	ck(dh_same_id("SLUS_213.5", "SLUS_213.59"), 0, "one longer");
	ck(dh_same_id("SLUS_213.59", "SCUS_213.59"), 0, "other region letters");
	ck(dh_same_id("", ""), 0, "both empty");
	ck(dh_same_id("", "SLUS_213.59"), 0, "disc empty");
	ck(dh_same_id("SLUS_213.59", ""), 0, "copy empty");
	ck(dh_same_id("_.-", "-._"), 0, "no letters or digits");
	ck(dh_same_id(NULL, "SLUS_213.59"), 0, "NULL");
	ck(dh_rank(2, 0), 0, "hdd DVD");
	ck(dh_rank(2, 1), 0, "hdd CD");
	ck(dh_rank(2, 3), 0, "hdd kind 3");
	ck(dh_rank(3, 0), 1, "usb000");
	ck(dh_rank(10, 0), 1, "usb007");
	ck(dh_rank(14, 0), 2, "net");
	ck(dh_rank(11, 4), -1, "the disc itself");
	ck(dh_rank(2, 4), -1, "kind 4 anywhere");
	ck(dh_rank(2, 5), -1, "shortcut");
	ck(dh_rank(2, 6), -1, "OPL");
	ck(dh_rank(1, 0), -1, "card raw");
	ck(dh_rank(0, 0), -1, "sd");
	ck(dh_rank(12, 0), -1, "ms");
	ck(dh_rank(13, 0), -1, "cf");
	ck(dh_rank(11, 0), -1, "drive");
	ck(dh_rank(15, 0), -1, "unknown place");
	printf("disc_have_test: %d checks, %d failed\n", n, bad);
	return bad != 0;
}
