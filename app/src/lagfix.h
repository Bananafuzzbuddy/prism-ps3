/* 0.99: less input delay on the console (lagfix_core.h has the rule). A game's "off" lives in its settings file
 * under LAG_KEY, in Prism's own folder; it goes with the game page's Reset and when Prism is deleted. */
#ifndef PRISM_APP_LAGFIX_H
#define PRISM_APP_LAGFIX_H
#include "lagfix_core.h"
#include "games.h"

int lag_state(void);				/* vidset_core.h VID_ST_*: may it be offered and used on this console now */
int lag_game_off(const game_t *g);		/* 1 = this game's file says off; 0 = On (no file, no line, another word) */
int lag_game_set(const game_t *g, int off);	/* off 1 writes the word, 0 takes the line away. 0 = saved, -1 = not */
int lag_for(const game_t *g);			/* what a start of g is given: LAG_FIX_ON, or 0 = no line (the state is not
						   VID_ST_OK, the game's start does not read the file, or the game says off) */
#endif
