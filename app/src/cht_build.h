/* The patch apply path on the console: this game's picked patch or cheat file -> /dev_hdd0/tmp/prism_cheats.cht. PRISM_PATCH_APPLY.
 * Reads only the console's USRDIR, by the stored name: no folder scan, no USB drive, no disc image. */
#ifndef PRISM_CHT_BUILD_H
#define PRISM_CHT_BUILD_H
#include "games.h"

#ifndef CB_USR
#define CB_USR	"/dev_hdd0/game/PRSM00001/USRDIR"
#define CB_OUT	"/dev_hdd0/tmp/prism_cheats.cht"
#define CB_LOG	"/dev_hdd0/tmp/prism_patches.log"
#endif
#define CB_PICKS	CB_USR "/patch_picks"
#define CB_GOT_CHEATS	"fetched_cheats"	/* under CB_USR: cheat files fetched from the player's address (filesrc.h), never in the player's own "cheats" */

/* At every PS2 start under netemu. The last start's file goes first, always. 1 = this start's file is there, read back;
 * 0 = none for this game, or the netemu in flash is not this package's (ne_prism_exact); < 0 = failed (CL_E_*). One log line. Never draws, asks or stops a start. */
int  cht_build_launch_file(const game_t *g);
/* its picks file: CB_PICKS/<the settings file's name> */
void cht_picks_path(const game_t *g, char *p, int n);
/* Reset: this game's picks file goes. */
void cht_game_forget(const game_t *g);

#endif
