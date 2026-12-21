/* 0.97 test 5: the save Options sheet scroll (mcard.c opt_top), pulled from the source and driven
 * through every list size and a long run of presses */
#include <stdio.h>
#include <stdlib.h>
#define MC_OROWS 8
#include "optscroll_src.h"
int main(void)
{
	int n, fails = 0, checks = 0;
	srand(7);
	for (n = 1; n <= 40; n++)
	{
		int pick = n - 1, top = opt_top(pick, 0, n), r, rows = n < MC_OROWS ? n : MC_OROWS;
		if (pick < top || pick >= top + rows) fails++;
		checks++;
		for (r = 0; r < 4000; r++)
		{
			int up = rand() & 1, old = top;
			pick = up ? (pick ? pick - 1 : n - 1) : (pick < n - 1 ? pick + 1 : 0);
			top = opt_top(pick, top, n);
			checks++;
			if (pick < top || pick >= top + rows || top < 0 || top + rows > n) { fails++; if (fails < 5) printf("FAIL n=%d pick=%d top=%d\n", n, pick, top); }
			/* a step inside the view never scrolls */
			if (old <= pick && pick < old + rows && top != old && !(pick == 0 || pick == n - 1)) { fails++; if (fails < 5) printf("JUMP n=%d\n", n); }
		}
	}
	printf("optscroll %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
