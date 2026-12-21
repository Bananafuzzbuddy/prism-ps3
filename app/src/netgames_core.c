/* 0.97 test 9: Network games, the pure part: netgames_core.h */
#include <stdio.h>
#include <string.h>
#include "netgames_core.h"
#include "nsrc_core.h"

static int take(char *dst, int n, const char *v, int len)
{
	while (len > 0 && (*v == ' ' || *v == '\t'))
		v++, len--;
	while (len > 0 && (v[len - 1] == ' ' || v[len - 1] == '\t' || v[len - 1] == '\r'))
		len--;
	if (len >= n)
		return -1;
	memcpy(dst, v, (size_t)len);
	dst[len] = 0;
	return 0;
}

int ng_parse(const char *text, ng_cfg *c)
{
	const char *p = text, *e;

	memset(c, 0, sizeof *c);
	while (p && *p)
	{
		int len;

		e = strchr(p, '\n');
		len = e ? (int)(e - p) : (int)strlen(p);
		while (len > 0 && (*p == ' ' || *p == '\t'))
			p++, len--;
		if (len > 0 && *p != '#' && !(len == 1 && *p == '\r'))
		{
			if (len > 7 && !strncmp(p, "server=", 7))
			{
				if (take(c->server, sizeof c->server, p + 7, len - 7))
					return -1;
			}
			else if (len > 5 && !strncmp(p, "nsip=", 5))
			{
				if (take(c->nsip, sizeof c->nsip, p + 5, len - 5))
					return -1;
			}
			else if (!(len == 7 && !strncmp(p, "server=", 7)) && !(len == 5 && !strncmp(p, "nsip=", 5)))
				return -1;
		}
		p = e ? e + 1 : NULL;
	}
	return c->server[0] ? 1 : 0;
}

int ng_start_check(const ng_cfg *c, uint32_t own_ip, uint32_t mask, int dev, uint32_t *srv, uint16_t *port, uint32_t *nsip)
{
	uint16_t np;

	*srv = *nsip = 0;
	*port = 0;
	if (!c->server[0])
		return NG_E_NOSERVER;
	if (nsrc_parse_server(c->server, srv, port))
		return NG_E_SERVER;
	if (!own_ip)
		return NG_E_OFFLINE;
	if (dev != 0)
		return NG_E_WIFI;	/* wireless, or not known: the module streams over the cable only */
	if (!c->nsip[0])
		return NG_E_NOIP;
	if (strchr(c->nsip, ':') || nsrc_parse_server(c->nsip, nsip, &np))
		return NG_E_BADIP;
	if (*nsip == own_ip)
		return NG_E_OWNIP;
	if (*nsip == *srv || !nsrc_pick_nsip(*nsip, own_ip, *srv))
		return NG_E_SRVIP;
	if (!mask)
		mask = 0xFFFFFF00u;
	if ((*nsip & mask) != (own_ip & mask) || (*srv & mask) != (own_ip & mask))
		return NG_E_SUBNET;	/* the module ARPs the server directly: no router hop (ne_tcp.c) */
	return NG_OK;
}

const char *ng_err(int e)
{
	switch (e)
	{
	case NG_OK: return "ready";
	case NG_E_NOSERVER: return "no server is set (netgames.txt: server=)";
	case NG_E_SERVER: return "the server address in netgames.txt cannot be used (an IP like 192.168.1.50, or with :port)";
	case NG_E_OFFLINE: return "the PS3 is not on a network";
	case NG_E_WIFI: return "Network games need a cable for now: the PS3 is on Wi-Fi";
	case NG_E_NOIP: return "no address for the streaming module is set (netgames.txt: nsip=, a free one)";
	case NG_E_BADIP: return "the streaming module's address (nsip=) is not an IP like 192.168.1.242";
	case NG_E_OWNIP: return "the streaming module's address must not be the PS3's own (online games would fail: DNAS -612)";
	case NG_E_SRVIP: return "the streaming module's address must not be the server's";
	case NG_E_SUBNET: return "the server and the streaming module's address must be on the PS3's own network";
	}
	return "?";
}
