/* "Game patches": the player picks a patch (.pnach) or cheat (.cht) file for a PS2 game and says which of its entries are on. The files
 * are the player's own: beside the game, on a USB drive (PRISM_PATCHES, PRISM_CHEATS) or already on the console. What is on is applied
 * at the game's next start under netemu (cht_build.h). PRISM_PATCH_APPLY. Each call blocks and returns with the pad released. */
#ifndef PRISM_PATCHPICK_H
#define PRISM_PATCHPICK_H
#include "games.h"

#ifdef PRISM_PATCH_APPLY
void patches_browse(void);			/* the Network row: the PS2 games, one per line, then patches_pick */
void patches_pick(const game_t *g);		/* one game */
int  patches_can(const game_t *g);		/* 1 = its start reads the file: a hard disk, USB or server game (ne_gate.h) */
int  patches_pick_text(const game_t *g, char *out, int n);	/* "2 on", "Off", "File is gone"; 1 = something is on */
int  patches_file_in_use(const char *file);	/* 1 = entries of a file with this name are on for a game (patchpick_core.h pp_in_use) */
int  patches_game_crc(const game_t *g, unsigned *crc);	/* the game program's checksum, as a .pnach file's name has it. 0 = read */
#endif
#endif
