/* Config apply: the game's Sony-format .CONFIG from the player's own installed PS2CONFIG pack, beside the image Prism mounts
 * ("<mounted>.CONFIG"), where the PS2 emulator reads it. PRISM_CONFIG_APPLY. Nothing is downloaded or shipped.
 * At most ONE file of Prism's is there at a time. CP_REC says which (path, size, hash) and is written BEFORE the file. Every start first
 * removes that one, if it is still exactly what Prism placed. A file that is not is the player's: never overwritten, never removed.
 * host/cfg_place_test.c */
#ifndef PRISM_CFG_PLACE_H
#define PRISM_CFG_PLACE_H
#include "games.h"

#ifndef CP_USR
#define CP_USR	"/dev_hdd0/game/PRSM00001/USRDIR"
#define CP_PACK	"/dev_hdd0/game/PS2CONFIG/USRDIR/CONFIG"
#define CP_LOG	"/dev_hdd0/tmp/prism_config.log"
#endif
#define CP_GOT	CP_USR "/configs"		/* <serial>.CONFIG: fetched by the player from their own address (cfgsrc.h); before the pack */
#define CP_REC	CP_USR "/config_placed.txt"
#define CP_TMP	CP_USR "/config_placed.new"	/* the file is made and read back here, then moved: never half a file beside a game */
#define CP_MAX	4096				/* a bigger one is not used */

enum { CP_NONE = 0, CP_PLACED = 1, CP_PLAYERS = 2, CP_E_OLD = -1, CP_E_REC = -2, CP_E_WRITE = -3, CP_E_MOVE = -4, CP_E_STALE = -5 };

/* At every PS2 start under netemu, before the mount, also with the setting off (on 0): the last start's file goes.
 * CP_PLACED; CP_NONE = off, or the pack has none; CP_PLAYERS = the player's own is there and is used; < 0 = failed, none of Prism's
 * for this game is there. CP_E_OLD: the last one could not be removed, but it stands beside another image. CP_E_STALE: it stands beside THIS
 * launcher image, so the game would run with the config of an earlier start: the caller must not start it. One log line. Never draws. */
int cfg_place_launch_file(const game_t *g, const char *mounted, int on);
/* When Prism opens: Prism's file beside the launcher image goes (it is placed again at the next start), so an older Prism does not use it for
 * every USB game. One beside a game's own image stays. 0 = none of Prism's is there now, -1 = it could not be removed */
int cfg_place_tidy(const char *launcher);
int cfg_place_is_ours(const char *config_path);	/* 1 = Prism placed this file, and it is unchanged */
int cfg_players_there(const char *mounted);	/* 1 = a config that is not Prism's stands beside that image: it is the one that is used */
int cfg_serial_ok(const char *s);		/* SLUS_212.43 and nothing else: it goes into paths and addresses */

#endif
