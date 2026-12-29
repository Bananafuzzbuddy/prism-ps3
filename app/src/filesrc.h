/* "Game files from your addresses": the player types an https address of their own for patch files (.pnach) and one for cheat files
 * (.cht), as for config files (cfgsrc.h), and fetches one game's file or every listed game's after one question. PRISM_FILE_FETCH
 * (needs PRISM_CONFIG_FETCH and PRISM_PATCH_APPLY). Prism names no site. The site is shown before it is asked; nothing is sent but
 * the requests themselves; the site's certificate must be good (net.c); a redirect is not followed. A file's name is built here from the
 * game's serial (and, for a patch file, its program's checksum), never taken from the site. What comes is checked (filesrc_core.h) and
 * kept where "Patches and cheats" (patchpick.h) lists it as downloaded, never in the player's own folders. Nothing is switched on by a
 * fetch, and a file whose entries are on for a game is neither replaced nor removed (other bytes under its name would run without a
 * pick). The log has the site's name and the file asked for, never the address: it can hold a key of the player's. */
#ifndef PRISM_FILESRC_H
#define PRISM_FILESRC_H
#include "cfgsrc.h"
#include "filesrc_core.h"
#define FS_ADDR_PATCH	CP_USR "/patch_address.txt"
#define FS_ADDR_CHEAT	CP_USR "/cheat_address.txt"
#define FS_DIR_PATCH	CP_USR "/patches"	/* patchpick_core.c lists it as "Downloaded" (cht_build.h CB_USR is the same folder) */
#define FS_DIR_CHEAT	CP_USR "/fetched_cheats"	/* patchpick_core.h PP_GOT_CHEATS: listed as "Downloaded" too; the player's own are in "cheats" */
#define FS_KEY_PATCH	"gotpatch"		/* the game's setting: the patch file fetched for it */
#ifdef PRISM_FILE_FETCH
void files_browse(void);			/* the Network row: config, patch and cheat files. Blocks; returns with the pad released */
int  files_row_text(char *out, int n);		/* "2 of 3 set"; 1 = one is set at least */
int  files_can_search(int kind);		/* 1 = that kind's address is set and usable */
int  files_has(const game_t *g, int kind);	/* 1 = a file fetched for this game is on the console */
void files_search(const game_t *g, int kind);	/* a game's "Patches and cheats" list: ask the address for this game's file */
#endif
#endif
