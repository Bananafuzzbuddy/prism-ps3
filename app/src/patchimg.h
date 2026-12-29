/* A PS2 game's image as one reader, wherever it is: a file the console mounts (whole or in parts), or a card / exFAT USB drive read
 * by Prism itself. For the pick screen (patchpick.c). */
#ifndef PRISM_PATCHIMG_H
#define PRISM_PATCHIMG_H
#include "games.h"
#include "ps2parts.h"

typedef struct { int raw; ps2p_t p; } img_t;

int  img_open(img_t *m, const game_t *g);	/* 0 = open */
int  img_rd(void *ctx, unsigned long long off, unsigned char *buf, unsigned len);	/* pn_fetch_core.h pn_rd; ctx = img_t */
void img_close(img_t *m);
#endif
