/* 0.97 test 9: the per-game "Server" row: dnspre.h. Spec lr/game_settings/SPEC_dns_preset_row.md (a session, 12-18). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include "dnspre.h"
#include "netcnf.h"
#include "vmc.h"

/* the spec's table (sources: lr/ps2_patches/DNS_SERVERS_RESEARCH.md). Serials only where the research names them:
 * SOCOM II/3/Combined Assault and Syphon Filter Omega Strain (PSRewired's list), MGS3 Subsistence disc 2 (SaveMGO, one
 * source). CoD3's serial is not in the research: no suggestion for it yet. */
static const dp_preset dp_builtin[] = {
	{ "From the router", "", "", "" },
	{ "PSRewired", "67.222.156.250", "", "SCUS-97275 SCUX-97275 SCUS-97474 SCUS-97545 SCUS-97264" },
	{ "NetworkMemories", "193.70.35.100", "", "" },
	{ "SaveMGO", "107.161.80.126", "", "SLUS-21243" },
	{ "PS2Online", "45.7.228.197", "", "" },
};
#define DP_NBUILTIN	(int)(sizeof dp_builtin / sizeof dp_builtin[0])

/* 0.98 L3: the built-in game lines (W1 research 12-20/21). Two sources unless marked "one source". Area 51 is not here. */
static const dp_game dp_builtin_games[] = {
	/* PSRewired (psrewired.com list; serials from PCSX2's GameIndex) */
	{ "SCUS97134", "PSRewired", "-" }, { "SCUS97230", "PSRewired", "-" }, { "SCUS97859", "PSRewired", "-" },	/* SOCOM */
	{ "SCES50928", "PSRewired", "-" }, { "SCES51618", "PSRewired", "-" },				/* SOCOM PAL: one source */
	{ "SCUS97275", "PSRewired", "-" }, { "SCUX97275", "PSRewired", "-" }, { "SCUS97511", "PSRewired", "-" },	/* SOCOM II */
	{ "SCES51904", "PSRewired", "-" }, { "SCES52306", "PSRewired", "-" },
	{ "SCUS97474", "PSRewired", "-" }, { "SCES53300", "PSRewired", "-" },				/* SOCOM 3 */
	{ "SCUS97545", "PSRewired", "-" }, { "SCES54477", "PSRewired", "-" },				/* Combined Assault */
	{ "SCUS97264", "PSRewired", "-" }, { "SCUS97520", "PSRewired", "-" }, { "SCES52033", "PSRewired", "-" },	/* Syphon Filter OS */
	{ "SCUS97402", "PSRewired", "-" }, { "SCUS97517", "PSRewired", "-" }, { "SCES52004", "PSRewired", "-" },	/* Killzone */
	{ "SCES52893", "PSRewired", "-" },
	{ "SCUS97211", "PSRewired", "-" }, { "SCUS97369", "PSRewired", "-" }, { "SCUS97510", "PSRewired", "-" },	/* ATV 2: one source */
	{ "SLES51814", "PSRewired", "-" },
	{ "SCUS97401", "PSRewired", "-" }, { "SCUS97515", "PSRewired", "-" },				/* Hot Shots Golf Fore!: one source */
	{ "SCUS97436", "PSRewired", "-" },								/* GT4 Online beta */
	/* NetworkMemories (network-memories.com; a free NM account is entered in the game) */
	{ "SLUS21426", "NetworkMemories", "-" }, { "SLES54166", "NetworkMemories", "-" },			/* Call of Duty 3 */
	{ "SLES54167", "NetworkMemories", "-" }, { "SLES54168", "NetworkMemories", "-" },			/* one source */
	{ "SLUS20898", "NetworkMemories", "-" }, { "SLUS21240", "NetworkMemories", "-" },			/* Star Wars Battlefront I/II NTSC */
	/* SaveMGO: MGS3 Subsistence disc 2 (its online patch is the cht block SLUS_212.43) */
	{ "SLUS21243", "SaveMGO", "SLUS_212.43" },
	/* PS2Online: Need for Speed Underground (one source) */
	{ "SLUS20811", "PS2Online", "-" }, { "SLES51967", "PS2Online", "-" },
};
#define DP_NBUILTIN_GAMES	(int)(sizeof dp_builtin_games / sizeof dp_builtin_games[0])

static dp_preset dp_tab[DP_MAX];
static int dp_n = -1;
static dp_game dp_games[DP_GAMES];
static int dp_ng;

static void dp_init(void)
{
	if (dp_n >= 0)
		return;
	memcpy(dp_tab, dp_builtin, sizeof dp_builtin);
	dp_n = DP_NBUILTIN;
	memcpy(dp_games, dp_builtin_games, sizeof dp_builtin_games);
	dp_ng = DP_NBUILTIN_GAMES;
}

/* "SCUS_972.75" / "SCUS-97275" -> "SCUS97275"; its length */
static size_t dp_key(const char *in, char *out, size_t n)
{
	size_t i, j = 0;

	for (i = 0; in && in[i] && j < n - 1; i++)
		if (isalnum((unsigned char)in[i]))
			out[j++] = (char)toupper((unsigned char)in[i]);
	out[j] = 0;
	return j;
}

static void trim(char *s)
{
	size_t l = strlen(s), a = 0;

	while (l && isspace((unsigned char)s[l - 1]))
		s[--l] = 0;
	while (s[a] && isspace((unsigned char)s[a]))
		a++;
	if (a)
		memmove(s, s + a, strlen(s + a) + 1);
}

int dp_parse_line(const char *line, dp_preset *p)
{
	char b[DP_LINE], *f[4], *q;
	int k = 0;

	if (strlen(line) >= sizeof b)
		return -1;
	snprintf(b, sizeof b, "%s", line);
	trim(b);
	if (!b[0] || b[0] == '#' || b[0] == '@')
		return 0;	/* (0.98: '@' = a game line, dp_parse_game) */
	f[k++] = b;
	for (q = b; *q && k < 4; q++)
		if (*q == '|')
		{
			*q = 0;
			f[k++] = q + 1;
		}
	if (k != 4 || strchr(f[3], '|'))
		return -1;
	for (k = 0; k < 4; k++)
		trim(f[k]);
	if (!f[0][0] || strlen(f[0]) >= DP_NAME || strlen(f[1]) >= DP_IP || strlen(f[2]) >= DP_IP || strlen(f[3]) >= DP_SERIALS)
		return -1;
	if ((f[1][0] && !nc_ip_ok(f[1])) || (f[2][0] && !nc_ip_ok(f[2])) || (!f[1][0] && f[2][0]))
		return -1;	/* DNS 2 without DNS 1: refused, as nc_build does */
	memset(p, 0, sizeof *p);
	snprintf(p->name, sizeof p->name, "%s", f[0]);
	snprintf(p->dns1, sizeof p->dns1, "%s", f[1]);
	snprintf(p->dns2, sizeof p->dns2, "%s", f[2]);
	snprintf(p->serials, sizeof p->serials, "%s", f[3]);
	return 1;
}

/* 0.98 L3: "@SERIAL | preset | patch | source". patch and source may be left out; the preset is checked by dp_load */
int dp_parse_game(const char *line, dp_game *g)
{
	char b[DP_LINE], *f[4], *q;
	int k = 0;

	if (strlen(line) >= sizeof b)
		return -1;
	snprintf(b, sizeof b, "%s", line);
	trim(b);
	if (b[0] != '@')
		return 0;
	f[k++] = b + 1;
	for (q = b + 1; *q && k < 4; q++)
		if (*q == '|')
		{
			*q = 0;
			f[k++] = q + 1;
		}
	if (k < 2)
		return -1;
	for (; k < 4; k++)
		f[k] = (char *)"";
	for (k = 0; k < 4; k++)
		trim(f[k]);
	memset(g, 0, sizeof *g);
	if (dp_key(f[0], g->serial, sizeof g->serial) < 5 || strlen(f[0]) >= sizeof g->serial + 4 || !f[1][0]
	    || strlen(f[1]) >= sizeof g->preset || strlen(f[2]) >= sizeof g->patch)
		return -1;
	snprintf(g->preset, sizeof g->preset, "%s", f[1]);
	snprintf(g->patch, sizeof g->patch, "%s", f[2][0] ? f[2] : "-");
	return 1;
}

int dp_load(const char *file)
{
	static dp_preset t[DP_MAX];
	static dp_game gt[DP_GAMES];
	char ln[DP_LINE + 16];
	int n = 0, ng = 0, r, i, j;
	FILE *f;

	dp_init();
	f = file ? fopen(file, "r") : NULL;
	if (!f)
		return 0;
	while (fgets(ln, sizeof ln, f))
	{
		if (!strchr(ln, '\n') && !feof(f))
		{
			n = -1;	/* a line too long */
			break;
		}
		r = dp_parse_game(ln, ng < DP_GAMES ? &gt[ng] : &gt[0]);
		if (r < 0 || (r > 0 && ng >= DP_GAMES))
		{
			n = -1;
			break;
		}
		if (r > 0)
		{
			ng++;
			continue;
		}
		r = dp_parse_line(ln, n < DP_MAX ? &t[n] : &t[0]);
		if (r < 0 || (r > 0 && n >= DP_MAX))
		{
			n = -1;
			break;
		}
		n += r;
	}
	fclose(f);
	for (i = 0; i < n; i++)
		for (j = 0; j < i; j++)
			if (!strcasecmp(t[i].name, t[j].name))
				n = -1;
	for (i = 0; n > 0 && i < ng; i++)
	{
		for (j = 0; j < n && strcmp(t[j].name, gt[i].preset); j++)
			;
		if (j == n)
			n = -1;	/* a game line names a server the file does not have */
		for (j = 0; n > 0 && j < i; j++)
			if (!strcmp(gt[i].serial, gt[j].serial))
				n = -1;	/* the same game twice */
	}
	if (n <= 0)
		return 0;	/* any bad line: the whole file is left out */
	memcpy(dp_tab, t, sizeof t[0] * (size_t)n);
	dp_n = n;
	if (ng)
	{
		memcpy(dp_games, gt, sizeof gt[0] * (size_t)ng);	/* a file with no game lines keeps the built-in ones */
		dp_ng = ng;
	}
	return n;
}

int dp_game_count(void)
{
	dp_init();
	return dp_ng;
}

const dp_game *dp_game_get(int k)
{
	dp_init();
	return k >= 0 && k < dp_ng ? &dp_games[k] : NULL;
}

int dp_count(void)
{
	dp_init();
	return dp_n;
}

const dp_preset *dp_get(int k)
{
	dp_init();
	return k >= 0 && k < dp_n ? &dp_tab[k] : NULL;
}

int dp_find(const char *name)
{
	int k;

	dp_init();
	for (k = 0; name && k < dp_n; k++)
		if (!strcmp(dp_tab[k].name, name))
			return k;
	return -1;
}

int dp_suggest(const char *serial)
{
	char s[16], *w, b[DP_SERIALS], *save = NULL;
	size_t i, j = 0;
	int k;

	dp_init();
	if (!serial)
		return -1;
	for (i = 0; serial[i] && j < sizeof s - 1; i++)	/* "SCUS_972.75" / "SCUS-97275" -> "SCUS97275" */
		if (isalnum((unsigned char)serial[i]))
			s[j++] = (char)toupper((unsigned char)serial[i]);
	s[j] = 0;
	if (j < 5)
		return -1;
	for (k = 0; k < dp_ng; k++)
		if (!strcmp(dp_games[k].serial, s) && dp_find(dp_games[k].preset) >= 0)
			return dp_find(dp_games[k].preset);	/* 0.98 L3: a game line first (one whose preset is gone: the lists below) */
	for (k = 0; k < dp_n; k++)
	{
		snprintf(b, sizeof b, "%s", dp_tab[k].serials);
		for (w = strtok_r(b, " ,", &save); w; w = strtok_r(NULL, " ,", &save))
		{
			char t[16];

			for (i = 0, j = 0; w[i] && j < sizeof t - 1; i++)
				if (isalnum((unsigned char)w[i]))
					t[j++] = (char)toupper((unsigned char)w[i]);
			t[j] = 0;
			if (!strcmp(t, s))
				return k;
		}
	}
	return -1;
}

/* ------------------------------------------------------------------ the card */
static int same_files(const vmc_file *a, int na, const vmc_file *b, int nb, const char *skip1, const char *skip2)
{
	int i, j;

	for (i = 0; i < na; i++)
	{
		if (!strcmp(a[i].name, skip1) || (skip2 && skip2[0] && !strcmp(a[i].name, skip2)))
			continue;
		for (j = 0; j < nb && strcmp(a[i].name, b[j].name); j++)
			;
		if (j == nb || a[i].len != b[j].len || (a[i].len && memcmp(a[i].data, b[j].data, a[i].len)))
			return 0;
	}
	return 1;
}

static int read_cfg(card_t *c, int si, vmc_file *f, int *nf, nc_cfg *cfg, char *why, int why_n)
{
	nc_file in[NC_FILES];
	int i;

	*nf = vmc_ps2_files(c, si, f, NC_FILES, why, why_n);
	if (*nf < 0)
	{
		*nf = 0;
		return -1;
	}
	for (i = 0; i < *nf; i++)
	{
		snprintf(in[i].name, sizeof in[i].name, "%s", f[i].name);
		in[i].data = f[i].data;
		in[i].len = f[i].len;
	}
	return nc_parse(in, *nf, cfg, why, why_n);
}

static int net_si(const card_t *c)
{
	int i;

	if (!c->ok || c->ps1)
		return -1;
	for (i = 0; i < c->n; i++)
		if (!strcmp(c->saves[i].dir, NC_FOLDER))
			return i;
	return -1;
}

/* the card back as keep() left it before this change (<bak>/<file>.last) */
static int put_back(const char *path)
{
	char p[400];
	const char *b = strrchr(path, '/');
	FILE *f, *t;
	long n;
	unsigned char *d;
	int ok;

	b = b ? b + 1 : path;
	snprintf(p, sizeof p, "%s/%s.last", vmc_bak_dir, b);
	f = fopen(p, "rb");
	if (!f)
		return -1;
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	fseek(f, 0, SEEK_SET);
	d = (unsigned char *)malloc(n > 0 ? (size_t)n : 1);
	ok = d && n > 0 && fread(d, 1, (size_t)n, f) == (size_t)n;
	fclose(f);
	t = ok ? fopen(path, "wb") : NULL;
	ok = t && fwrite(d, 1, (size_t)n, t) == (size_t)n;
	if (t && fclose(t) != 0)
		ok = 0;
	free(d);
	return ok ? 0 : -1;
}

/* dp_apply's state: big, so static (the console's stack is small); one call at a time */
static nc_cfg dp_cfg, dp_back;
static vmc_file dp_f[NC_FILES], dp_g[NC_FILES];

int dp_apply(const char *dir, const char *part, int preset, unsigned long long now_s, char *first, int first_n,
	     char *why, int why_n)
{
	const dp_preset *p = dp_get(preset);
	card_t *c = (card_t *)calloc(1, sizeof(card_t));
	nc_file in[NC_FILES], out[NC_FILES];
	vmc_file wf[NC_FILES];
	uint8_t *owned[NC_FILES];
	char path[400], newifc[33] = "", label[NC_NAME];
	int nf = 0, ng = 0, si, i, k = -1, r = DP_FAILED, nout = 0, nown = 0, fix = -1, fz = -1;
	u8 st[8];

	why[0] = 0;
	first[0] = 0;
	if (!c || !p)
	{
		snprintf(why, (size_t)why_n, !c ? "out of memory" : "no such server");
		free(c);
		return DP_FAILED;
	}
	snprintf(path, sizeof path, "%s/%s", dir, part);
	if (vmc_load(c, path) != 0 || !c->ok || c->ps1)
	{
		snprintf(why, (size_t)why_n, "the card could not be read");
		goto done;
	}
	si = net_si(c);
	if (si < 0)
	{
		r = DP_NONE;
		goto done;
	}
	if (read_cfg(c, si, dp_f, &nf, &dp_cfg, why, why_n))
		goto done;
	for (i = 0; i < dp_cfg.n && fz < 0; i++)
		if (!dp_cfg.c[i].deleted)
			fz = i;
	if (fz < 0)
	{
		r = DP_NONE;
		goto done;
	}
	snprintf(first, (size_t)first_n, "%s", dp_cfg.c[fz].label[0] ? dp_cfg.c[fz].label : dp_cfg.c[fz].name);
	/* step 2 / 3: a setting Prism named after this server */
	for (i = 0; i < dp_cfg.n; i++)
		if (!dp_cfg.c[i].deleted && !strcmp(dp_cfg.c[i].label, p->name))
		{
			if (!strcmp(dp_cfg.c[i].dns1, p->dns1) && !strcmp(dp_cfg.c[i].dns2, p->dns2))
			{
				r = DP_READY;
				goto done;
			}
			if (fix < 0)
				fix = i;
		}
	for (i = 0; fix >= 0 && i < dp_cfg.n; i++)
		if (i != fix && !dp_cfg.c[i].deleted && !strcmp(dp_cfg.c[i].ifc, dp_cfg.c[fix].ifc))
		{
			/* its connection file is another setting's too: changing it would change that one */
			snprintf(why, (size_t)why_n, "\"%s\" shares its connection with \"%s\"", p->name, dp_cfg.c[i].label);
			goto done;
		}
	if (fix >= 0)
	{
		snprintf(dp_cfg.c[fix].dns1, NC_IP, "%s", p->dns1);
		snprintf(dp_cfg.c[fix].dns2, NC_IP, "%s", p->dns2);
		k = fix;
	}
	else if (!p->dns1[0] && dp_cfg.c[fz].dhcp && !dp_cfg.c[fz].dns1[0])
	{
		r = DP_ROUTER_FIRST;	/* "From the router": the first setting already is */
		goto done;
	}
	else
	{
		k = nc_add_copy(&dp_cfg, fz, p->name);
		if (k < 0)
		{
			r = DP_FULL;
			goto done;
		}
		snprintf(dp_cfg.c[k].dns1, NC_IP, "%s", p->dns1);
		snprintf(dp_cfg.c[k].dns2, NC_IP, "%s", p->dns2);
	}
	dp_cfg.top = -1;	/* the list's order stays: the new one goes last */
	for (i = 0; i < nf; i++)
	{
		snprintf(in[i].name, sizeof in[i].name, "%s", dp_f[i].name);
		in[i].data = dp_f[i].data;
		in[i].len = dp_f[i].len;
	}
	if (nc_build(in, nf, &dp_cfg, out, &nout, owned, &nown, why, why_n))
		goto done;
	for (i = 0; i < nout; i++)
	{
		snprintf(wf[i].name, sizeof wf[i].name, "%s", out[i].name);
		wf[i].data = out[i].data;
		wf[i].len = out[i].len;
	}
	vmc_stamp(now_s, st);
	i = vmc_ps2_rewrite(c, si, wf, nout, st, why, why_n);
	for (k = 0; k < nown; k++)
		free(owned[k]);
	if (i)
		goto done;	/* the card file is untouched */
	/* step 7: read back. The setting is there with the server's DNS, and every other file is what it was */
	vmc_free(c);
	memset(c, 0, sizeof *c);
	r = DP_RESTORED;
	if (vmc_load(c, path) != 0 || (si = net_si(c)) < 0 || read_cfg(c, si, dp_g, &ng, &dp_back, why, why_n))
	{
		if (!why[0])
			snprintf(why, (size_t)why_n, "the card did not read back");
		goto back;
	}
	snprintf(label, sizeof label, "%s", p->name);
	for (k = -1, i = 0; i < dp_back.n; i++)
		if (!dp_back.c[i].deleted && !strcmp(dp_back.c[i].label, label) && !strcmp(dp_back.c[i].dns1, p->dns1) &&
		    !strcmp(dp_back.c[i].dns2, p->dns2))
			k = i;
	if (k < 0)
	{
		snprintf(why, (size_t)why_n, "the new setting did not read back");
		goto back;
	}
	snprintf(newifc, sizeof newifc, "%s", dp_back.c[k].ifc);
	if (!same_files(dp_f, nf, dp_g, ng, NC_FOLDER, newifc))
	{
		snprintf(why, (size_t)why_n, "another setting changed");
		goto back;
	}
	r = fix >= 0 ? DP_FIXED : DP_ADDED;
	goto done;
back:
	vmc_free(c);
	memset(c, 0, sizeof *c);
	if (put_back(path))
	{
		snprintf(why + strlen(why), (size_t)why_n - strlen(why), "; the backup could not be put back");
		r = DP_FAILED;
	}
done:
	vmc_files_free(dp_f, nf);
	vmc_files_free(dp_g, ng);
	vmc_free(c);
	free(c);
	return r;
}

void dp_say(char *out, int n, int r, const char *preset, const char *card, const char *first, const char *why)
{
	switch (r)
	{
	case DP_ADDED:
		snprintf(out, (size_t)n, "Added \"%s\" to %s. In the game, choose %s as the network setting. Backup kept.", preset, card, preset);
		break;
	case DP_FIXED:
		snprintf(out, (size_t)n, "\"%s\" on %s now has the server's new address. Backup kept.", preset, card);
		break;
	case DP_READY:
		snprintf(out, (size_t)n, "Ready: choose \"%s\" in the game's network list.", preset);
		break;
	case DP_ROUTER_FIRST:
		snprintf(out, (size_t)n, "Use your first setting (%s): it already uses the router's DNS.", first && first[0] ? first : "Setting 1");
		break;
	case DP_NONE:
		snprintf(out, (size_t)n, "No network settings on %s. Make one at the XMB or in a game first.", card);
		break;
	case DP_FULL:
		snprintf(out, (size_t)n, "%s has 6 network settings, the most a PS2 game reads. Delete one on the Memory cards page.", card);
		break;
	case DP_RESTORED:
		snprintf(out, (size_t)n, "Not written: the card was put back from its backup (%s).", why && why[0] ? why : "read-back failed");
		break;
	default:
		snprintf(out, (size_t)n, "Server not written to %s: %s.", card, why && why[0] ? why : "failed");
	}
}
