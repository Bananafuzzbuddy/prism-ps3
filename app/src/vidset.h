/* 0.99: the picture size setting on the console (vidset_core.h has the values and the rules).
 * The default lives in VID_FILE, one word; no file = Auto. A game's own choice lives in its settings file under
 * VID_KEY. Both are kept in Prism's own folder and go when Prism is deleted. */
#ifndef PRISM_APP_VIDSET_H
#define PRISM_APP_VIDSET_H
#include "vidset_core.h"
#include "games.h"

#define VID_FILE	"/dev_hdd0/game/PRSM00001/USRDIR/video.txt"

int vid_default(void);			/* 0..4; no file, or a word that is not one of the five: VID_AUTO */
int vid_default_set(int v);		/* 0 = saved (VID_AUTO removes the file); the choice holds until Prism closes either way */
int vid_game(const game_t *g);		/* this game's own choice: 0..4, or -1 = it follows the default */
int vid_game_set(const game_t *g, int v);	/* v 0..4, or -1 = follow the default (the line is removed). 0 = saved */
int vid_for(const game_t *g);		/* what a start of g uses: 0..4; 0 whenever vid_state() is not VID_ST_OK or g cannot have it */
int vid_game_can(const game_t *g);	/* 1 = a start of g reads the setting (vidset_core.h vid_game_ok); 0 = its page has no row */
int vid_state(void);			/* vidset_core.h VID_ST_*: may the setting be offered and used on this console now */
#endif
