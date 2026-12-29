/* card32_gate_test: src/card32.h, the rule for where a true 32 MB card is made and given to a game. Built twice by
 * card32_gate_test.sh: with PRISM_NE_CARD32 (the package carries the netemu patch for it) and without.
 * The table below is the rule written out by hand, state by state: it does not call the code to get its answers. */
#include <stdio.h>
#include <string.h>
#include "card32.h"
#include "ne_gate.h"

int main(void)
{
	static const int nes[] = { NE_MISSING, NE_UNKNOWN, NE_STOCK, NE_INSTALLED, NE_OLDER };
	static const char *const nen[] = { "missing", "unknown", "stock", "installed", "older" };
	int fails = 0, n = 0, nonbc, hen, k, ns, ex;

	for (nonbc = 0; nonbc < 2; nonbc++)
		for (hen = 0; hen < 2; hen++)
			for (k = 0; k < 5; k++)
				for (ns = 0; ns < 2; ns++)
				for (ex = 0; ex < 2; ex++)	/* ne_prism_exact: the netemu in flash is exactly this package's */
				{
					int want, got = card32_for_start(nonbc, hen, nes[k], ex, ns), make = card32_state(nonbc, hen, nes[k], ex), wmake;

#ifdef PRISM_NE_CARD32
					if (!nonbc || hen)
						wmake = CARD32_NO_MODEL;
					else if (k == 3 && ex)
						wmake = CARD32_OK;
					else if (k == 3)
						wmake = CARD32_UNSURE;	/* installed, but not exactly this package's: no card, whatever the start */
					else if (k == 4)
						wmake = CARD32_OLD_NETEMU;
					else
						wmake = CARD32_NO_NETEMU;
					want = wmake == CARD32_OK && !ns ? CARD32_NO_START : wmake;
#else
					want = wmake = CARD32_NO_BUILD;
#endif
					n++;
					if (got != want || make != wmake)
					{
						printf("FAIL  nonbc %d hen %d netemu %s exact %d ne-start %d: start %d (want %d), make %d (want %d)\n",
							nonbc, hen, nen[k], ex, ns, got, want, make, wmake);
						fails++;
					}
					/* a state that is not OK has words, and they fit a list row (95 characters + 0) */
					if ((got != CARD32_OK) != (card32_why(got)[0] != 0) || strlen(card32_why(got)) > 95)
					{
						printf("FAIL  state %d: words [%s]\n", got, card32_why(got));
						fails++;
					}
				}
	/* ne_route, as cardpick.c asks it: which starts count as "through Prism's netemu route" on a console with no PS2 hardware */
	{
		static const struct { int family, kind, where, ne; } r[] = {
			{ 3, 0, 2, 1 }, { 3, 0, 3, 1 }, { 3, 0, 10, 1 }, { 3, 0, 14, 1 },	/* hard disk, USB, network */
			{ 3, 4, 2, 0 }, { 3, 5, 2, 0 }, { 3, 6, 2, 0 },			/* the drive's disc, a disc shortcut, OPL */
			{ 3, 0, 0, 0 }, { 3, 0, 11, 0 }, { 3, 0, 12, 0 },		/* a card, the drive */
			{ 1, 0, 2, 0 }, { 2, 0, 2, 0 }, { 0, 0, 2, 0 },			/* consoles with PS2 hardware, unknown models */
		};
		unsigned i;

		for (i = 0; i < sizeof r / sizeof r[0]; i++, n++)
			if ((ne_route(r[i].family, 1, r[i].kind, r[i].where, NULL) == NE_ROUTE_NE) != r[i].ne)
			{
				printf("FAIL  route family %d kind %d where %d: want ne %d\n", r[i].family, r[i].kind, r[i].where, r[i].ne);
				fails++;
			}
	}
	printf("%d cases, %d failure(s)\n", n, fails);
	return fails;
}
