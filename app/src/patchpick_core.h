/* The pick screen's half without drawing: which patch / cheat files are offered for one PS2 game, the copy onto the console, and what is
 * saved when the player picks (the picks file cht_apply.h describes, and the game's "cheat" setting). PRISM_PATCH_APPLY.
 * Files go through stdio; folder listing, unlink and rename come in through pp_ops. host/patchpick_test.c. */
#ifndef PRISM_PATCHPICK_CORE_H
#define PRISM_PATCHPICK_CORE_H
#include "games.h"
#include "cht_core.h"
#include "cht_build.h"

#define PP_OFFERS	64
#define PP_NAME		200		/* GS_VMAX: a longer name cannot be stored, so it is not offered */
#define PP_GOT_CHEATS	CB_GOT_CHEATS	/* the fetched cheat files' folder (cht_build.h) */
#define PP_SRC_MAX	(240 * 1024)	/* a file this long or longer is not offered (cht_launch.h CL_MAX) */
#define PP_READS	200		/* .cht files opened to look for an "/ID" line, for one press */

enum { PP_ISO, PP_STICK, PP_CONSOLE, PP_DOWN };	/* where: beside the game, a USB drive, the player's own on the console, downloaded */

typedef struct
{
	char path[480], name[PP_NAME];
	char stored[PP_NAME];		/* the name it has on the console, and in the settings file */
	int src, pnach;
} pp_offer;

typedef struct
{
	/* every plain file of a folder (not hidden); a folder that is not there = no call */
	void (*list)(const char *dir, void (*each)(void *ctx, const char *name, unsigned long long size), void *ctx);
	int (*mkdir)(const char *path);
	int (*unlink)(const char *path);			/* 0 = gone, or never there */
	int (*rename)(const char *from, const char *to);	/* the target does not exist */
} pp_ops;

typedef struct
{
	const char *serial;		/* g->id, not empty */
	const char *game_path;		/* the image on a drive the console mounts; NULL = nothing beside it can be read */
	const char *usb;		/* "/dev_usb00", then one digit */
	int has_crc;
	cht_u32 crc;			/* the game program's checksum (pn_crc) */
	/* out */
	int n;
	int need_crc;			/* .pnach files that may be this game's: read the program, then scan again */
	int other;			/* .pnach files for another version of this game (has_crc only) */
	int more;			/* 1 = a limit was reached: not every file was looked at */
	pp_offer o[PP_OFFERS];
} pp_scan_t;

/* in the order beside the game, USB drives, the console, downloaded. The same file twice is offered once. A downloaded one is left out
 * when the player's own of that name is on the console: the start would read that one. */
int pp_scan(const pp_ops *ops, pp_scan_t *s);

/* The text of the picks file for what is on in f, tried through cht_apply_build as a start does it.
 * elf: the game's program, for a .pnach (its @wait words). Length; 0 = nothing is on; -1 = it would not apply, *why = CA_*. */
int pp_make(const pp_offer *o, cht_u32 crc, const cht_file *f, const unsigned char *elf, int elf_len, const char *src, int src_len,
	    const char *serial, char *out, int size, int *why);

/* The file onto the console under its stored name. 0 = there (copied and read back, or already the same); 1 = a DIFFERENT file has that
 * name and replace is 0: nothing written; < 0 = failed, a file that was there is still there. */
int pp_copy(const pp_ops *ops, const pp_offer *o, const char *src, int src_len, int replace);

/* Saves the pick, the setting last; text NULL = everything off. 0 = saved. < 0 = failed: then nothing applies. */
int pp_commit(const pp_ops *ops, const game_t *g, const char *stored, const char *text, int len);

/* what is on for a game: the number of entries, 0 = none, -1 = its file is no longer on the console. name (PP_NAME) may be NULL */
int pp_status(const game_t *g, char *name);
/* 1 = some game's picks file (any game that ever had one, listed now or not) names this file and has an entry on. Other bytes under
 * that name would run in a start without a pick: the fetch (filesrc.c) leaves such a file as it is. */
int pp_in_use(const pp_ops *ops, const char *file);
void pp_status_text(int st, char *out, int n);		/* "2 on", "Off", "File is gone" */

int pp_read(const char *path, char *buf, int cap);	/* length, -1 not there, -2 too big / error */
#endif
