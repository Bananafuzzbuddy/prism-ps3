/* The TRUE 32 MB PS2 card (one file with a mark, vmc.h): where it may be made and given to a game.
 *
 * Such a card works only in PS2 games that run under THIS Prism's netemu patch, from ne76mc on (lr/netemu_mc76; its
 * card code is the test build ne75mc's, under which two games saved above the old 8 MB limit on the slim,
 * 2026-12-24). The game then sees one card of 32 MB. Every other
 * PS2 emulator (ps2_emu and gxemu on the models with PS2 hardware, a stock netemu, an older Prism netemu) shows the
 * game NO card for such a file: nothing is damaged, but nothing can be saved either. So the app makes such a card,
 * and offers it at a start, only where that patch is the one installed.
 *
 * "The one installed" is asked exactly (0.99, a session's ne_prism_exact): the flash file matches Prism's install
 * record, this package's patch file reads and is good, and the record names that patch's target. ne_prism_state alone
 * is not enough: it also says Installed when the package's patch cannot be read, and for a file a build's own pin
 * names. Installed but not exact = CARD32_UNSURE: no 32 MB card is made or given, PS2 games start as before.
 *
 * PRISM_NE_CARD32=1 (build_app.sh) says: the .nepatch this package carries is ne76mc or later. It must be set
 * together with that patch and never without it. Without it the app neither makes nor offers such cards, whatever
 * is in flash; cards already on the disk are listed and their saves can be copied off.
 *
 * Pure: no console calls (host/card32_test.sh builds it both ways). */
#ifndef PRISM_APP_CARD32_H
#define PRISM_APP_CARD32_H
#include "ne_install.h"	/* NE_INSTALLED, NE_OLDER */

enum { CARD32_OK = 0, CARD32_NO_BUILD, CARD32_NO_MODEL, CARD32_NO_NETEMU, CARD32_OLD_NETEMU, CARD32_NO_START, CARD32_UNSURE };

/* nonbc, hen: chk's (check.h); ne: chk.ne (ne_prism_state: NE_OLDER = another Prism's patch is in flash);
 * exact: ne_prism_exact() (ne_prism.h), from the same look at the flash as ne */
static inline int card32_state(int nonbc, int hen, int ne, int exact)
{
#ifndef PRISM_NE_CARD32
	(void)nonbc;
	(void)hen;
	(void)ne;
	(void)exact;
	return CARD32_NO_BUILD;
#else
	if (!nonbc || hen)
		return CARD32_NO_MODEL;	/* PS2 hardware inside, or HEN (no netemu patch there) */
	if (ne == NE_OLDER)
		return CARD32_OLD_NETEMU;
	if (ne != NE_INSTALLED)
		return CARD32_NO_NETEMU;
	return exact ? CARD32_OK : CARD32_UNSURE;
#endif
}

/* For ONE start: ne_start = this game starts through Prism's netemu route (ne_gate.h NE_ROUTE_NE: an image on the
 * hard disk, a USB drive or the network). On the slim (2026-12-24) only starts from the HARD DISK ran with a 32 MB
 * card (SOCOM II, Tiny Tees). USB and network starts use the same emulator and the same card code, which does not
 * know how a game was started (claude 32mb, read in the module): allowed, expected to work, not yet run. A disc in
 * the drive, a disc shortcut and OPL were never tried with one, so they do not get one. */
static inline int card32_for_start(int nonbc, int hen, int ne, int exact, int ne_start)
{
	const int st = card32_state(nonbc, hen, ne, exact);

	return st == CARD32_OK && !ne_start ? CARD32_NO_START : st;
}

/* why not, for a list row and for the line under the screen (short: a row's info holds 95 characters) */
static inline const char *card32_why(int st)
{
	return st == CARD32_OK ? ""
		: st == CARD32_NO_BUILD ? "32 MB card: this Prism cannot use it"
		: st == CARD32_NO_MODEL ? "32 MB card: PS2 games on this console cannot use it"
		: st == CARD32_OLD_NETEMU ? "32 MB card: update PS2 netemu in Settings first"
		: st == CARD32_NO_START ? "32 MB card: only for games started from the hard disk, USB or the network"
		: st == CARD32_UNSURE ? "32 MB card: Prism cannot tell which PS2 netemu is installed"
		: "32 MB card: install PS2 netemu in Settings first";
}

#endif
