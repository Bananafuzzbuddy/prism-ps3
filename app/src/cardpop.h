/* 0.97 test 8 (Bananafuzzbuddy 12-18, through the manager: the game page's card row had a loading screen and did not list every
 * card): the memory card popup. Every PS2 card on the hard disk (each 8 MB card, each part of each 32 MB card), then
 * the XMB's card (and "Ask at start" from the page), in a box in the middle of the screen: 8 rows that scroll, arrows
 * where rows are hidden, "N OF M", the chosen row's long name scrolling. Drawing and the scroll only: cardpick.c fills
 * the rows and runs the buttons; host/render.c draws it on the PC. */
#ifndef PRISM_CARDPOP_H
#define PRISM_CARDPOP_H

#define CARDPOP_ROWS	8

typedef struct
{
	char name[96];		/* left: the card ("SOCOM part 2", "Internal Memory Card ps2", "The XMB's card") */
	char info[96];		/* right, small: "part 2 of 4", "8 MB card", what the XMB set, ... */
	int glow;		/* the info in the accent colour (has this game's save) */
	int grey;		/* cannot be chosen (could not be read) */
} cardpop_row;

/* 0.98 item 23 (Bananafuzzbuddy 12-21, the Patches popup on the slim: "Widescreen - author not named" was cut): the info column.
 * The CHOSEN row's info scrolls in its own column when it is wider than the column (ui.c marquee, the same clock as the
 * row's name); every other row's is cut with "...", as before. host/cardpop_test.c */
#define CARDPOP_NAME_X	122	/* the name column: left edge, width */
#define CARDPOP_NAME_W	236
#define CARDPOP_INFO_R	518	/* the info column: right edge, width (it is drawn right-aligned) */
#define CARDPOP_INFO_W	150
static inline int cardpop_info_scrolls(int chosen, int text_px, int room_px)
{
	return chosen && text_px > room_px;
}

/* the first row shown so sel is in view (top: the one shown before) */
int  cardpop_top(int sel, int top, int n);
/* the box over whatever is drawn already (no present) */
void cardpop_draw(const cardpop_row *r, int n, int sel, int top, const char *title, const char *sub, const char *hint);

#endif
