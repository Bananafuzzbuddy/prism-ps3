/* 0.99: the picture size a PS2 game is shown at (Bananafuzzbuddy 12-25): one setting per game, and one default in SETTINGS for
 * every game that has none of its own. This is the part with no console calls (host/vidset_test.c).
 *
 * The numbers are the emulators' own and the same on both kinds of console: the netemu module reads "video=N" from
 * prism_ne.cfg (ne_cfg.h); the helper for consoles with PS2 hardware takes the same N. An emulator that does not know
 * the setting ignores it. 0 is "as before this setting existed". */
#ifndef PRISM_APP_VIDSET_CORE_H
#define PRISM_APP_VIDSET_CORE_H

enum { VID_AUTO = 0, VID_NATIVE = 1, VID_720P = 2, VID_1080I = 3, VID_1080P = 4, VID_N = 5 };

#define VID_KEY	"video"		/* the per-game settings file's key (gameset.h); no line = this game follows the default */

/* the word kept in the files for v ("auto", "native", "720p", "1080i", "1080p"); NULL for anything else */
const char *vid_word(int v);
/* the word back to its number; -1 for NULL, "", or a word that is not one of the five (never guessed) */
int vid_parse(const char *s);
/* what the player reads: "Auto", "Native", "720p", "1080i", "1080p"; "Auto" for anything else */
const char *vid_label(int v);
/* the value one start uses: the game's own word if it is one of the five, else the default; a default out of range is
 * VID_AUTO. Always 0..4 */
int vid_resolve(const char *game_word, int dflt);
/* the per-game row steps through "follow the default" (-1), then the five: -1 -> 0 -> 1 -> 2 -> 3 -> 4 -> -1 */
int vid_next_game(int now);
/* the same row backwards (Left): -1 -> 4 -> 3 -> 2 -> 1 -> 0 -> -1; anything out of range -> -1 */
int vid_prev_game(int now);
/* the SETTINGS row steps through the five: 0 -> 1 -> 2 -> 3 -> 4 -> 0; anything out of range -> 0 */
int vid_next_default(int now);

/* May the setting be offered and used here? Only on the emulator that reads it:
 *   build      this package's netemu patch reads the "video=" line (build_app.sh PRISM_NE_VIDEO)
 *   nonbc      a console without PS2 hardware, with Cobra (check.h: chk.nonbc && chk.cobra)
 *   hen        check.h chk.hen (no netemu patch there)
 *   installed, older   chk.ne is NE_INSTALLED / NE_OLDER (ne_install.h)
 *   exact      ne_prism_exact(): the netemu in flash is exactly the one this package makes */
enum { VID_ST_OK = 0, VID_ST_NO_BUILD, VID_ST_NO_MODEL, VID_ST_NO_NETEMU, VID_ST_OLD_NETEMU, VID_ST_UNSURE };
int vid_rule(int build, int nonbc, int hen, int installed, int older, int exact);
/* does a start of THIS game read the setting: only a start Prism makes on its own netemu route writes the start
 * file (ne_gate.h ne_route). The drive's disc, a disc shortcut, OPL and a game on a card or in the drive start
 * another way and never see the line, so their pages have no row. family: check.c model_family() */
int vid_game_ok(int family, int kind, int where);
/* the sentence for a row that cannot be used; NULL for VID_ST_OK. Never sends the player to a row that could cost
 * them the netemu: the "cannot tell" case says to install the Prism .pkg again */
const char *vid_why(int st);
/* said when 720p, 1080i or 1080p is chosen; %s = its label. One line of a toast: 119 characters at most (screens.c
 * note[]), and it has to fit the screen's width in the small font (host/vid_render.sh measures) */
#define VID_NOTE_FMT	"%s: the PS3's Display Settings must allow it, or the picture stays as with Auto."
#endif
