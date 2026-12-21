/* 0.97 test 3: the network settings (BWNETCNF) onto the chosen card part at start: netcopy.h */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "netcopy.h"
#include "vmcbank.h"

#define NC_SAVE	"BWNETCNF"	/* netcnf.h NC_FOLDER */

int netcopy_has(const card_t *c)
{
	int i;

	if (!c || !c->ok || c->ps1)
		return -1;
	for (i = 0; i < c->n; i++)
		if (!strcmp(c->saves[i].dir, NC_SAVE))
			return i;
	return -1;
}

static int is_vm2(const char *f)
{
	size_t l = strlen(f);

	return l > 4 && !strcasecmp(f + l - 4, ".VM2");
}

static int add(const char *f, const char *part, const char **out, int n, int max)
{
	int i;

	if (!f || !f[0] || n >= max || !is_vm2(f) || !strcasecmp(f, part) || strchr(f, '/'))
		return n;
	for (i = 0; i < n; i++)
		if (!strcasecmp(out[i], f))
			return n;
	out[n] = f;
	return n + 1;
}

int netcopy_order(const char *part, const char *last, const char *xmb1, const char *const *all, int nall, const char **out, int max)
{
	static char p1[80];
	char base[80], nm[80];
	int n = 0, i;
	size_t l = strlen(part);

	if (!last)
		last = "";
	if (!xmb1)
		xmb1 = "";
	n = add(!strcmp(last, "-") ? xmb1 : last, part, out, n, max);
	n = add(xmb1, part, out, n, max);
	p1[0] = 0;
	if (l > 4 && l - 4 < sizeof nm)
	{
		memcpy(nm, part, l - 4);
		nm[l - 4] = 0;
		if (vmc_bank_part(nm, base, sizeof base) > 0)
		{
			vmc_bank_name(base, 1, nm, sizeof nm);
			snprintf(p1, sizeof p1, "%s.VM2", nm);
		}
	}
	n = add(p1, part, out, n, max);
	for (i = 0; i < nall; i++)
		n = add(all[i], part, out, n, max);
	return n;
}

int netcopy(const char *dir, const char *part, const char *const *src, int nsrc, char *used, int used_n, char *why, int why_n)
{
	card_t *to = (card_t *)calloc(1, sizeof(card_t)), *from = (card_t *)calloc(1, sizeof(card_t));
	char p[400];
	int r = NETCOPY_NOSRC, i;

	used[0] = 0;
	why[0] = 0;
	if (!to || !from)
	{
		snprintf(why, (size_t)why_n, "out of memory");
		free(to);
		free(from);
		return NETCOPY_FAILED;
	}
	snprintf(p, sizeof p, "%s/%s", dir, part);
	if (vmc_load(to, p) != 0 || !to->ok || to->ps1)
	{
		snprintf(why, (size_t)why_n, "the part could not be read");
		r = NETCOPY_FAILED;
	}
	else if (netcopy_has(to) >= 0)
		r = NETCOPY_HAD;
	else
		for (i = 0; i < nsrc; i++)
		{
			int si;

			snprintf(p, sizeof p, "%s/%s", dir, src[i]);
			if (vmc_load(from, p) != 0 || (si = netcopy_has(from)) < 0)
			{
				vmc_free(from);
				continue;
			}
			snprintf(used, (size_t)used_n, "%s", src[i]);
			if (vmc_copy(from, si, to, why, why_n) == 0)
				r = NETCOPY_COPIED;
			else
				r = strstr(why, "not enough room") ? NETCOPY_FULL : NETCOPY_FAILED;
			vmc_free(from);
			break;
		}
	vmc_free(to);
	free(to);
	free(from);
	return r;
}

void netcopy_line(char *out, int n, const char *src, const char *part, int r, const char *why)
{
	static const char *const w[] = { "copied", "had one", "no source", "full", "failed" };

	snprintf(out, (size_t)n, "netcopy: %s -> %s: %s%s%s", src && src[0] ? src : "-", part,
		r >= 0 && r <= NETCOPY_FAILED ? w[r] : "failed", r == NETCOPY_FAILED && why && why[0] ? " " : "",
		r == NETCOPY_FAILED && why ? why : "");
}
