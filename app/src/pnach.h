/* PCSX2 patch files (.pnach) for Prism: widescreen, 480p, 60 fps and other per-game patches the user supplies.
 * Turns a file into the same text cht_parse reads (a name line, then code lines), so picking, saving the picks and writing the
 * netemu module's file work as they do for cheats. Plain C, no console calls. What a line means follows PCSX2's Patch.cpp. */
#ifndef PRISM_PNACH_H
#define PRISM_PNACH_H
#include "cht_core.h"

#define PN_GROUPS	128
#define PN_LINES	8192		/* patch lines in one file */

enum { PN_OTHER, PN_WIDE, PN_PROGRESSIVE, PN_NOINTERLACE, PN_FPS };	/* guessed from the name, for grouping on screen only */

/* why a group is not converted (none of it is: half a patch can break the game) */
#define PN_R_SYNTAX	1	/* a patch line PCSX2 would not read either */
#define PN_R_IOP	2	/* changes the sound / input processor's memory: no engine here reaches it */
#define PN_R_SEARCH	4	/* dpatch: searches the code as it is translated */
#define PN_R_ADDR	8	/* outside the PS2's 32 MB (scratchpad, hardware registers) */
#define PN_R_TYPE	16	/* a code no engine here runs, or that does nothing in PCSX2 */
#define PN_R_CHAIN	32	/* a pointer write through more than one pointer */
#define PN_R_ORDER	64	/* tests and writes mixed in a way the code list cannot say */
#define PN_R_FULL	256	/* more lines than fit, or one fill / copy longer than the engine allows */
/* converted, but the user should know */
#define PN_W_ONCE	1	/* has lines that run once at the start ("@once"): needs the module ne65cht and cht_emit_wait */
#define PN_W_STRETCH	2	/* the picture must be stretched to the whole 16:9 screen by the TV or the PS3 */

typedef struct
{
	char name[CHT_NAME + 1];	/* as it stands in the output: the name cht_parse will give */
	int kind, why, warn;
	int line;			/* the first line at fault, 0 = none */
	int codes;			/* code lines written */
} pn_group;

typedef struct
{
	pn_group g[PN_GROUPS];
	int n, converted;
	int full;			/* 1 = more groups than fit, the rest is left out */
} pn_info;

/* Returns the length of the text in out, < 0 = it does not fit. */
int pn_convert(const char *text, int len, char *out, int size, pn_info *info);

/* PCSX2 names its files SLUS-20946_2C6BE434.pnach, or 2C6BE434.pnach. 1 = this one is for that game and that program. */
int pn_file_matches(const char *file, const char *serial, cht_u32 crc);

/* The checksum in that name: all little-endian words of the program on the disc (SYSTEM.CNF's BOOT2), xored. Start with crc 0;
 * every part but the last must be a multiple of 4 bytes. */
cht_u32 pn_crc(cht_u32 crc, const unsigned char *p, int len);

#endif
