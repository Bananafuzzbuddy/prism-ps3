/* 0.97 test 8: the save Options sheet's rows (mcard.c opt_row) for every mix of rows, and the card popup's scroll
 * (cardpop.c cardpop_top), both pulled from the source by t8_rows_test.sh */
#include <stdio.h>
#include <stdlib.h>
#define CARDPOP_ROWS 8
static int mc_netrow, mc_ntarget, mc_ndev;
#include "t8_rows_src.h"
int main(void)
{
	int fails = 0, checks = 0, net, nt, nd, n;
	for (net = 0; net < 2; net++)
		for (nt = 0; nt < 40; nt++)
			for (nd = 0; nd < 4; nd++)
			{
				int k, npick = net + (nt > 0) + (nd > 0) + 2, seen[5] = { 0 };
				mc_netrow = net; mc_ntarget = nt; mc_ndev = nd;
				for (k = 0; k < npick; k++)
				{
					int r = opt_row(k);
					seen[r]++;
					checks++;
					if (k == npick - 1 && r != OR_CANCEL) { fails++; printf("FAIL last row not Cancel net %d nt %d nd %d\n", net, nt, nd); }
					if (k == npick - 2 && r != OR_DEL) { fails++; printf("FAIL Delete not second to last\n"); }
				}
				checks++;
				if (seen[OR_NET] != net || seen[OR_COPY] != (nt > 0) || seen[OR_SEND] != (nd > 0) || seen[OR_DEL] != 1 || seen[OR_CANCEL] != 1 || npick > 5)
				{ fails++; printf("FAIL rows net %d nt %d nd %d\n", net, nt, nd); }
				if (net) { checks++; if (opt_row(0) != OR_NET) { fails++; printf("FAIL net not first\n"); } }
			}
	srand(3);
	for (n = 1; n <= 300; n++)
	{
		int sel = 0, top = cardpop_top(0, 0, n), r, rows = n < CARDPOP_ROWS ? n : CARDPOP_ROWS;
		/* the list got shorter since the last frame (a card gone): the window comes back within it */
		checks++;
		if (cardpop_top(n - 1, n + 50, n) != (n > CARDPOP_ROWS ? n - CARDPOP_ROWS : 0)) { fails++; printf("FAIL stale top n %d\n", n); }
		for (r = 0; r < 2000; r++)
		{
			sel = (rand() & 1) ? (sel ? sel - 1 : n - 1) : (sel < n - 1 ? sel + 1 : 0);
			top = cardpop_top(sel, top, n);
			checks++;
			if (sel < top || sel >= top + rows || top < 0 || top + rows > n) { fails++; if (fails < 5) printf("FAIL pop n %d sel %d top %d\n", n, sel, top); }
		}
	}
	printf("t8_rows: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
