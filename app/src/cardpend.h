/* 0.98 item 24 (b): what card_pick decided and has NOT written yet. The card's network writes (the copy of the XMB card's
 * settings into a part, and the Server row's setting) used to happen inside card_pick, before the Circle window: a
 * cancelled start left a new network setting on the card (the slim, 12-21: "server: SaveMGO (auto) -> Internal Memory
 * Card.VM2: r 0"). Now card_pick only notes them here; card_pick_commit does them after the window; card_pick_drop forgets
 * them. One note at a time, for ONE game: a note is never used for another game, and never twice. Pure C:
 * host/cardpend_test.c */
#ifndef PRISM_APP_CARDPEND_H
#define PRISM_APP_CARDPEND_H
#include <string.h>

typedef struct
{
	int have;
	int sel;		/* the row of the card list that was chosen */
	char want[80];		/* the saved choice's text (net_to_part's "want") */
	char game[208];		/* the game's path: the note is for this game only */
} cardpend_t;

static inline void cardpend_clear(cardpend_t *p)
{
	memset(p, 0, sizeof *p);
}

/* 0 = noted; -1 = not noted (a path or choice too long to keep whole: nothing is written later, never the wrong thing) */
static inline int cardpend_set(cardpend_t *p, const char *game, int sel, const char *want)
{
	cardpend_clear(p);
	if (!game || !game[0] || !want || sel < 0 || strlen(game) >= sizeof p->game || strlen(want) >= sizeof p->want)
		return -1;
	strcpy(p->game, game);
	strcpy(p->want, want);
	p->sel = sel;
	p->have = 1;
	return 0;
}

/* 1 = there is a note for this game: *sel and want filled, and the note is gone (it is used once). 0 = nothing to do.
 * A note for another game is dropped, not kept for later. rows = how many rows the card list has now. */
static inline int cardpend_take(cardpend_t *p, const char *game, int rows, int *sel, char *want, int n)
{
	int good = p->have && game && !strcmp(p->game, game) && p->sel >= 0 && p->sel < rows && (int)strlen(p->want) < n;

	if (good)
	{
		*sel = p->sel;
		strcpy(want, p->want);
	}
	cardpend_clear(p);
	return good;
}

#endif
