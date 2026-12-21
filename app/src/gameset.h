/* 0.97 test 4 (per-game Settings page, step 1; lr/game_settings/DESIGN_per_game_settings.md sections 5 and 7):
 * one small "key=value" file per game, /dev_hdd0/game/PRSM00001/USRDIR/games/<key>.txt. Plain C, no console calls:
 * the file operations that differ between the PS3 and a PC come in through gs_ops (host/gameset_test.c).
 * Only non-defaults are written; a missing line = the default. Written whole: "<key>.txt.new", read back, then put in
 * place. One file per game, so a broken write can only ever touch one game. */
#ifndef PRISM_APP_GAMESET_H
#define PRISM_APP_GAMESET_H

#define GS_DIR		"/dev_hdd0/game/PRSM00001/USRDIR/games"
#define GS_LINES	24
#define GS_KMAX		16
#define GS_VMAX		200
#define GS_FILE_MAX	2048
#define GS_KEY_MAX	48
#define GS_MIGRATED	".migrated"	/* in GS_DIR: the old files were read once */

typedef struct
{
	int (*mkdir)(const char *path);		/* 0 = made or already there */
	int (*unlink)(const char *path);	/* 0 = gone (or was never there) */
	int (*rename)(const char *from, const char *to);	/* 0 = done; the target does not exist */
	void (*written)(const char *tmp);	/* PC tests only (NULL on the console): runs between the write and the read-back */
} gs_ops;

typedef struct
{
	int n;
	char k[GS_LINES][GS_KMAX];
	char v[GS_LINES][GS_VMAX];
} gs_t;

/* the file's key: the title ID made file-safe (letters, digits, _ . - kept, anything else '_'); no ID: "N_" + FNV-1a 32
 * of the name in hex; OPL for Prism's entries: "OPL_" + the same hash. out >= GS_KEY_MAX. */
void gs_key(const char *id, const char *name, int opl, char *out, int n);
unsigned gs_fnv(const char *s);

/* 0 = read; 1 = no file (s empty); -1 = unreadable, too big, not ver=1, or a hashed key whose name= differs (s empty) */
int  gs_load(const char *dir, const char *key, const char *name, gs_t *s);
const char *gs_get(const gs_t *s, const char *k);	/* NULL = not set (the default) */
/* v NULL or "" removes the line. -1 = full, or a key/value that cannot be stored (empty key, '=', newline, too long) */
int  gs_set(gs_t *s, const char *k, const char *v);
/* writes ver=1, name=, then every line; nothing set: the file is removed. 0 = the file holds exactly this (read back) */
int  gs_save(const gs_ops *o, const char *dir, const char *key, const char *name, const gs_t *s);
int  gs_reset(const gs_ops *o, const char *dir, const char *key);	/* Settings for this game: Reset */
/* one setting of one game, straight from its file (NULL dir = GS_DIR); 1 = found, 0 = not set */
int  gs_get_one(const char *dir, const char *key, const char *name, const char *k, char *out, int n);
int  gs_set_one(const gs_ops *o, const char *dir, const char *key, const char *name, const char *k, const char *v);

/* the old per-game files, once: card_pick.txt ("<key>\t<file or ->") into card=, psp_launcher.txt ("<key>=<launcher>",
 * not "default") into pspl=. Only fills a setting the new file does not have. The old files are left untouched.
 * After the first run a marker file stops it running again. Returns the games written, or -1 (nothing marked). */
int  gs_migrate(const gs_ops *o, const char *dir, const char *cp_file, const char *pspl_file);
/* the old files' keys: is this a title ID (4 capitals, then digits with _ - . between) rather than a file name */
int  gs_looks_like_id(const char *s);

#endif
