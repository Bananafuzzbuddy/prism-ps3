/* The player's own addresses for patch (.pnach) and cheat (.cht) files: the file asked for one game, the path asked, and what may be kept.
 * Pure C; host/filesrc_test.c. PRISM_FILE_FETCH. The address rules are cfgsrc_core.h's (cs_parse): the same box, the same refusals.
 * Prism names no site and builds every file name itself: nothing of a site's answer goes into a path on the console. */
#ifndef PRISM_FILESRC_CORE_H
#define PRISM_FILESRC_CORE_H
#include "cfgsrc_core.h"

enum { FS_PATCH, FS_CHEAT, FS_KINDS };
#define FS_BODY_MAX	(240 * 1024 - 1)	/* a bigger answer is not kept: the pick screen offers no file of 240 KB or more (patchpick_core.h PP_SRC_MAX) */
#define FS_NAME		40

/* The file asked for a game: FS_PATCH "SLUS-21243_01B2FA7F.pnach" (crc: the game program's checksum, the name the usual .pnach collections use),
 * FS_CHEAT "SLUS_212.43.cht" (the PS2RD / OPL name). Length; -1 = the serial is not 4 capitals, '_', 3 digits, '.', 2 digits; -2 = out too small */
int fs_file_name(int kind, const char *serial, unsigned crc, char *out, int n);
/* the path asked: the address up to where the file goes, then the file. Length; -1 = it does not fit */
int fs_request(const cs_addr *a, const char *file, char *out, int n);
/* What an answer is. FS_OK: a file of its kind that Prism can use: text, not a web page, and for FS_PATCH a line that starts with
 * "patch=" (pn_fetch_core.h pn_accept's rule), for FS_CHEAT one named cheat with a raw code line at least (cht_core.h).
 * FS_BLANK: no bytes. FS_BIG: over FS_BODY_MAX. FS_NOT: binary, a web page, a "404" text. FS_EMPTY: text with nothing in it that
 * Prism can use (a patch file of titles and picture settings only; a list without codes). FS_ENCRYPTED: a cheat list whose codes are encrypted.
 * The last two are the site's file, not a failure of the site. Nothing but FS_OK is kept. */
enum { FS_OK, FS_BLANK, FS_BIG, FS_NOT, FS_EMPTY, FS_ENCRYPTED };
int fs_accept(int kind, const char *b, int len);
const char *fs_why(int kind, int code);	/* in words; NULL for FS_OK */
#endif
