/* Prism on non-BC consoles: which way a PS2 start goes (ne_gate.h). */
#include "ne_gate.h"
#include "ne_install.h"	/* 0.90: NE_STOCK, NE_INSTALLED, NE_OLDER for ne_row */

int ne_route(int family, int installed, int kind, int where, const char **why)
{
	if (why)
		*why = "";
	if (family != 3)
		return NE_ROUTE_NATIVE;		/* BC and unknown models: 0.87 */
	if (kind > 2)
		return NE_ROUTE_NATIVE;		/* the drive's disc (4), a disc shortcut (5), OPL (6): 0.87's answers */
	if (where != 2 && where != 14 && (where < 3 || where > 10))	/* 0.97 test 9: 14 = WHERE_NET, streamed by the module */
		return NE_ROUTE_NATIVE;		/* a card (0, 1, 12, 13) or the drive (11): 0.87's answer, no PS2 hardware */
	if (!installed)
	{
		if (why)
			*why = "PS2 games on this console start under netemu: SETTINGS, PS2 netemu, Install (or Update)";
		return NE_ROUTE_REFUSE;
	}
	return NE_ROUTE_NE;			/* an image on the hard disk (2) or a USB drive (3..10) */
}

/* 0.90: the netemu row (ne_gate.h). NONE: not usable (no Cobra, an unknown or missing netemu); ABSENT: "not in this version" */
int ne_row(int cobra, int ne, int ship, int hen)
{
	if (hen)
		return NE_ROW_NONE;		/* 0.98: HEN answers like Cobra, but PS2 disc images do not start on it */
	if (!cobra)
		return NE_ROW_NONE;
	if (ne == NE_INSTALLED)
		return NE_ROW_REMOVE;
	if (ne == NE_OLDER)
		return ship ? NE_ROW_UPDATE : NE_ROW_REMOVE;
	if (ne == NE_STOCK)
		return ship ? NE_ROW_INSTALL : NE_ROW_ABSENT;
	return NE_ROW_NONE;
}

const char *usb_ps2_note(int nonbc, int installed)
{
	if (!nonbc)
		return "to keep it, not to play from";	/* main.c refuses PS2 games from a USB drive there */
	return installed ? "" : "to play it, install PS2 netemu";
}

/* 0.98: the same with HEN; hen = 0 is usb_ps2_note, byte for byte */
const char *usb_ps2_note_hen(int nonbc, int installed, int hen)
{
	if (hen && nonbc)
		return "to keep it, not to play from";
	return usb_ps2_note(nonbc, installed);
}

/* 0.98: the netemu row's words in SETTINGS. On HEN nothing is offered there, so the row does not say Install */
const char *ne_row_label(int row, int hen)
{
	if (hen)
		return "PS2 netemu: needs a CFW";
	return row == NE_ROW_REMOVE ? "PS2 netemu: Remove" : row == NE_ROW_UPDATE ? "PS2 netemu: Update"
		: row == NE_ROW_ABSENT ? "PS2 netemu: not in this version" : "PS2 netemu: Install";
}

const char *ne_hen_why(void)
{
	return "PS2 disc images do not start on HEN: they need a CFW";
}
