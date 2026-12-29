/* The patch apply path, PURE part: a game's ONE picked file + the player's picks -> the text cht_launch_place writes for the
 * netemu module. No file I/O, no game_t. host/cht_apply_test.c. The files are read by cht_build.c. HANDOFF_cht99.md. */
#ifndef PRISM_CHT_APPLY_H
#define PRISM_CHT_APPLY_H
#include "cht_core.h"

/* why nothing is applied (for the one log line); CA_OK only when a body is returned */
enum { CA_OK = 0, CA_NOKEY, CA_NOPICKS, CA_NAMEDIFF, CA_NOSRC, CA_NOSERIAL, CA_NOMATCH, CA_BADSRC, CA_NONEON, CA_NOWAIT, CA_TOOBIG };

#define CA_ENGINE	CHT_E_NE2	/* ne_cheat.c, all code types */
#define CA_PAIRS	1024		/* its NE_CHEAT_PAIRS: one line more and it uses none */
#define CA_BODY		0x8000		/* its NE_CHT_BYTES: a file this long or longer is not used */
#define CA_WAITS	4		/* its NE_CHEAT_WAITS */

/* The picks file (USRDIR/patch_picks/<key>.txt), written by the screen when the player picks, while it has the game's program open:
 *   line 1                   the picked file's base name = the "cheat" value
 *   @crc XXXXXXXX            the program's PCSX2 checksum (pn_crc). A .pnach needs it: pn_file_matches judges the name by it
 *   @wait AAAAAAAA VVVVVVVV  1 to 4, from cht_emit_wait for these picks. A .pnach needs one: without it the module writes before
 *                            the game's program is in memory, and its @once lines are lost
 *   <nth>\t<name>            cht_picks_write's lines
 * So a start never reads the disc image. An image exchanged since then does not hold the wait words: nothing is written.
 *
 * PURE. serial = g->id. A .cht is this game's when its name starts with the serial or its text has an "/ID <serial>" header.
 * *skipped = picked cheats this engine cannot run, left out whole (log it). *why is set in every case.
 * Returns the body's length for cht_launch_place, or 0 = nothing applies. */
int cht_apply_build(const char *cheat_val, const char *picks_text, int picks_len, const char *src_text, int src_len,
		    const char *serial, char *out, int size, int *skipped, int *why);

/* 1 = this .cht is for that serial: its name starts with it, or its text has "/ID <serial>" */
int cht_is_for(const char *file, const char *text, int len, const char *serial);
int cht_name_serial(const char *file, const char *serial);	/* the name part of that alone */

#endif
