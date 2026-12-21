/* 0.97 test: the 32 MB card's part a PS2 start puts in slot 1 (cardpick.c) */
#ifndef PRISM_APP_CARDPICK_H
#define PRISM_APP_CARDPICK_H
#include "games.h"
/* just before a PS2 start: 0 = go on (ps2cap_card_set done: a part, or "" = the XMB's card); -1 = the player said not now */
int card_pick(const game_t *g);
/* 0.97 test 4: the game page (screens.c) */
int  card_choose(const game_t *g);	/* the popup (every PS2 card, "Ask at start"): 0 saved, -1 back, -2 not saved, 1 no PS2 card */
void card_row_text(const game_t *g, char *out, int n);
int  card_have_32(void);	/* 0.97 test 8: any PS2 card on the hard disk (the name kept) */
/* 0.97 test 9: the Server row (dnspre.h): the popup (0 saved, -1 back, -2 not saved) and the row's value (1 = chosen) */
int  server_choose(const game_t *g);
int  server_row_text(const game_t *g, char *out, int n);
#endif
