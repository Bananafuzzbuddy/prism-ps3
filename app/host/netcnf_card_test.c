/* netcnf_card_test: the network settings page's card path (src/netcnf.c + vmcw.c's vmc_ps2_files / vmc_ps2_rewrite)
 * on a COPY of a card. Judged outside this program by host/netcnf_card_test.sh (mymcplus + netcnf_card_check.py).
 *
 *   netcnf_card_test <backup dir> <card> show
 *   netcnf_card_test <backup dir> <card> noop                      nothing changed: nothing may be written
 *   netcnf_card_test <backup dir> <card> dns <combination> <ip>     set DNS 1 of a combination
 *   netcnf_card_test <backup dir> <card> add <from combination> <new name> <ip>   a copy, automatic address, DNS ip
 *   netcnf_card_test <backup dir> <card> del <combination>
 *   netcnf_card_test <backup dir> <card> fill <n>                   add n copies (room / limits) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vmc.h"
#include "netcnf.h"

static card_t card;

static int save_of(void)
{
	int i;

	for (i = 0; i < card.n; i++)
		if (!strcmp(card.saves[i].dir, NC_FOLDER))
			return i;
	return -1;
}

static int combo(nc_cfg *c, const char *name)
{
	int i;

	for (i = 0; i < c->n; i++)
		if (!strcmp(c->c[i].name, name))
			return i;
	return -1;
}

int main(int argc, char **argv)
{
	static vmc_file vf[NC_FILES];
	nc_file in[NC_FILES], out[NC_FILES];
	uint8_t *owned[NC_FILES];
	vmc_file wf[NC_FILES];
	nc_cfg cfg;
	char why[200];
	int si, n, i, nout, nown, k, r;

	if (argc < 4)
		return 2;
	vmc_bak_dir = argv[1];
	if (vmc_load(&card, argv[2]) || (si = save_of()) < 0)
	{
		printf("no card / no %s\n", NC_FOLDER);
		return 1;
	}
	n = vmc_ps2_files(&card, si, vf, NC_FILES, why, sizeof why);
	if (n < 0)
	{
		printf("read: %s\n", why);
		return 1;
	}
	for (i = 0; i < n; i++)
	{
		snprintf(in[i].name, sizeof in[i].name, "%s", vf[i].name);
		in[i].data = vf[i].data;
		in[i].len = vf[i].len;
	}
	if (nc_parse(in, n, &cfg, why, sizeof why))
	{
		printf("parse: %s\n", why);
		return 1;
	}
	if (!strcmp(argv[3], "show"))
	{
		for (i = 0; i < cfg.n; i++)
			printf("%s|%s|%s|%s|dhcp=%d|%s|%s|%s|%s|%s\n", cfg.c[i].name, cfg.c[i].label, cfg.c[i].net, cfg.c[i].ifc, cfg.c[i].dhcp,
			       cfg.c[i].addr, cfg.c[i].mask, cfg.c[i].gw, cfg.c[i].dns1, cfg.c[i].dns2);
		return 0;
	}
	if (!strcmp(argv[3], "dns") && argc > 5 && (k = combo(&cfg, argv[4])) >= 0)
		snprintf(cfg.c[k].dns1, NC_IP, "%s", argv[5]);
	else if (!strcmp(argv[3], "add") && argc > 6 && (k = combo(&cfg, argv[4])) >= 0)
	{
		k = nc_add_copy(&cfg, k, argv[5]);
		if (k < 0)
			return 1;
		cfg.c[k].dhcp = 1;
		snprintf(cfg.c[k].dns1, NC_IP, "%s", argv[6]);
		cfg.c[k].dns2[0] = 0;
	}
	else if (!strcmp(argv[3], "del") && argc > 4 && (k = combo(&cfg, argv[4])) >= 0)
		cfg.c[k].deleted = 1;
	else if (!strcmp(argv[3], "fill") && argc > 4)
	{
		int m = atoi(argv[4]);
		char nm[NC_NAME];

		for (i = 0; i < m; i++)
		{
			snprintf(nm, sizeof nm, "Fill %d", i);
			if (nc_add_copy(&cfg, 0, nm) < 0)
			{
				printf("add refused at %d (a card holds %d)\n", i, NC_MC_MAX);
				return 3;
			}
		}
	}
	else if (strcmp(argv[3], "noop"))
	{
		printf("bad arguments\n");
		return 2;
	}
	if (nc_build(in, n, &cfg, out, &nout, owned, &nown, why, sizeof why))
	{
		printf("build: %s\n", why);
		return 1;
	}
	if (!nown)
	{
		printf("nothing changed: nothing written\n");
		return 0;
	}
	for (i = 0; i < nout; i++)
	{
		snprintf(wf[i].name, sizeof wf[i].name, "%s", out[i].name);
		wf[i].data = out[i].data;
		wf[i].len = out[i].len;
	}
	{
		u8 st[8];

		vmc_stamp(1765190000ULL, st);
		r = vmc_ps2_rewrite(&card, si, wf, nout, st, why, sizeof why);
	}
	for (i = 0; i < nown; i++)
		free(owned[i]);
	vmc_files_free(vf, n);
	if (r)
	{
		printf("write: %s\n", why);
		return 1;
	}
	printf("written: %d file(s), %d changed\n", nout, nown);
	return 0;
}
