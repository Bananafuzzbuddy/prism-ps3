#ifndef PRISM_NE_CHT_H
#define PRISM_NE_CHT_H
#include "ne.h"

/* Per-game EE patches from a FILE on the HDD (ne16, 12-01): one flash for every game. See ne_cht.c. */
#define NE_CHT_FILE	"/tmp/prism_ne.cht"	/* /dev_hdd0/tmp/prism_ne.cht */
#define NE_CHT_PEEKS	4
#define NE_CHT_NEEDLES	3
#define NE_CHT_HITS	4
#define NE_CHT_HOOKS	8

typedef struct
{
	u32 codes;		/* pairs in effect for this game (rejected ones kept as no-ops, so D's line counts hold) */
	u32 sections, matched;	/* "/ID" sections in the file, and how many named this disc */
	u32 hooks, rejected;	/* 9-type lines (hook words); lines the engine will not run */
	u32 hook_a[NE_CHT_HOOKS], hook_v[NE_CHT_HOOKS];	/* 9aaaaaaa vvvvvvvv: the game ELF the codes are for */
	u32 idle;		/* evals with no hook word in memory (another ELF is running): nothing done */
	u32 bad_line, bad_word;	/* the first rejected line: its number and its first word */
	u32 evals;		/* translator calls that ran the list */
	u32 conds, trues;	/* tests evaluated / true, summed over evals */
	u32 writes;		/* words that differed and were written */
	u32 first_true_pc, first_true_eval;	/* the block being translated when a test first held */
	u32 first_write_pc, first_write_eval;
	u32 peek_addr[NE_CHT_PEEKS], peek[NE_CHT_PEEKS];	/* cfg peek=: EE words sampled each eval (diag) */
	u32 npeek;
	u32 scan_next, scan_done;	/* cfg scan=1: EE 0x100000..0x2000000, 64 KB per eval */
	u32 nhits[NE_CHT_NEEDLES], hit[NE_CHT_NEEDLES][NE_CHT_HITS];
	char serial[16];
} ne_cht_stats;

extern ne_cht_stats ne_cht;

int  ne_cht_load(const char *serial, const char *peeks, int scan);	/* thread context, before the game runs */
/* shared with ne_cheat.c: the file format, and the text buffer (free again once ne_cht_load is back) */
#define NE_CHT_BYTES	32768
char *ne_cht_text(void);
int  ne_cht_pair(const char *s, u32 *a, u32 *b);
void ne_cht_norm(char *out, int n, const char *s, const char *end);
void ne_cht_header(const char *s, const char *end, char *id, int n);
void ne_cht_jit(u64 pc);		/* netemu's translator (SYS, under its JIT lock): no log, no I/O, no wait */
void ne_cht_report(void);		/* thread context: log what the translator recorded, once each */
int  ne_cht_live(char *out, int n);	/* the "cht live:" line (any context; reads counters only) */

#endif
