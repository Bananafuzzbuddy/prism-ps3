/* 0.97 test: the 32 MB PS2 card = four ordinary 8 MB card files "<base> (1 of 4)" .. "<base> (4 of 4)" (vmcbank.c) */
#ifndef PRISM_APP_VMCBANK_H
#define PRISM_APP_VMCBANK_H

#define VMC_BANKS		4
#define VMC_BANK_SUFFIX_LEN	9	/* " (k of 4)" */
#define VMC_BANK_BASE_MAX	19	/* VMC_NAME_MAX - VMC_BANK_SUFFIX_LEN */

/* a card's name (without .VM2): 1..4 = it is that part, base[] gets the name before " (k of 4)"; 0 = not a part */
int  vmc_bank_part(const char *name, char *base, int base_n);
void vmc_bank_name(const char *base, int k, char *out, int n);
/* 0 = a 32 MB card may be called base (the four names are then valid card names); else why[] */
int  vmc_bank_base_ok(const char *base, char *why, int why_n);
/* names[n] (without .VM2 / .VM1), ps1[n]: bank[i] = 1..4 where card i is a part of a COMPLETE 32 MB card (all four
 * parts there, PS2), else 0; head[i] = the index of that card's part 1, else -1 */
void vmc_bank_mark(const char *const *names, const int *ps1, int n, int *bank, int *head);
/* 1 = the save folder dir ("BASLUS-20946GTA50000") is the game id ("SLUS_209.46") */
int  vmc_bank_save_is_game(const char *dir, const char *id);

/* what the part picker shows for one part */
typedef struct
{
	char file[64];		/* "<base> (k of 4).VM2" */
	int has_game;		/* a save of the game being started is on it */
	char newest[20];	/* its newest such save's date, "YYYY-MM-DD" ("" none) */
	int free_kb;
	int ok;			/* read and formatted */
} vmc_bank_info;
/* the part with the game's newest save (-1 none): the picker's first choice when nothing is remembered */
int  vmc_bank_suggest(const vmc_bank_info *p, int n);

#endif
