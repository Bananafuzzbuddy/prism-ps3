/* 0.97 test: the 32 MB card's part a PS2 start puts in slot 1 (cardpick.c) */
#ifndef PRISM_APP_CARDPICK_H
#define PRISM_APP_CARDPICK_H
#include "games.h"
/* just before a PS2 start: 0 = go on (ps2cap_card_set done: a part, or "" = the XMB's card); -1 = the player said not now */
int card_pick(const game_t *g);
/* 0.98 item 24 (cardpend.h): card_pick no longer writes to the card. After the Circle window: commit (the network copy into
 * a part and the Server row's setting, for the card card_pick chose for THIS game; nothing when there is no note).
 * A start that is cancelled or fails: drop. */
void card_pick_commit(const game_t *g);
void card_pick_drop(void);
/* 0.97 test 4: the game page (screens.c) */
int  card_choose(const game_t *g);	/* the popup (every PS2 card, "Ask at start"): 0 saved, -1 back, -2 not saved, 1 no PS2 card */
void card_row_text(const game_t *g, char *out, int n);
int  card_have_32(void);	/* 0.97 test 8: any PS2 card on the hard disk (the name kept) */
/* 0.99 (card2.h): slot 2's row. The popup (every PS2 card, "The XMB's card", "No card"): 0 saved, -1 back, -2 not
 * saved, 1 no PS2 card. The row's value: 1 = chosen (not the default, the XMB's card) */
int  card2_choose(const game_t *g);
int  card2_row_text(const game_t *g, char *out, int n);
/* 0.97 test 9: the Server row (dnspre.h): the popup (0 saved, -1 back, -2 not saved) and the row's value (1 = chosen) */
int  server_choose(const game_t *g);
int  server_row_text(const game_t *g, char *out, int n);
void server_table_ready(void);	/* 0.99: the table (built in, or dns_servers.txt) is loaded, once */
#endif
