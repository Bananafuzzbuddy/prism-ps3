/* The popups of the pick screen (patchpick.c): cardpop.h's box with its own pad loop. */
#ifndef PRISM_PATCHUI_H
#define PRISM_PATCHUI_H
#include "games.h"
#include "cardpop.h"

void pu_wait(const game_t *g, const char *title, const char *line);	/* one frame, "Please wait" */
void pu_wait_hint(const game_t *g, const char *title, const cardpop_row *r, const char *hint);	/* the same with a row and a hint of your own */
/* 1 = X on row *sel, 0 = Circle / Triangle (or the screen is gone). L1 / R1 go a page */
int  pu_list(const cardpop_row *r, int n, int *sel, const char *title, const char *sub, const char *hint);
void pu_message(const game_t *g, const char *title, const char *msg);	/* wrapped at 26 letters, 8 rows */
#endif
