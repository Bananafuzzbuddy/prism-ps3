/* 0.97 test (Bananafuzzbuddy 12-17, through the manager: "a 32 MB card"): one 32 MB PS2 card made of four ORDINARY 8 MB
 * card files, shown in Prism as one card with four parts. lr/re_notes/vm2_banks_2026-12-17.md, design A: no
 * emulator patch; at a PS2 start Prism puts the chosen part's file name in slot 1 of the start block (ps2cap.c
 * ps2cap_card_set). Every part is a normal 8 MB .VM2 that the XMB, the emulators and Prism's own card code handle
 * as they always have: nothing over 8 MB is ever made in /dev_hdd0/savedata/vmc.
 *
 * A part's name is "<base> (k of 4)", k = 1..4. Four parts with the same base (any case) make one 32 MB card;
 * a part whose brothers are missing is shown as the ordinary card it is.
 * No console calls here: host/vmcbank_test.c builds this file on the PC. */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "vmcbank.h"

int vmc_bank_part(const char *name, char *base, int base_n)
{
#ifdef PRISM_NO_CARD32
	/* 0.97 release (Bananafuzzbuddy: no four-part 32 MB card until it is one file): no name is a part, so "X (k of 4)" files
	 * are four ordinary 8 MB cards, as in 0.96. Files on the disk are left as they are. */
	(void)name;
	if (base && base_n > 0)
		base[0] = 0;
	return 0;
#else
	size_t l = strlen(name);
	const char *t;

	if (l <= VMC_BANK_SUFFIX_LEN)
		return 0;
	t = name + l - VMC_BANK_SUFFIX_LEN;	/* " (k of 4)" */
	if (strncmp(t, " (", 2) || t[2] < '1' || t[2] > '0' + VMC_BANKS || strcmp(t + 3, " of 4)"))
		return 0;
	if (base)
		snprintf(base, (size_t)base_n, "%.*s", (int)(l - VMC_BANK_SUFFIX_LEN), name);
	return t[2] - '0';
#endif
}

void vmc_bank_name(const char *base, int k, char *out, int n)
{
	snprintf(out, (size_t)n, "%s (%d of 4)", base, k);
}

void vmc_bank_mark(const char *const *names, const int *ps1, int n, int *bank, int *head)
{
	int i, j, k;
	char bi[64], bj[64];	/* a card name is 28 characters at most (vmc.h VMC_NAME_MAX) */

	for (i = 0; i < n; i++)
	{
		bank[i] = 0;
		head[i] = -1;
	}
	for (i = 0; i < n; i++)
	{
		int at[VMC_BANKS + 1], got = 0;

		if (ps1[i] || vmc_bank_part(names[i], bi, sizeof bi) != 1)
			continue;
		for (k = 0; k <= VMC_BANKS; k++)
			at[k] = -1;
		for (j = 0; j < n; j++)
		{
			int p = ps1[j] ? 0 : vmc_bank_part(names[j], bj, sizeof bj);

			if (p && !strcasecmp(bi, bj))
			{
				if (at[p] >= 0)
					got = -100;	/* the same part twice (cannot happen in one folder: names are unique in any case) */
				else
				{
					at[p] = j;
					got++;
				}
			}
		}
		if (got != VMC_BANKS)
			continue;
		for (k = 1; k <= VMC_BANKS; k++)
		{
			bank[at[k]] = k;
			head[at[k]] = i;
		}
	}
}

/* a save folder's name to its game's ID: "BASLUS-20946GTA50000" -> "SLUS20946"; 0 = not a game's folder
 * (BWNETCNF, BADATA-SYSTEM, homebrew) */
static int folder_key(const char *dir, char out[10])
{
	int i;

	if (strlen(dir) < 12 || dir[0] != 'B' || dir[6] != '-')
		return 0;
	for (i = 0; i < 4; i++)
		if (dir[2 + i] < 'A' || dir[2 + i] > 'Z')
			return 0;
	for (i = 0; i < 5; i++)
		if (dir[7 + i] < '0' || dir[7 + i] > '9')
			return 0;
	memcpy(out, dir + 2, 4);
	memcpy(out + 4, dir + 7, 5);
	out[9] = 0;
	return 1;
}

/* a disc's ID as Prism reads it from SYSTEM.CNF: "SLUS_209.46" (also "SLUS-20946" or "SLUS20946") */
static int id_key(const char *id, char out[10])
{
	int o = 0;

	for (; *id && o < 9; id++)
	{
		char c = *id;

		if (c == '_' || c == '-' || c == '.')
			continue;
		if (c >= 'a' && c <= 'z')
			c = (char)(c - 32);
		if (o < 4 ? (c < 'A' || c > 'Z') : (c < '0' || c > '9'))
			return 0;
		out[o++] = c;
	}
	out[o] = 0;
	return o == 9 && !*id;
}

int vmc_bank_save_is_game(const char *dir, const char *id)
{
	char a[10], b[10];

	return id && folder_key(dir, a) && id_key(id, b) && !strcmp(a, b);
}

int vmc_bank_suggest(const vmc_bank_info *p, int n)
{
	int i, best = -1;

	for (i = 0; i < n; i++)
		if (p[i].has_game && (best < 0 || strcmp(p[i].newest, p[best].newest) > 0))
			best = i;
	return best;
}
