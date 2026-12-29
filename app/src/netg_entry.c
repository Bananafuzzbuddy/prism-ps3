/* 0.98 test 1: see netg_entry.h */
#include <stdio.h>
#include <string.h>
#include "netg_entry.h"
#include "netgames_core.h"
#include "netcnf.h"
#include "nsrc_core.h"

int nge_fault;

int nge_norm_ip(const char *in, char *out)
{
	unsigned a, b, c, d;
	char t[16];

	if (!in || !nc_ip_ok(in) || sscanf(in, "%u.%u.%u.%u", &a, &b, &c, &d) != 4 || a > 255 || b > 255 || c > 255 || d > 255)
		return 0;
	snprintf(t, sizeof t, "%u.%u.%u.%u", a, b, c, d);
	memcpy(out, t, strlen(t) + 1);
	return 1;
}

int nge_split(const char *server, char *ip, int ipn, unsigned *port)
{
	const char *colon = server ? strchr(server, ':') : NULL;
	char t[40], n[16];
	unsigned p = NGE_PORT;

	if (!server || strlen(server) >= sizeof t)
		return 0;
	snprintf(t, sizeof t, "%s", server);
	if (colon)
	{
		char *e;
		unsigned long v = 0;

		t[colon - server] = 0;
		e = (char *)colon + 1;
		if (!*e)
			return 0;
		for (; *e; e++)
		{
			if (*e < '0' || *e > '9')
				return 0;
			v = v * 10 + (unsigned long)(*e - '0');
			if (v > 65535)
				return 0;
		}
		if (!v)
			return 0;
		p = (unsigned)v;
	}
	if (!nge_norm_ip(t, n) || (int)strlen(n) >= ipn)
		return 0;
	memcpy(ip, n, strlen(n) + 1);
	*port = p;
	return 1;
}

void nge_ip_digits(const char *ip, char dg[12])
{
	unsigned o[4] = { 0, 0, 0, 0 };
	int i;

	if (ip && nc_ip_ok(ip))
		sscanf(ip, "%u.%u.%u.%u", &o[0], &o[1], &o[2], &o[3]);
	for (i = 0; i < 4; i++)
	{
		if (o[i] > 255)
			o[i] = 0;
		dg[3 * i] = (char)('0' + o[i] / 100);
		dg[3 * i + 1] = (char)('0' + o[i] / 10 % 10);
		dg[3 * i + 2] = (char)('0' + o[i] % 10);
	}
}

int nge_digits_ip(const char dg[12], char *out)
{
	int i, o[4];

	for (i = 0; i < 4; i++)
	{
		o[i] = (dg[3 * i] - '0') * 100 + (dg[3 * i + 1] - '0') * 10 + (dg[3 * i + 2] - '0');
		if (o[i] < 0 || o[i] > 255)
			return 0;
	}
	snprintf(out, 16, "%d.%d.%d.%d", o[0], o[1], o[2], o[3]);
	return 1;
}

void nge_port_digits(unsigned port, char dg[5])
{
	int i;

	if (port > 99999)
		port = 0;
	for (i = 4; i >= 0; i--, port /= 10)
		dg[i] = (char)('0' + port % 10);
}

int nge_digits_port(const char dg[5], unsigned *port)
{
	unsigned v = 0;
	int i;

	for (i = 0; i < 5; i++)
		v = v * 10 + (unsigned)(dg[i] - '0');
	if (v < 1 || v > 65535)
		return 0;
	*port = v;
	return 1;
}

static uint32_t ip_val(const char *s)
{
	unsigned a, b, c, d;

	return sscanf(s, "%u.%u.%u.%u", &a, &b, &c, &d) == 4 ? ((uint32_t)a << 24) | ((uint32_t)b << 16) | ((uint32_t)c << 8) | d : 0;
}

int nge_build(const char *srv_ip, unsigned port, const char *nsip, uint32_t own_ip, char *out, size_t n)
{
	char s[16], z[16], sv[40];
	ng_cfg c;
	uint32_t a, b;
	int len;

	if (n)
		out[0] = 0;
	if (!nge_norm_ip(srv_ip, s))
		return NG_E_SERVER;
	if (!nsip || !nsip[0])
		return NG_E_NOIP;
	if (!nge_norm_ip(nsip, z))
		return NG_E_BADIP;
	if (port < 1 || port > 65535)
		return NGE_E_PORT;
	a = ip_val(s);
	b = ip_val(z);
	if (b == a)
		return NG_E_SRVIP;
	if (own_ip && b == own_ip)
		return NG_E_OWNIP;
	if (!b || (b & 0xFF) == 0 || (b & 0xFF) == 255 || (a & 0xFF) == 0 || (a & 0xFF) == 255)
		return (b & 0xFF) == 0 || (b & 0xFF) == 255 || !b ? NG_E_BADIP : NG_E_SERVER;	/* 0.98: x.x.x.0 / .255 is no device */
	if (port == NGE_PORT)
		snprintf(sv, sizeof sv, "%s", s);
	else
		snprintf(sv, sizeof sv, "%s:%u", s, port);
	if (strlen(sv) > 39 || strlen(z) > 39)
		return NGE_E_LEN;
	len = snprintf(out, n, "server=%s\nnsip=%s\n", sv, z);
	if (len < 0 || (size_t)len >= n)
		return NGE_E_LEN;
	if (ng_parse(out, &c) != 1 || strcmp(c.server, sv) || strcmp(c.nsip, z))
	{
		out[0] = 0;
		return NGE_E_TEXT;
	}
	return 0;
}

const char *nge_err(int e)
{
	if (e == NGE_E_PORT)
		return "the port is a number from 1 to 65535";
	if (e == NGE_E_LEN)
		return "the addresses are too long";
	if (e == NGE_E_TEXT)
		return "the file would not read back the same";
	return ng_err(e);
}

/* a whole file into b (n bytes at most); its length, -1 = none, -2 = more than n */
static int slurp(const char *path, char *b, int n)
{
	FILE *f = fopen(path, "rb");
	int k;

	if (!f)
		return -1;
	k = (int)fread(b, 1, (size_t)n, f);
	if (k == n)
	{
		char x;

		if (fread(&x, 1, 1, f) == 1)
		{
			fclose(f);
			return -2;
		}
	}
	fclose(f);
	return k;
}

static int spit(const char *path, const char *b, int n)
{
	FILE *f = fopen(path, "wb");
	int ok;

	if (!f)
		return -1;
	ok = n == 0 || fwrite(b, 1, (size_t)n, f) == (size_t)n;
	if (fclose(f) != 0)
		ok = 0;
	return ok ? 0 : -1;
}

int nge_write(const char *path, const char *text, char *msg, int n)
{
	char old[2048], chk[2048], bak[240];
	int ol, tl = (int)strlen(text), cl;

	if (strlen(path) + 5 >= sizeof bak || tl >= (int)sizeof chk)
	{
		snprintf(msg, (size_t)n, "Not saved: the file name is too long.");
		return -1;
	}
	snprintf(bak, sizeof bak, "%s.bak", path);
	ol = slurp(path, old, (int)sizeof old);
	if (ol == -2)
	{
		snprintf(msg, (size_t)n, "Not saved: netgames.txt is larger than Prism expects, so it was left as it is.");
		return -2;
	}
	if (ol >= 0)
	{
		/* a copy first, and the copy read back: only then is the user's file touched */
		cl = spit(bak, old, ol) == 0 ? slurp(bak, chk, (int)sizeof chk) : -1;
		if (cl != ol || memcmp(chk, old, (size_t)ol))
		{
			snprintf(msg, (size_t)n, "Not saved: a copy of netgames.txt could not be made, so it was left as it is.");
			return -3;
		}
	}
	cl = spit(path, text, tl) == 0 ? slurp(path, chk, (int)sizeof chk) : -1;
	if (cl > 0 && nge_fault)
		chk[0] ^= 1;
	if (cl != tl || memcmp(chk, text, (size_t)tl))
	{
		int back = ol >= 0 ? spit(path, old, ol) == 0 : (remove(path) == 0 || slurp(path, chk, 1) == -1);	/* none left is as good as removed */

		snprintf(msg, (size_t)n, ol >= 0 ? (back ? "Not saved: what was written did not read back the same. The old netgames.txt is back."
			: "Not saved: what was written did not read back the same, and the old netgames.txt could not be put back. A copy is netgames.txt.bak.")
			: (back ? "Not saved: what was written did not read back the same. Nothing was kept."
			: "Not saved: what was written did not read back the same, and the new file could not be removed."));
		return -4;
	}
	snprintf(msg, (size_t)n, ol >= 0 ? "Saved. The old netgames.txt is kept as netgames.txt.bak." : "Saved.");
	return 0;
}
