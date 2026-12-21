/* 0.97 test 4: the per-game settings file on the console (gameset.h): its file operations, a game's key, and the
 * one-time move of the old files (card_pick.txt, psp_launcher.txt). */
#ifndef PRISM_APP_GAMESETIO_H
#define PRISM_APP_GAMESETIO_H
#include "games.h"
#include "gameset.h"

#define GS_OLD_CARDS	"/dev_hdd0/game/PRSM00001/USRDIR/card_pick.txt"
#define GS_OLD_PSPL	"/dev_hdd0/game/PRSM00001/USRDIR/psp_launcher.txt"

extern const gs_ops gs_console;
void gs_game_key(const game_t *g, char *out, int n);	/* the ID, else the file name hashed; OPL entries their own */
int  gs_game_get(const game_t *g, const char *k, char *out, int n);	/* 1 = set */
int  gs_game_set(const game_t *g, const char *k, const char *v);	/* NULL or "" = back to the default; 0 = saved */
int  gs_game_load(const game_t *g, gs_t *s);
int  gs_game_reset(const game_t *g);
/* at app start: the old files once. Then gs_old_live() is 0, and the old files are never read again */
void gs_start(void);
int  gs_old_live(void);
#endif
