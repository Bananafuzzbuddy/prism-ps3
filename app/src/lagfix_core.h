/* 0.99: less input delay in PS2 games on the netemu (Bananafuzzbuddy 12-27: in 0.99, on by default, with an off switch per game).
 * The emulator (ne81fix, lr/netemu_lat81; repaired as ne82fix, lr/netemu_lat82) reads the controllers with every report and lines a finished picture up with
 * the TV when the start file says "fix=3" (ne_cfg.h); with no such line it does as the emulators before it. An
 * emulator that does not know the line ignores it. This is the part with no console calls (host/lagfix_test.c).
 *
 * There is no default in SETTINGS: a game is On unless its own settings file says "off". */
#ifndef PRISM_APP_LAGFIX_CORE_H
#define PRISM_APP_LAGFIX_CORE_H

#define LAG_KEY		"delay"		/* the per-game settings file's key (gameset.h); no line = On */
#define LAG_OFF_WORD	"off"		/* its only word */
#define LAG_FIX_ON	3		/* the start file's number: both parts, the controllers (1) and the picture (2).
					   The only number Prism ever writes; Off is NO line */

/* 1 for exactly "off"; 0 for NULL, "" and any other word: a file Prism cannot read leaves the game at On */
int lag_word_off(const char *w);
/* what one start is given: LAG_FIX_ON or 0 (no line). state_ok: lag_rule() said VID_ST_OK; game_ok: a start of this
 * game reads the start file at all (vidset_core.h vid_game_ok, the same starts as the picture size) */
int lag_value(int state_ok, int game_ok, const char *game_word);
/* May it be offered and used here? vidset_core.h's rule and its VID_ST_* answers, asked with this setting's own build
 * switch (build_app.sh PRISM_NE_LAGFIX: the netemu patch in the package reads the "fix=" line) */
int lag_rule(int build, int nonbc, int hen, int installed, int older, int exact);
/* what the row shows: "On" or "Off" */
const char *lag_label(int off);
/* the sentence for a row that cannot be used; NULL for VID_ST_OK. As vid_why: never sends the player to a row that
 * could cost them the netemu */
const char *lag_why(int st);
#endif
