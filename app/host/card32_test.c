/* card32_test: the TRUE 32 MB PS2 card (one file with the mark, src/vmc.h) in the app's card code, on the PC.
 * Judged by host/card32_test.sh from outside: against lr/netemu_card32/mk32mb.py (the reference the netemu side
 * loads), and against the cards two games wrote on the slim on 2026-12-24.
 *
 *   card32_test img32 <out file> <16 hex digits: the stamp>   the file, as vmc_new_ps2_32_image makes it
 *   card32_test img8  <out file> <16 hex digits>              the 8 MB card (must not have changed)
 *   card32_test new32 <dir> <name> <unix seconds>             vmc_new32; prints "r <code> <why>"
 *   card32_test is32 <file>                                   vmc_file_is32: prints 0 or 1
 *   card32_test load <card>                                   "ok N ps1 N big N busy N saves N free N", then the saves
 *   card32_test copy <backup dir> <from card> <save> <to card>
 *   card32_test delete <backup dir> <card> <save>
 *   card32_test import <backup dir> <card> <file.psu>
 *   card32_test export <card> <save> <out.psu>
 *   card32_test readfile <card> <save> <file name>            vmc_read_file: "len N sum S" or "none"
 *   card32_test load <card> count                             + "listed N more N with icon data N"
 *   card32_test importall <backup dir> <card> <file.psu>...   each file in turn, the card read again before each (as
 *                                                             the screen does); prints "done N failed N <first why>"
 *   card32_test addfile <backup dir> <card> <save> <name> <bytes>   a file added to a save through vmc_ps2_files +
 *                                                             vmc_ps2_rewrite (what a network setting written at a
 *                                                             game's start does, src/netcnf.c, dnspre.c)
 *   card32_test files <card> <save>                           the save's files: name, length, sum of its bytes
 *   card32_test keep <dir>                                    every card of the folder asked for in turn, as the Memory
 *                                                             Card screen does: what stayed in memory */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vmc.h"

static int write_file(const char *p, const u8 *d, long n)
{
	FILE *f = fopen(p, "wb");

	if (!f || fwrite(d, 1, n, f) != (size_t)n)
		return 3;
	return fclose(f) ? 3 : 0;
}

static int stamp_of(const char *hex, u8 st[8])
{
	int i;

	if (strlen(hex) != 16)
		return -1;
	for (i = 0; i < 8; i++)
	{
		unsigned v;

		sscanf(hex + 2 * i, "%2x", &v);
		st[i] = (u8)v;
	}
	return 0;
}

static int find(card_t *c, const char *dir)
{
	int i;

	for (i = 0; i < c->n; i++)
		if (!strcmp(c->saves[i].dir, dir))
			return i;
	return -1;
}

int main(int argc, char **argv)
{
	static card_t a, b;
	char why[200] = "";
	u8 st[8];
	int r, i;

	if (argc >= 4 && !strcmp(argv[1], "img32"))
	{
		u8 *img = malloc(VMC_PS2_32_BYTES);

		if (!img || stamp_of(argv[3], st))
			return 2;
		vmc_new_ps2_32_image(img, st);
		return write_file(argv[2], img, VMC_PS2_32_BYTES);
	}
	if (argc >= 4 && !strcmp(argv[1], "img8"))
	{
		u8 *img = malloc(VMC_PS2_BYTES);

		if (!img || stamp_of(argv[3], st))
			return 2;
		vmc_new_ps2_image(img, st);
		return write_file(argv[2], img, VMC_PS2_BYTES);
	}
	if (argc >= 5 && !strcmp(argv[1], "new32"))
	{
		r = vmc_new32(argv[2], argv[3], strtoull(argv[4], NULL, 10), why, sizeof why);
		printf("r %d %s\n", r, why);
		return 0;
	}
	if (argc >= 3 && !strcmp(argv[1], "is32"))
	{
		printf("%d\n", vmc_file_is32(argv[2]));
		return 0;
	}
	if (argc >= 3 && !strcmp(argv[1], "load"))
	{
		r = vmc_load(&a, argv[2]);
		printf("ok %d ps1 %d big %d busy %d saves %d free %d\n", a.ok, a.ps1, a.big, a.busy, a.n, a.free_kb);
		if (argc >= 4 && !strcmp(argv[3], "count"))
		{
			int icons = 0;

			for (i = 0; i < a.n; i++)
				icons += a.saves[i].px != NULL || a.saves[i].v != NULL;
			printf("listed %d more %d with icon data %d\n", a.n, a.more, icons);
			return 0;
		}
		for (i = 0; i < a.n; i++)
			printf("  %s %u bytes %d files slot %d\n", a.saves[i].dir, a.saves[i].bytes, a.saves[i].nfiles, a.saves[i].slot);
		return 0;
	}
	if (argc >= 6 && !strcmp(argv[1], "copy"))
	{
		vmc_bak_dir = argv[2];
		vmc_load(&a, argv[3]);
		vmc_load(&b, argv[5]);
		i = find(&a, argv[4]);
		r = i < 0 ? -99 : vmc_copy(&a, i, &b, why, sizeof why);
		printf("r %d %s\n", r, why);
		return 0;
	}
	if (argc >= 5 && !strcmp(argv[1], "delete"))
	{
		vmc_bak_dir = argv[2];
		vmc_load(&a, argv[3]);
		i = find(&a, argv[4]);
		r = i < 0 ? -99 : vmc_delete(&a, i, why, sizeof why);
		printf("r %d %s\n", r, why);
		return 0;
	}
	if (argc >= 5 && !strcmp(argv[1], "import"))
	{
		vmc_bak_dir = argv[2];
		vmc_load(&a, argv[3]);
		r = vmc_import_psu(argv[4], &a, why, sizeof why);
		printf("r %d %s\n", r, why);
		return 0;
	}
	if (argc >= 5 && !strcmp(argv[1], "readfile"))
	{
		u32 len = 0, k;
		unsigned long sum = 0;
		u8 *d;

		vmc_load(&a, argv[2]);
		i = find(&a, argv[3]);
		d = i < 0 ? NULL : vmc_read_file(&a, &a.saves[i], argv[4], &len);
		for (k = 0; d && k < len; k++)
			sum += d[k];
		if (d)
			printf("len %u sum %lu\n", (unsigned)len, sum);
		else
			printf("none\n");
		free(d);
		return 0;
	}
	if (argc >= 5 && !strcmp(argv[1], "importall"))
	{
		int done = 0, failed = 0;
		char first[200] = "";

		vmc_bak_dir = argv[2];
		for (i = 4; i < argc; i++)
		{
			vmc_load(&a, argv[3]);
			if (vmc_import_psu(argv[i], &a, why, sizeof why) == 0)
				done++;
			else if (!failed++)
				snprintf(first, sizeof first, "%s", why);
			vmc_free(&a);
		}
		printf("done %d failed %d %s\n", done, failed, first);
		return 0;
	}
	if (argc >= 5 && !strcmp(argv[1], "export"))
	{
		vmc_load(&a, argv[2]);
		i = find(&a, argv[3]);
		r = i < 0 ? -99 : vmc_export_psu(&a, i, argv[4], why, sizeof why);
		printf("r %d %s\n", r, why);
		return 0;
	}
	if (argc >= 7 && !strcmp(argv[1], "addfile"))
	{
		static vmc_file f[64];
		long len = atol(argv[6]), k;
		int n;

		vmc_bak_dir = argv[2];
		vmc_load(&a, argv[3]);
		i = find(&a, argv[4]);
		n = i < 0 ? -1 : vmc_ps2_files(&a, i, f, 63, why, sizeof why);
		if (n < 0)
		{
			printf("r -99 %s\n", why);
			return 0;
		}
		memset(&f[n], 0, sizeof f[n]);
		snprintf(f[n].name, sizeof f[n].name, "%s", argv[5]);
		f[n].len = (u32)len;
		f[n].data = malloc(len ? len : 1);
		for (k = 0; k < len; k++)
			f[n].data[k] = (u8)(k * 7 + 3);
		memset(st, 0x11, 8);
		r = vmc_ps2_rewrite(&a, i, f, n + 1, st, why, sizeof why);
		printf("r %d %s\n", r, why);
		return 0;
	}
	if (argc >= 4 && !strcmp(argv[1], "files"))
	{
		static vmc_file f[64];
		int n;

		vmc_load(&a, argv[2]);
		i = find(&a, argv[3]);
		n = i < 0 ? -1 : vmc_ps2_files(&a, i, f, 64, why, sizeof why);
		printf("n %d %s\n", n, why);
		for (i = 0; i < n; i++)
		{
			unsigned long sum = 0;
			u32 k;

			for (k = 0; k < f[i].len; k++)
				sum += f[i].data[k];
			printf("  %s %u %lu\n", f[i].name, (unsigned)f[i].len, sum);
		}
		return 0;
	}
	if (argc >= 3 && !strcmp(argv[1], "keep"))
	{
		/* as the Memory Card screen does: card k on screen with a copy target (vmc_focus), then card k on screen and
		 * its neighbour read ahead (vmc_prefetch). After each call: at most VMC_KEEP cards and VMC_KEEP_BYTES bytes
		 * are held, unless only the cards that call protects are left. */
		long most = 0;
		int n = vmc_list_dir(argv[2]), k, round, step, most_n = 0, beyond = 0, ahead32 = 0;

		for (round = 0; round < 2; round++)
			for (k = 0; k < n; k++)
				for (step = 0; step < 2; step++)
				{
					int p1 = k, p2 = step ? (k + 1) % n : (k + 3) % n, cnt = 0, loose = 0;
					long held = 0;

					if (step)
					{
						if (!vmc_prefetch(p2, k))
							continue;	/* nothing was read (in memory already, or a 32 MB card): nothing to judge */
						ahead32 += cards[p2].big;
					}
					else
						vmc_focus(k, p2);
					if (!cards[k].loaded || !cards[k].raw || (!step && (!cards[p2].loaded || !cards[p2].raw)))
					{
						printf("FAIL a card that call must keep is not in memory (card %d, step %d)\n", k, step);
						return 1;
					}
					for (i = 0; i < n; i++)
						if (cards[i].loaded && cards[i].raw)
						{
							held += cards[i].len;
							cnt++;
							loose += i != p1 && i != p2;
						}
					if (held > most)
						most = held;
					if (cnt > most_n)
						most_n = cnt;
					if ((cnt > VMC_KEEP || held > VMC_KEEP_BYTES) && loose)
						beyond++;
				}
		printf("cards %d most in memory %d, most bytes %ld, 32 MB cards read ahead %d, times more was kept than the rule allows %d\n",
			n, most_n, most, ahead32, beyond);
		return 0;
	}
	return 2;
}
