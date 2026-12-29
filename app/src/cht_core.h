/* PS2 cheat files for Prism: CHT/<game id>.cht, the PS2RD / OPL text format, raw (decrypted) codes.
 * Reads a file into a list of named cheats, says which engine can run each one, keeps the user's picks, and writes the
 * picked ones out for the netemu module. Plain C, no console calls: host/cht_test.c runs this file on the PC.
 * Cheats are OFF until picked. Master codes are always on (they are the engine's hook, not an effect).
 * Parsing follows OPL's src/cheatman.c, so a file means the same thing in both; the differences are listed in README.md. */
#ifndef PRISM_CHT_CORE_H
#define PRISM_CHT_CORE_H

typedef unsigned int cht_u32;

#define CHT_NAME	128		/* OPL CHEAT_NAME_MAX */
#define CHT_ITEMS	250		/* OPL MAX_CODES */
#define CHT_PAIRS	4096		/* this reader's limit for one file */

/* The engines. A cheat has one reason word for each: 0 = it runs there. */
enum { CHT_E_NE1, CHT_E_NE2, CHT_E_OPL, CHT_ENGINES };	/* NE1: ne_cht.c as shipped; NE2: ne_cheat.c, ne65cht (all types) */

#define CHT_R_TYPE	1	/* a code type this engine does not run (or 8 A B F, which none does) */
#define CHT_R_ALIGN	2	/* a 16 / 32-bit address that is not aligned */
#define CHT_R_CUT	4	/* a two-line code with its second line missing: it would eat the next cheat's line */
#define CHT_R_ZERO	8	/* OPL only: it drops / stops at a second line that starts 00000000 */
#define CHT_R_COUNT	16	/* a fill longer than the engine allows, or a copy / fill leaving the PS2's 32 MB */

typedef struct
{
	char name[CHT_NAME + 1];
	int first, n;			/* its pairs in pr[] */
	int nth;			/* 0-based: which of the cheats with this same name it is */
	int master;			/* always on */
	int on;				/* picked */
	int spill;			/* a D / E test reaches past the cheat's last line (into the next picked cheat) */
	int why[CHT_ENGINES];		/* CHT_R_* */
	int line;			/* the first line at fault, 0 = none */
} cht_item;

typedef struct
{
	cht_item it[CHT_ITEMS];
	int n;
	cht_u32 pr[CHT_PAIRS][2];
	int prline[CHT_PAIRS];
	unsigned char once[CHT_PAIRS];	/* 1 = after an "@once" line: run once when the game's program starts (pnach.c writes those) */
	int npr;
	int orphans;			/* code lines before any name (OPL drops them too) */
	int full;			/* 1 = the file did not fit; what was read is whole cheats only */
	int hooks;			/* 9-type lines in the master codes. 0: OPL runs nothing, netemu runs all the time */
	int encrypted;			/* 1 = most cheats hold words that are no raw code: an encrypted list */
} cht_file;

/* text need not end in NUL. Returns the number of cheats. */
int cht_parse(cht_file *f, const char *text, int len);

/* The user's picks, as text: one "<nth>\t<name>" line for each cheat that is on. Returns the length, < 0 = does not fit. */
int cht_picks_write(const cht_file *f, char *out, int size);
/* Sets on from such a text; every other cheat goes off. Returns how many picks no longer match a cheat. */
int cht_picks_read(cht_file *f, const char *text, int len);

/* The netemu module's file for this start: the master codes, then the picked cheats this engine (CHT_E_NE1 / NE2) can run,
 * under one "/ID serial" header. *pairs = code lines written, *skipped = picked cheats left out.
 * Returns the length; 0 = nothing picked, so no file is wanted; -1 does not fit in size; -2 bad serial; -3 over max_pairs. */
int cht_emit_ne(const cht_file *f, int engine, const char *serial, char *out, int size, int max_pairs, int *pairs, int *skipped);

/* A section of "@wait" lines for the front of that file: the module (ne65cht) writes nothing before these words of the game's program are in
 * memory. elf: the whole program the disc starts (SYSTEM.CNF's BOOT2). f[0..nf-1]: what was picked, as no word may be taken that a code
 * changes. Returns the length; 0 = no word found (then send no such section); -1 does not fit; -2 bad serial. */
int cht_emit_wait(const cht_file *const *f, int nf, const unsigned char *elf, int len, const char *serial, char *out, int size);

#endif
