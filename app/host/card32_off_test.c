/* 0.97 release prep: with PRISM_NO_CARD32 no card name is a 32 MB part, so "X (k of 4)" files are ordinary 8 MB cards
 * (as in 0.96) and no bank/head is marked. Exit code = failures. */
#include <stdio.h>
#include <string.h>
#include "vmcbank.h"
static int fails, checks;
#define CHECK(c, m) do { checks++; if (!(c)) { fails++; printf("FAIL %s\n", m); } } while (0)
int main(void)
{
	const char *nm[] = { "Prism 32MB (1 of 4)", "Prism 32MB (2 of 4)", "Prism 32MB (3 of 4)", "Prism 32MB (4 of 4)", "ps2" };
	int p1[5] = { 0 }, bk[5], hd[5], i;
	char base[64] = "x";

	CHECK(vmc_bank_part("Prism 32MB (1 of 4)", base, sizeof base) == 0, "part 1 not a part");
	CHECK(base[0] == 0, "base emptied");
	CHECK(vmc_bank_part("A (4 of 4)", NULL, 0) == 0, "part 4 not a part");
	CHECK(vmc_bank_part("ps2", base, sizeof base) == 0, "plain card");
	vmc_bank_mark(nm, p1, 5, bk, hd);
	for (i = 0; i < 5; i++)
	{
		CHECK(bk[i] == 0, "no bank");
		CHECK(hd[i] == -1, "no head");
	}
	printf("card32_off_test: %d checks, %d failed\n", checks, fails);
	return fails;
}
