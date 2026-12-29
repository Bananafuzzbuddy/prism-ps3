/* The PS2's second memory card slot, per game (0.99; Bananafuzzbuddy 12-26, through the manager: "we need to make an option in
 * prism to assign memory cards to slot 1 or 2"). Slot 1 has had its row since 0.97 (cardpick.c); slot 2 was whatever
 * the XMB's Memory Card Utility had set. Now the game's settings file may hold CARD2_KEY:
 *   not there   slot 2 as the XMB set it (as before)
 *   "none"      no card in slot 2
 *   a file      that card file from the card folder (a card's file always ends in .VM2, so never "none")
 * Slot 1 always wins: one file is never given to both slots (the emulators would open it twice and mix two saves).
 * Nothing is written to slot 2's card by Prism (the network copy and the Server row are slot 1's), and no start asks
 * about it. A true 32 MB card goes into slot 2 under the same rule as into slot 1 (card32.h); the netemu patch serves
 * one in either slot and in both at once (claude 32mb, the slim 12-24).
 *
 * Pure: no console calls (host/card2_test.sh). */
#ifndef PRISM_APP_CARD2_H
#define PRISM_APP_CARD2_H
#include <string.h>
#include <strings.h>

#define CARD2_KEY	"card2"
#define CARD2_NONE	"none"

enum { C2_XMB = 0, C2_EMPTY, C2_FILE };		/* what a start does with slot 2 (ps2cap.h ps2cap_card2_set) */
enum { C2_OK = 0, C2_GONE, C2_SAME, C2_BIG };	/* why a chosen card file is not used at a start */

/* saved: the setting's value ("" or NULL = not there) */
static inline int card2_mode(const char *saved)
{
	return !saved || !saved[0] ? C2_XMB : !strcmp(saved, CARD2_NONE) ? C2_EMPTY : C2_FILE;
}

/* A chosen card file at one start, or as a row of the list. there: the file is among the PS2 cards on the hard disk;
 * slot1: the file slot 1 will hold ("" = not known); big_no: 0, or the card32.h state that keeps a true 32 MB card
 * from this start (always 0 for any other card). The order is the order of what the player is told. */
static inline int card2_why(const char *file, int there, const char *slot1, int big_no)
{
	if (!there)
		return C2_GONE;
	if (slot1 && slot1[0] && !strcasecmp(file, slot1))
		return C2_SAME;
	return big_no ? C2_BIG : C2_OK;
}

/* what the start then does: the file; slot 1's own card: slot 2 EMPTY (never one file twice); gone, or a 32 MB card
 * that cannot be used here: as the XMB set it */
static inline int card2_fallback(int why)
{
	return why == C2_OK ? C2_FILE : why == C2_SAME ? C2_EMPTY : C2_XMB;
}

#endif
