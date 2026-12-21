/* 0.97 test 9: Network games (ps3netsrv) on the console: netgames.h. The protocol and the rules are in nsrc_core.c /
 * netgames_core.c (PC-tested); this file only reads the setting and netctl, opens connections, and fills the PS2 list. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <net/netctl.h>
#include <arpa/inet.h>
#include "netgames.h"
#include "nsrc.h"
#include "discid.h"
#include "usbps2.h"

int ng_load(ng_cfg *c)
{
	char t[512];
	FILE *f = fopen(NG_FILE, "r");
	size_t n;

	memset(c, 0, sizeof *c);
	if (!f)
		return 0;
	n = fread(t, 1, sizeof t - 1, f);
	fclose(f);
	t[n] = 0;
	return n >= sizeof t - 1 ? -1 : ng_parse(t, c);
}

/* the console's own address, netmask and device from netctl (0 address = not on a network) */
static void own(uint32_t *ip, uint32_t *mask, int *dev)
{
	union net_ctl_info a, m, d;
	struct in_addr x;

	*ip = *mask = 0;
	*dev = -1;
	netCtlInit();	/* a second call only says it is set up already */
	if (netCtlGetInfo(NET_CTL_INFO_IP_ADDRESS, &a) == 0 && inet_aton(a.ip_address, &x))
		*ip = ntohl(x.s_addr);
	if (netCtlGetInfo(NET_CTL_INFO_NETMASK, &m) == 0 && inet_aton(m.netmask, &x))
		*mask = ntohl(x.s_addr);
	if (netCtlGetInfo(NET_CTL_INFO_DEVICE, &d) == 0)
		*dev = (int)d.device;
}

typedef struct
{
	game_t *list;
	int *n, max, added;
} scan_ctx;

typedef struct
{
	nsrc_t *c;
} rd_ctx;

static int rd_net(void *ctx, unsigned long long off, unsigned char *buf, unsigned len)
{
	return nsrc_read(((rd_ctx *)ctx)->c, off, buf, len) == (int64_t)len ? 0 : -1;
}

static int count_one(void *ctx, const char *dir, const nsrc_ent_t *e)
{
	(void)dir;
	(void)e;
	(*(int *)ctx)++;
	return 0;
}

static uint32_t sc_srv;
static uint16_t sc_port;

static int add_one(void *ctx, const char *dir, const nsrc_ent_t *e)
{
	scan_ctx *s = (scan_ctx *)ctx;
	game_t *g;
	char rel[NSRC_PATH_MAX + 2];
	nsrc_t c;
	int cd = 0, raw = 0;

	if (*s->n >= s->max)
		return 1;
	g = &s->list[*s->n];
	memset(g, 0, sizeof *g);
	if (nsrc_tag(g->path, sizeof g->path, dir, e->name) || nsrc_rel(g->path, rel, sizeof rel))
		return 0;	/* a name too long for the list's path: left out, never cut */
	snprintf(g->name, sizeof g->name, "%s", e->name);
	g->size = (u64)e->size;
	g->where = WHERE_NET;
	g->kind = (u8)usbps2_kind_guess(dir);
	/* the serial (covers, titles, patches): its own connection, a few small reads */
	if (nsrc_connect(&c, sc_srv, sc_port) == 0)
	{
		rd_ctx r = { &c };

		if (nsrc_open(&c, rel) > 0)
		{
			if (disc_id(&r, rd_net, g->id, &cd, &raw) == -1 || raw)
				g->kind = 2;
			else
				g->kind = (u8)cd;
		}
		nsrc_close(&c);
	}
	(*s->n)++;
	s->added++;
	return 0;
}

int ng_scan(game_t *list, int *n, int max)
{
	ng_cfg cfg;
	uint32_t ip, mask;
	int dev, k, r;
	scan_ctx s = { list, n, max, 0 };

	if (ng_load(&cfg) != 1)
		return 0;
	own(&ip, &mask, &dev);
	if (!ip || nsrc_parse_server(cfg.server, &sc_srv, &sc_port))
		return 0;
	for (k = 0; k < NSRC_NDIRS; k++)
	{
		nsrc_t c;

		if (nsrc_connect(&c, sc_srv, sc_port))
			break;	/* the server is not there: no 5 s wait for each folder */
		r = nsrc_list(&c, nsrc_dirs[k], add_one, &s);
		nsrc_close(&c);
		if (r < 0 && r != NSRC_E_NODIR)
			break;
	}
	return s.added;
}

int ng_test(char *msg, int n)
{
	ng_cfg cfg;
	uint32_t ip, mask, nsip, srv;
	uint16_t port;
	int dev, k, total = 0, r = ng_load(&cfg), e;
	char srv_s[24];

	if (r <= 0)
	{
		snprintf(msg, (size_t)n, r < 0 ? "netgames.txt has a line Prism cannot use." : "No server set: put server= and nsip= in %s.", NG_FILE);
		return -1;
	}
	own(&ip, &mask, &dev);
	e = ng_start_check(&cfg, ip, mask, dev, &srv, &port, &nsip);
	if (e == NG_E_SERVER || e == NG_E_OFFLINE)
	{
		snprintf(msg, (size_t)n, "Network games: %s.", ng_err(e));
		return -1;
	}
	nsrc_ip_str(srv, srv_s, sizeof srv_s);
	for (k = 0; k < NSRC_NDIRS; k++)
	{
		nsrc_t c;
		int got;

		r = nsrc_connect(&c, srv, port);
		if (r)
		{
			snprintf(msg, (size_t)n, "%s:%u: %s.", srv_s, port, nsrc_err(r));
			return -1;
		}
		got = 0;
		r = nsrc_list(&c, nsrc_dirs[k], count_one, &got);
		nsrc_close(&c);
		if (r < 0 && r != NSRC_E_NODIR)
		{
			snprintf(msg, (size_t)n, "%s:%u: %s.", srv_s, port, nsrc_err(r));
			return -1;
		}
		total += got;
	}
	if (e != NG_OK)
		snprintf(msg, (size_t)n, "%d PS2 games found on %s, but they will not start: %s.", total, srv_s, ng_err(e));
	else
		snprintf(msg, (size_t)n, "%d PS2 games found on %s. Ready.", total, srv_s);
	return e == NG_OK ? total : -1;
}

int ng_keys(const game_t *g, char *keys, int n, char *why, int why_n)
{
	ng_cfg cfg;
	uint32_t ip, mask, nsip, srv;
	uint16_t port;
	int dev, e, r;
	char rel[NSRC_PATH_MAX + 2];
	nsrc_t c;
	int64_t size;

	if (ng_load(&cfg) != 1)
	{
		snprintf(why, (size_t)why_n, "%s", ng_err(NG_E_NOSERVER));
		return -70;
	}
	own(&ip, &mask, &dev);
	e = ng_start_check(&cfg, ip, mask, dev, &srv, &port, &nsip);
	if (e != NG_OK)
	{
		snprintf(why, (size_t)why_n, "%s", ng_err(e));
		return -71;
	}
	if (nsrc_rel(g->path, rel, sizeof rel))
	{
		snprintf(why, (size_t)why_n, "its place on the server cannot be passed to netemu");
		return -72;
	}
	/* before Prism quits: the server answers and has the file (Prism stays open if not) */
	r = nsrc_connect(&c, srv, port);
	size = r ? r : nsrc_open(&c, rel);
	nsrc_close(&c);
	if (size <= 0)
	{
		snprintf(why, (size_t)why_n, "the server did not give the game (%s): is ps3netsrv running, and allowed through the PC's firewall?",
			nsrc_err(size < 0 ? (int)size : NSRC_E_OPEN));
		return -73;
	}
	if (nsrc_cfg_keys(keys, n, srv, port, rel, nsip) < 0)
	{
		snprintf(why, (size_t)why_n, "its name cannot be passed to netemu");
		return -74;
	}
	return 0;
}
