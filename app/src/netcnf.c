/* netcnf.c: see netcnf.h. Pure C, no PS3 calls: the same file runs in the host tests (host/netcnf_test.c). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "netcnf.h"

#define HDR	"# <Sony Computer Entertainment Inc.>\n\n"
#define TXT_MAX	4096
#define IDX_MAX	64

/* ------------------------------------------------------------------ the encoding */
void nc_decode(const uint8_t *in, uint32_t n, uint8_t *out)
{
	uint32_t i;

	for (i = 0; i + 1 < n; i += 2)
	{
		uint16_t v = (uint16_t)((in[i] | (in[i + 1] << 8)) ^ 0xFFFF);

		v = (uint16_t)((v >> 1) | (v << 15));
		out[i] = (uint8_t)v;
		out[i + 1] = (uint8_t)(v >> 8);
	}
	if (n & 1)
	{
		uint8_t v = (uint8_t)(in[n - 1] ^ 0xFF);

		out[n - 1] = (uint8_t)((v >> 1) | (v << 7));
	}
}

void nc_encode(const uint8_t *in, uint32_t n, uint8_t *out)
{
	uint32_t i;

	for (i = 0; i + 1 < n; i += 2)
	{
		uint16_t v = (uint16_t)(in[i] | (in[i + 1] << 8));

		v = (uint16_t)(((v << 1) | (v >> 15)) ^ 0xFFFF);
		out[i] = (uint8_t)v;
		out[i + 1] = (uint8_t)(v >> 8);
	}
	if (n & 1)
	{
		uint8_t v = in[n - 1];

		out[n - 1] = (uint8_t)(((v << 1) | (v >> 7)) ^ 0xFF);
	}
}

int nc_ip_ok(const char *s)
{
	int parts = 0;

	if (!s || !*s)
		return 0;
	while (*s)
	{
		int v = 0, digits = 0;

		while (*s >= '0' && *s <= '9')
		{
			v = v * 10 + (*s++ - '0');
			if (++digits > 3)
				return 0;
		}
		if (!digits || v > 255)
			return 0;
		parts++;
		if (*s == '.')
		{
			s++;
			if (!*s)
				return 0;
		}
		else if (*s)
			return 0;
	}
	return parts == 4;
}

/* ------------------------------------------------------------------ helpers */
static int is_dat(const char *name)
{
	size_t n = strlen(name);

	return n > 4 && !strcmp(name + n - 4, ".dat");
}

static const nc_file *find(const nc_file *f, int nf, const char *name)
{
	int i;

	for (i = 0; i < nf; i++)
		if (!strcmp(f[i].name, name))
			return &f[i];
	return NULL;
}

/* a file's text (decoded if .dat), NUL-terminated, into t[TXT_MAX]; its length or -1 */
static int text_of(const nc_file *f, char *t)
{
	if (!f || f->len >= TXT_MAX)
		return -1;
	if (is_dat(f->name))
		nc_decode(f->data, f->len, (uint8_t *)t);
	else
		memcpy(t, f->data, f->len);
	t[f->len] = 0;
	return (int)f->len;
}

/* the n-th "quoted" string of a line (0-based) into out */
static int quoted(const char *line, int n, char *out, int out_n)
{
	const char *p = line;
	int i;

	for (i = 0; i <= n; i++)
	{
		const char *q = strchr(p, '"'), *e;

		if (!q || !(e = strchr(q + 1, '"')))
			return -1;
		if (i == n)
		{
			int len = (int)(e - q - 1);

			if (len >= out_n)
				return -1;
			memcpy(out, q + 1, (size_t)len);
			out[len] = 0;
			return 0;
		}
		p = e + 1;
	}
	return -1;
}

static void copy_word(char *out, int out_n, const char *s)
{
	int i = 0;

	while (*s == ' ')
		s++;
	if (*s == '"')
		s++;
	while (*s && *s != '"' && *s != ' ' && *s != '\n' && i < out_n - 1)
		out[i++] = *s++;
	out[i] = 0;
}

typedef struct
{
	int type;
	char flag[8];
	char file[33];
	char name[NC_NAME];
	int gone;
} idx_t;

static int idx_parse(const nc_file *f, int nf, idx_t *ix, char *why, int why_n)
{
	const nc_file *x = find(f, nf, NC_FOLDER);
	char t[TXT_MAX], *line, *save = NULL;
	int n = 0;

	if (!x || text_of(x, t) < 0)
	{
		snprintf(why, why_n, "the network settings' list (BWNETCNF) is missing");
		return -1;
	}
	for (line = strtok_r(t, "\n", &save); line; line = strtok_r(NULL, "\n", &save))
	{
		char *a = strchr(line, ','), *b = a ? strchr(a + 1, ',') : NULL, *c = b ? strchr(b + 1, ',') : NULL;

		if (!*line)
			continue;
		if (!a || !b || !c || n >= IDX_MAX || b - a - 1 >= 8 || c - b - 1 >= 33)
		{
			snprintf(why, why_n, "the network settings' list has a line Prism does not understand");
			return -1;
		}
		memset(&ix[n], 0, sizeof ix[n]);
		ix[n].type = atoi(line);
		memcpy(ix[n].flag, a + 1, (size_t)(b - a - 1));
		memcpy(ix[n].file, b + 1, (size_t)(c - b - 1));
		snprintf(ix[n].name, sizeof ix[n].name, "%s", c + 1);
		n++;
	}
	return n;
}

/* ------------------------------------------------------------------ reading */
static void ifc_fields(const char *t, nc_combo *c)
{
	char buf[TXT_MAX], *line, *save = NULL;
	int ns = 0;

	c->dhcp = 0;
	c->addr[0] = c->mask[0] = c->gw[0] = c->dns1[0] = c->dns2[0] = 0;
	snprintf(buf, sizeof buf, "%s", t);
	for (line = strtok_r(buf, "\n", &save); line; line = strtok_r(NULL, "\n", &save))
	{
		if (!strcmp(line, "dhcp"))
			c->dhcp = 1;
		else if (!strcmp(line, "-dhcp"))
			c->dhcp = 0;
		else if (!strncmp(line, "address ", 8))
			copy_word(c->addr, NC_IP, line + 8);
		else if (!strncmp(line, "netmask ", 8))
			copy_word(c->mask, NC_IP, line + 8);
		else if (!strncmp(line, "route add -net 0.0.0.0 gw ", 26))
			copy_word(c->gw, NC_IP, line + 26);
		else if (!strncmp(line, "nameserver add ", 15))
			copy_word(ns++ ? c->dns2 : c->dns1, NC_IP, line + 15);
	}
}

int nc_parse(const nc_file *f, int nf, nc_cfg *cfg, char *why, int why_n)
{
	idx_t ix[IDX_MAX];
	int n = idx_parse(f, nf, ix, why, why_n), i;

	memset(cfg, 0, sizeof *cfg);
	cfg->top = -1;
	if (n < 0)
		return -1;
	for (i = 0; i < n; i++)
	{
		char t[TXT_MAX], *line, *save = NULL;
		nc_combo *c;

		if (ix[i].type != 0)
			continue;
		if (cfg->n >= NC_COMBOS)
			break;
		c = &cfg->c[cfg->n];
		memset(c, 0, sizeof *c);
		snprintf(c->name, sizeof c->name, "%s", ix[i].name);
		snprintf(c->net, sizeof c->net, "%s", ix[i].file);
		if (text_of(find(f, nf, ix[i].file), t) < 0)
			continue;	/* a listed file that is not there: left alone, not shown */
		for (line = strtok_r(t, "\n", &save); line; line = strtok_r(NULL, "\n", &save))
			if (!strncmp(line, "interface ", 10))
			{
				quoted(line, 1, c->ifc, sizeof c->ifc);
				quoted(line, 2, c->dev, sizeof c->dev);
			}
		if (!c->ifc[0] || text_of(find(f, nf, c->ifc), t) < 0)
			continue;
		ifc_fields(t, c);
		{
			int m;

			for (m = 0; m < n; m++)
				if (ix[m].type == 1 && !strcmp(ix[m].file, c->ifc))
					snprintf(c->label, sizeof c->label, "%s", ix[m].name);
		}
		cfg->n++;
	}
	if (!cfg->n)
	{
		snprintf(why, why_n, "no network setting on this card that Prism can read");
		return -1;
	}
	return 0;
}

/* N of "Combination<N>" (1..NC_MC_MAX), else 0 */
static int combo_num(const char *name)
{
	int v;
	char tail;

	if (strncmp(name, "Combination", 11) || name[11] < '1' || name[11] > '9')
		return 0;
	if (sscanf(name + 11, "%d%c", &v, &tail) != 1)
		return 0;
	return v >= 1 && v <= NC_MC_MAX ? v : 0;
}

int nc_fix_names(nc_cfg *cfg)
{
	int taken[NC_MC_MAX + 2], bad[NC_COMBOS], i, num, changed = 0;

	memset(taken, 0, sizeof taken);
	for (i = 0; i < cfg->n; i++)
	{
		num = combo_num(cfg->c[i].name);
		bad[i] = !cfg->c[i].deleted && (!num || taken[num]);
		if (!cfg->c[i].deleted && num && !taken[num])
			taken[num] = 1;
	}
	for (i = 0; i < cfg->n; i++)
		if (bad[i])
		{
			for (num = 1; num <= NC_MC_MAX && taken[num]; num++)
				;
			if (num > NC_MC_MAX)
				break;		/* more than six: nc_build refuses */
			taken[num] = 1;
			snprintf(cfg->c[i].name, sizeof cfg->c[i].name, "Combination%d", num);
			changed++;
		}
	return changed;
}

int nc_add_copy(nc_cfg *cfg, int from, const char *label)
{
	nc_combo *c;
	int i, live = 0, num, used;

	if (cfg->n >= NC_COMBOS || from < 0 || from >= cfg->n)
		return -1;
	for (i = 0; i < cfg->n; i++)
		live += !cfg->c[i].deleted;
	if (live >= NC_MC_MAX)
		return -1;
	for (num = 1; num <= NC_MC_MAX; num++)
	{
		for (used = 0, i = 0; i < cfg->n; i++)
			used |= !cfg->c[i].deleted && combo_num(cfg->c[i].name) == num;
		if (!used)
			break;
	}
	c = &cfg->c[cfg->n];
	*c = cfg->c[from];
	snprintf(c->name, sizeof c->name, "Combination%d", num);	/* nc_build checks it again */
	snprintf(c->label, sizeof c->label, "%s", label);
	c->net[0] = 0;
	c->is_new = 1;		/* c->ifc stays the SOURCE connection until nc_build gives it its own file */
	c->deleted = 0;
	return cfg->n++;
}

/* ------------------------------------------------------------------ writing */
static int owned_line(const char *l)
{
	return !strcmp(l, "dhcp") || !strcmp(l, "-dhcp") || !strncmp(l, "address ", 8) || !strncmp(l, "netmask ", 8) ||
	       !strncmp(l, "route add -net 0.0.0.0 ", 23) || !strncmp(l, "nameserver add ", 15);
}

/* a connection file's text with c's fields: the lines Prism owns go right after "type ...", in Sony's order;
 * every other line stays where it was */
static int ifc_render(const char *old, const nc_combo *c, char *out, int out_n)
{
	char buf[TXT_MAX], blk[512], *line, *save = NULL;
	const char *body = old && !strncmp(old, HDR, strlen(HDR)) ? old + strlen(HDR) : "type nic\n";
	int k = 0, b = 0, placed = 0;

	if (c->dhcp)
		b = snprintf(blk, sizeof blk, "dhcp\n");
	else
	{
		b = snprintf(blk, sizeof blk, "-dhcp\naddress \"%s\"\nnetmask \"%s\"\n", c->addr, c->mask);
		if (c->gw[0])
			b += snprintf(blk + b, sizeof blk - (size_t)b, "route add -net 0.0.0.0 gw %s netmask 0.0.0.0\n", c->gw);
	}
	if (c->dns1[0])
		b += snprintf(blk + b, sizeof blk - (size_t)b, "nameserver add %s\n", c->dns1);
	if (c->dns2[0])
		b += snprintf(blk + b, sizeof blk - (size_t)b, "nameserver add %s\n", c->dns2);
	k = snprintf(out, (size_t)out_n, "%s", HDR);
	snprintf(buf, sizeof buf, "%s", body);
	for (line = strtok_r(buf, "\n", &save); line; line = strtok_r(NULL, "\n", &save))
	{
		if (owned_line(line))
			continue;
		k += snprintf(out + k, (size_t)(out_n - k), "%s\n", line);
		if (!placed && !strncmp(line, "type ", 5))
		{
			k += snprintf(out + k, (size_t)(out_n - k), "%s", blk);
			placed = 1;
		}
		if (k >= out_n)
			return -1;
	}
	if (!placed)
		k += snprintf(out + k, (size_t)(out_n - k), "%s", blk);
	return k < out_n ? k : -1;
}

static int name_ok(const char *s)
{
	if (!*s || strlen(s) >= NC_NAME)
		return 0;
	for (; *s; s++)
		if (*s < 32 || *s > 126 || *s == ',')
			return 0;
	return 1;
}

static int combo_ok(const nc_combo *c, char *why, int why_n)
{
	if (c->label[0] && !name_ok(c->label))
		snprintf(why, why_n, "\"%s\": a name needs 1 to %d letters, no commas", c->label, NC_NAME - 1);
	else if (!c->dhcp && (!nc_ip_ok(c->addr) || !nc_ip_ok(c->mask)))
		snprintf(why, why_n, "%s: a fixed address needs an IP address and a netmask", c->name);
	else if (c->gw[0] && !nc_ip_ok(c->gw))
		snprintf(why, why_n, "%s: the router's address is not an IP address", c->name);
	else if ((c->dns1[0] && !nc_ip_ok(c->dns1)) || (c->dns2[0] && !nc_ip_ok(c->dns2)))
		snprintf(why, why_n, "%s: a DNS server is not an IP address", c->name);
	else if (!c->dns1[0] && c->dns2[0])
		snprintf(why, why_n, "%s: set DNS 1 before DNS 2", c->name);
	else
		return 1;
	return 0;
}

static int used_name(const nc_file *f, int nf, const nc_file *o, int no, const char *name)
{
	return find(f, nf, name) || find(o, no, name);
}

static int add_out(nc_file *out, int *nout, const char *name, uint8_t *data, uint32_t len)
{
	if (*nout >= NC_FILES)
		return -1;
	snprintf(out[*nout].name, sizeof out[*nout].name, "%s", name);
	out[*nout].data = data;
	out[*nout].len = len;
	(*nout)++;
	return 0;
}

static uint8_t *own(uint8_t **owned, int *nowned, const char *txt, int len, int encode)
{
	uint8_t *d = (uint8_t *)malloc((size_t)len + 1);

	if (!d || *nowned >= NC_FILES)
	{
		free(d);
		return NULL;
	}
	if (encode)
		nc_encode((const uint8_t *)txt, (uint32_t)len, d);
	else
		memcpy(d, txt, (size_t)len);
	owned[(*nowned)++] = d;
	return d;
}

int nc_build(const nc_file *in, int nf, const nc_cfg *cfg, nc_file *out, int *nout, uint8_t **owned, int *nowned,
	     char *why, int why_n)
{
	idx_t ix[IDX_MAX];
	int n = idx_parse(in, nf, ix, why, why_n), i, j, live = 0;
	char drop[NC_FILES][33];
	int ndrop = 0;
	/* the files that change: name -> text */
	char chg_name[NC_FILES][33];
	static char chg_txt[NC_FILES][TXT_MAX];
	int chg_len[NC_FILES], nchg = 0;
	char idx[TXT_MAX];
	char topnet[33];
	char fin[NC_COMBOS][NC_NAME];	/* each combination's name as written: Combination<N>, N unique, 1..NC_MC_MAX */
	int k = 0;

	*nout = 0;
	*nowned = 0;
	topnet[0] = 0;
	if (n < 0)
		return -1;
	if (cfg->top >= 0 && cfg->top < cfg->n && !cfg->c[cfg->top].deleted && !cfg->c[cfg->top].is_new)
		snprintf(topnet, sizeof topnet, "%s", cfg->c[cfg->top].net);
	for (i = 0; i < cfg->n; i++)
		if (!cfg->c[i].deleted)
		{
			if (!combo_ok(&cfg->c[i], why, why_n))
				return -1;
			live++;
		}
	if (!live)
	{
		snprintf(why, why_n, "keep at least one network setting");
		return -1;
	}
	if (live > NC_MC_MAX)
	{
		snprintf(why, why_n, "a memory card holds %d network settings at most", NC_MC_MAX);
		return -1;
	}
	/* the names: a valid, unique Combination<N> stays; any other (a name typed by hand, "CoD") gets the lowest free N */
	{
		int taken[NC_MC_MAX + 1], num;

		memset(taken, 0, sizeof taken);
		for (i = 0; i < cfg->n; i++)
		{
			fin[i][0] = 0;
			num = combo_num(cfg->c[i].name);
			if (!cfg->c[i].deleted && num && !taken[num])
			{
				taken[num] = 1;
				snprintf(fin[i], NC_NAME, "%s", cfg->c[i].name);
			}
		}
		for (i = 0; i < cfg->n; i++)
			if (!cfg->c[i].deleted && !fin[i][0])
			{
				for (num = 1; taken[num]; num++)
					;
				taken[num] = 1;
				snprintf(fin[i], NC_NAME, "Combination%d", num);
			}
	}
	for (i = 0; i < cfg->n; i++)
	{
		const nc_combo *c = &cfg->c[i];
		char old[TXT_MAX], txt[TXT_MAX];
		int len;

		if (c->is_new)
		{
			char ifc[33], net[33];
			int num;

			if (c->deleted)
				continue;
			for (num = 0; num < 1000; num++)
			{
				int clash = 0;

				snprintf(ifc, sizeof ifc, "ifc%03d.dat", num);
				snprintf(net, sizeof net, "net%03d.cnf", num);
				for (j = 0; j < nchg; j++)
					clash |= !strcmp(chg_name[j], ifc) || !strcmp(chg_name[j], net);
				if (!clash && !find(in, nf, ifc) && !find(in, nf, net))
					break;
			}
			if (num == 1000 || nchg + 2 > NC_FILES || n + 2 > IDX_MAX)
			{
				snprintf(why, why_n, "too many network settings on this card");
				return -1;
			}
			if (text_of(find(in, nf, c->ifc), old) < 0)
				old[0] = 0;
			len = ifc_render(old[0] ? old : NULL, c, txt, sizeof txt);
			if (len < 0)
				goto big;
			snprintf(chg_name[nchg], 33, "%s", ifc);
			memcpy(chg_txt[nchg], txt, (size_t)len + 1);
			chg_len[nchg++] = len;
			len = snprintf(txt, sizeof txt, HDR "interface \"%s + %s\" \"%s\" \"%s\"\n", ifc, c->dev, ifc, c->dev);
			snprintf(chg_name[nchg], 33, "%s", net);
			memcpy(chg_txt[nchg], txt, (size_t)len + 1);
			chg_len[nchg++] = len;
			memset(&ix[n], 0, sizeof ix[n]);
			ix[n].type = 1;
			snprintf(ix[n].flag, sizeof ix[n].flag, "1");
			snprintf(ix[n].file, sizeof ix[n].file, "%s", ifc);
			snprintf(ix[n].name, sizeof ix[n].name, "%s", c->label[0] ? c->label : fin[i]);
			n++;
			if (i == cfg->top)
				snprintf(topnet, sizeof topnet, "%s", net);
			memset(&ix[n], 0, sizeof ix[n]);
			ix[n].type = 0;
			snprintf(ix[n].flag, sizeof ix[n].flag, "1");
			snprintf(ix[n].file, sizeof ix[n].file, "%s", net);
			snprintf(ix[n].name, sizeof ix[n].name, "%s", fin[i]);
			n++;
			continue;
		}
		for (j = 0; j < n; j++)
			if (ix[j].type == 0 && !strcmp(ix[j].file, c->net))
				break;
		if (j == n)
			continue;
		if (c->deleted)
		{
			int shared = 0, m;

			ix[j].gone = 1;
			snprintf(drop[ndrop++], 33, "%s", c->net);
			for (m = 0; m < cfg->n; m++)
				shared |= m != i && !cfg->c[m].deleted && !cfg->c[m].is_new && !strcmp(cfg->c[m].ifc, c->ifc);
			if (!shared)
			{
				for (m = 0; m < n; m++)
					if (ix[m].type == 1 && !strcmp(ix[m].file, c->ifc))
						ix[m].gone = 1;
				snprintf(drop[ndrop++], 33, "%s", c->ifc);
			}
			continue;
		}
		snprintf(ix[j].name, sizeof ix[j].name, "%s", fin[i]);
		if (c->label[0])
		{
			int m;

			for (m = 0; m < n; m++)
				if (ix[m].type == 1 && !strcmp(ix[m].file, c->ifc))
					snprintf(ix[m].name, sizeof ix[m].name, "%s", c->label);
		}
		if (text_of(find(in, nf, c->ifc), old) < 0)
			continue;
		len = ifc_render(old, c, txt, sizeof txt);
		if (len < 0)
			goto big;
		if (len != (int)strlen(old) || memcmp(txt, old, (size_t)len))
		{
			snprintf(chg_name[nchg], 33, "%s", c->ifc);
			memcpy(chg_txt[nchg], txt, (size_t)len + 1);
			chg_len[nchg++] = len;
		}
	}
	/* the chosen combination's line first (the others keep their order) */
	if (topnet[0])
		for (j = 1; j < n; j++)
			if (ix[j].type == 0 && !strcmp(ix[j].file, topnet))
			{
				idx_t t = ix[j];

				memmove(&ix[1], &ix[0], sizeof ix[0] * (size_t)j);
				ix[0] = t;
				break;
			}
	/* the index, in its old order, new lines last */
	for (j = 0; j < n; j++)
		if (!ix[j].gone)
		{
			k += snprintf(idx + k, sizeof idx - (size_t)k, "%d,%s,%s,%s\n", ix[j].type, ix[j].flag, ix[j].file, ix[j].name);
			if (k >= (int)sizeof idx)
				goto big;
		}
	/* the folder: every file in its old order (changed ones replaced, dropped ones left out), new ones last */
	for (i = 0; i < nf; i++)
	{
		int d = 0;
		uint8_t *data = in[i].data;
		uint32_t len = in[i].len;

		for (j = 0; j < ndrop; j++)
			d |= !strcmp(drop[j], in[i].name);
		if (d)
			continue;
		if (!strcmp(in[i].name, NC_FOLDER))
		{
			if (k != (int)len || memcmp(idx, data, len))
			{
				if (!(data = own(owned, nowned, idx, k, 0)))
					goto mem;
				len = (uint32_t)k;
			}
		}
		else
			for (j = 0; j < nchg; j++)
				if (!strcmp(chg_name[j], in[i].name))
				{
					if (!(data = own(owned, nowned, chg_txt[j], chg_len[j], is_dat(in[i].name))))
						goto mem;
					len = (uint32_t)chg_len[j];
				}
		if (add_out(out, nout, in[i].name, data, len))
			goto big;
	}
	for (j = 0; j < nchg; j++)
		if (!find(in, nf, chg_name[j]))
		{
			uint8_t *data = own(owned, nowned, chg_txt[j], chg_len[j], is_dat(chg_name[j]));

			if (!data)
				goto mem;
			if (used_name(in, 0, out, *nout, chg_name[j]) || add_out(out, nout, chg_name[j], data, (uint32_t)chg_len[j]))
				goto big;
		}
	return 0;
big:
	snprintf(why, why_n, "the network settings got too big for Prism to write");
	goto fail;
mem:
	snprintf(why, why_n, "out of memory");
fail:
	for (i = 0; i < *nowned; i++)
		free(owned[i]);
	*nowned = 0;
	*nout = 0;
	return -1;
}
