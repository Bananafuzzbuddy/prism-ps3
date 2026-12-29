/* Prism on non-BC consoles: src/ne_gate.c for every model family, game kind, place and install state.
 * The BC half is a session's condition (12-03): a BC or unknown console never takes the netemu route. Run by ne_test.sh. */
#include <stdio.h>
#include <string.h>
#include "ne_gate.h"
#include "ne_install.h"	/* 0.98: NE_* states for the ne_row table */

int main(void)
{
	int fam, inst, kind, where, r, checks = 0, fails = 0;
	const char *why;

	for (fam = 0; fam <= 3; fam++)
		for (inst = 0; inst <= 1; inst++)
			for (kind = 0; kind <= 6; kind++)
				for (where = 0; where <= 13; where++)
				{
					int want = NE_ROUTE_NATIVE;

					if (fam == 3 && kind <= 2 && (where == 2 || (where >= 3 && where <= 10)))
						want = inst ? NE_ROUTE_NE : NE_ROUTE_REFUSE;
					r = ne_route(fam, inst, kind, where, &why);
					checks++;
					if (r != want || (r == NE_ROUTE_REFUSE) != (why[0] != 0))
					{
						fails++;
						printf("FAIL family %d installed %d kind %d where %d: route %d, want %d (why \"%s\")\n", fam, inst, kind, where, r, want, why);
					}
				}
	r = ne_route(1, 1, 0, 2, NULL);
	checks++;
	if (r != NE_ROUTE_NATIVE)
		fails++, printf("FAIL a NULL why\n");
	/* 12-16: the copy screen's words for a PS2 game on a USB drive, per console */
	checks += 4;
	fails += strcmp(usb_ps2_note(0, 0), "to keep it, not to play from") != 0;
	fails += strcmp(usb_ps2_note(0, 1), "to keep it, not to play from") != 0;
	fails += usb_ps2_note(1, 1)[0] != 0;
	fails += strstr(usb_ps2_note(1, 0), "install PS2 netemu") == NULL || strstr(usb_ps2_note(1, 0), "not to play") != NULL;
	/* 0.98: HEN. The old three-argument truth table, written out (cobra, ne, ship -> row) */
	{
		static const struct { int cobra, ne, ship, want; } tab[] = {
			{ 0, NE_STOCK, 0, NE_ROW_NONE }, { 0, NE_STOCK, 1, NE_ROW_NONE }, { 0, NE_INSTALLED, 0, NE_ROW_NONE }, { 0, NE_INSTALLED, 1, NE_ROW_NONE },
			{ 0, NE_OLDER, 0, NE_ROW_NONE }, { 0, NE_OLDER, 1, NE_ROW_NONE }, { 0, NE_UNKNOWN, 0, NE_ROW_NONE }, { 0, NE_UNKNOWN, 1, NE_ROW_NONE },
			{ 0, NE_MISSING, 0, NE_ROW_NONE }, { 0, NE_MISSING, 1, NE_ROW_NONE },
			{ 1, NE_STOCK, 0, NE_ROW_ABSENT }, { 1, NE_STOCK, 1, NE_ROW_INSTALL }, { 1, NE_INSTALLED, 0, NE_ROW_REMOVE }, { 1, NE_INSTALLED, 1, NE_ROW_REMOVE },
			{ 1, NE_OLDER, 0, NE_ROW_REMOVE }, { 1, NE_OLDER, 1, NE_ROW_UPDATE }, { 1, NE_UNKNOWN, 0, NE_ROW_NONE }, { 1, NE_UNKNOWN, 1, NE_ROW_NONE },
			{ 1, NE_MISSING, 0, NE_ROW_NONE }, { 1, NE_MISSING, 1, NE_ROW_NONE },
		};
		unsigned t;

		for (t = 0; t < sizeof tab / sizeof tab[0]; t++)
		{
			checks += 2;
			if (ne_row(tab[t].cobra, tab[t].ne, tab[t].ship, 0) != tab[t].want)
				fails++, printf("FAIL ne_row(%d, %d, %d, 0) is not %d\n", tab[t].cobra, tab[t].ne, tab[t].ship, tab[t].want);
			if (ne_row(tab[t].cobra, tab[t].ne, tab[t].ship, 1) != NE_ROW_NONE)
				fails++, printf("FAIL ne_row(%d, %d, %d, 1): HEN is offered a netemu row\n", tab[t].cobra, tab[t].ne, tab[t].ship);
		}
		checks += 5;
		fails += strstr(ne_hen_why(), "HEN") == NULL || strstr(ne_hen_why(), "CFW") == NULL || strstr(ne_hen_why(), "install") != NULL;
		fails += strcmp(usb_ps2_note_hen(1, 0, 1), "to keep it, not to play from") != 0;
		fails += strcmp(usb_ps2_note_hen(1, 0, 0), usb_ps2_note(1, 0)) != 0 || strcmp(usb_ps2_note_hen(1, 1, 0), usb_ps2_note(1, 1)) != 0;
		fails += strcmp(usb_ps2_note_hen(0, 0, 0), usb_ps2_note(0, 0)) != 0 || strcmp(usb_ps2_note_hen(0, 1, 0), usb_ps2_note(0, 1)) != 0;
		fails += strstr(usb_ps2_note_hen(1, 0, 1), "install") != NULL;
		/* 0.98: the row's words: the four of 0.97 without HEN; on HEN one line that offers nothing */
		{
			static const struct { int row; const char *want; } lab[] = { { NE_ROW_NONE, "PS2 netemu: Install" }, { NE_ROW_ABSENT, "PS2 netemu: not in this version" },
				{ NE_ROW_INSTALL, "PS2 netemu: Install" }, { NE_ROW_UPDATE, "PS2 netemu: Update" }, { NE_ROW_REMOVE, "PS2 netemu: Remove" } };
			unsigned q;

			for (q = 0; q < sizeof lab / sizeof lab[0]; q++)
			{
				checks += 2;
				if (strcmp(ne_row_label(lab[q].row, 0), lab[q].want))
					fails++, printf("FAIL ne_row_label(%d, 0) = %s\n", lab[q].row, ne_row_label(lab[q].row, 0));
				if (strcmp(ne_row_label(lab[q].row, 1), "PS2 netemu: needs a CFW"))
					fails++, printf("FAIL ne_row_label(%d, 1) = %s: HEN is shown an offer\n", lab[q].row, ne_row_label(lab[q].row, 1));
			}
		}
	}
	printf("ne_gate: %d checks, %d failed (families 0-2 = BC / unknown: always NATIVE)\n", checks, fails);
	return fails ? 1 : 0;
}
