/* ne66ns: the ps3netsrv side (NS_SPEC.md part 2) over ne_tcp.c. Open 0x1224 and critical read 0x1225; integers big-endian. */
#include "ne_ns.h"
#include "ne_tcp.h"
#include "ne_net.h"
#include "ne_libc.h"
#include "lr.h"

typedef char ns_fits_the_scratch[sizeof(ns_t) <= NS_SCRATCH_SZ ? 1 : -1];

int ne_ns_active;

static u32 ms_since(u64 t)
{
	return (u32)((lr_tb() - t) / LR_TB_PER_MS);
}

/* strict dotted quad, 0 = bad (0.0.0.0 is bad too); *end is where it stopped */
static u32 parse_ip(const char *s, const char **end)
{
	u32 ip = 0;
	int i;

	for (i = 0; i < 4; i++)
	{
		u32 v = 0;
		int d = 0;

		while (*s >= '0' && *s <= '9')
		{
			v = v * 10 + (u32)(*s++ - '0');
			if (++d > 3 || v > 255)
				return 0;
		}
		if (!d || (i < 3 && *s++ != '.'))
			return 0;
		ip = (ip << 8) | v;
	}
	*end = s;
	return ip;
}

static u8 probe_on;		/* cfg nsprobe=1 (default off) */
static u8 quiet;		/* during the probe the one probe line is the only log line */

int ne_ns_cfg(const char *k, const char *v)
{
	ns_t *S = NS;
	const char *e;
	u32 ip;

	if (!strcmp(k, "ns"))
	{
		S->have |= 1;
		S->srv_port = 38008;
		ip = parse_ip(v, &e);
		if (!ip)
			S->bad |= 1;
		else if (*e == ':')
		{
			u32 p = 0;
			int d = 0;

			for (e++; *e >= '0' && *e <= '9' && d < 6; e++, d++)
				p = p * 10 + (u32)(*e - '0');
			if (!d || *e || !p || p > 65535)
				S->bad |= 1;
			else
				S->srv_port = (u16)p;
		}
		else if (*e)
			S->bad |= 1;
		S->srv_ip = ip;
	}
	else if (!strcmp(k, "nsfile"))
	{
		S->have |= 2;
		if (v[0] != '/' || !v[1] || strlen(v) >= NS_PATH_MAX)
			S->bad |= 2;
		else
			strcpy(S->path, v);
	}
	else if (!strcmp(k, "nsip"))
	{
		S->have |= 4;
		ip = parse_ip(v, &e);
		if (!ip || *e)
			S->bad |= 4;
		S->our_ip = ip;
	}
	else if (!strcmp(k, "nsprobe"))
		probe_on = v[0] == '1' && !v[1];
	else
		return 0;
	return 1;
}

int ne_ns_cfg_check(int mode_iso)
{
	ns_t *S = NS;

	if (!S->have)
		return 0;
	if (S->have != 7 || S->bad || !mode_iso || S->srv_ip == S->our_ip)
	{
		lr_log("ns: net mode off (keys seen %x, malformed %x, mode=iso %d, need ns= nsfile= nsip=): USB as before\n", S->have, S->bad,
			mode_iso);
		return 0;
	}
	return 1;
}

int ne_ns_start(void)
{
	ns_t *S = NS;

	if (!ne_net.up || (!ne_net.rx_on && ne_net_rx_start()))
	{
		lr_log("ns: net mode off: no NIC (up %d)\n", ne_net.up);
		return 0;
	}
	memset((void *)&S->lock, 0, sizeof(ns_t) - __builtin_offsetof(ns_t, lock));
	S->sport = (u16)(49152 + (lr_tb() & 0x3FF));
	ne_ns_active = 1;
	return 1;
}

void ne_ns_stop(void)
{
	if (ne_ns_active)
		ne_tcp_abandon(NS);
	ne_ns_active = 0;
}

static void fail(ns_t *S, const char *what, int r, u64 t0)
{
	if (!quiet && S->nfail++ < 8)
		lr_log("ns: %s failed (%d) after %u ms, connection %u\n", what, r, ms_since(t0), S->conns);
}

static void put16(u8 *p, u32 v)
{
	p[0] = (u8)(v >> 8);
	p[1] = (u8)v;
}

static void put32(u8 *p, u32 v)
{
	put16(p, v >> 16);
	put16(p + 2, v);
}

static u64 get64(const u8 *p)
{
	return ((u64)p[0] << 56) | ((u64)p[1] << 48) | ((u64)p[2] << 40) | ((u64)p[3] << 32) | ((u64)p[4] << 24) | ((u64)p[5] << 16) |
		((u64)p[6] << 8) | p[7];
}

int ne_ns_open(u64 *size)
{
	ns_t *S = NS;
	u8 rep[16], req[NS_REQ_MAX];
	u64 t0 = lr_tb();
	u32 pl = (u32)strlen(S->path);
	s64 sz;
	int r;

	ne_tcp_abandon(S);
	r = ne_tcp_connect(S);
	if (r)
	{
		fail(S, "connect", r, t0);
		return r;
	}
	memset(req, 0, 16);
	put16(req, 0x1224);
	put16(req + 2, pl);
	memcpy(req + 16, S->path, pl);
	r = ne_tcp_exchange(S, req, 16 + pl, rep, 16);
	if (r)
	{
		fail(S, "open", r, t0);
		ne_tcp_abandon(S);
		return r;
	}
	sz = (s64)get64(rep);
	if (sz <= 0)
	{
		fail(S, "open (the server has no such file)", (int)sz, t0);
		ne_tcp_abandon(S);
		return LR_E_NOFILE;
	}
	S->fsize = sz;
	*size = (u64)sz;
	if (!quiet)
		lr_log("ns: connected %u.%u.%u.%u:%u, image %lx bytes, %u ms\n", S->srv_ip >> 24, (S->srv_ip >> 16) & 255, (S->srv_ip >> 8) & 255,
		S->srv_ip & 255, S->srv_port, (unsigned long)sz, ms_since(t0));
	return 0;
}

int ne_ns_read(u64 off, u8 *dst, u32 len)
{
	ns_t *S = NS;
	u64 size = (u64)S->fsize, t0 = lr_tb();

	while (len)
	{
		u8 req[16];
		u32 n;
		int r;

		if (off >= size)
		{
			memset(dst, 0, len);
			return 0;
		}
		n = len > 0x10000 ? 0x10000 : len;
		if (off + n > size)
			n = (u32)(size - off);
		put16(req, 0x1225);
		put16(req + 2, 0);
		put32(req + 4, n);
		put32(req + 8, (u32)(off >> 32));
		put32(req + 12, (u32)off);
		r = ne_tcp_exchange(S, req, 16, dst, n);
		if (r)
		{
			fail(S, "read", r, t0);
			return r;
		}
		dst += n;
		off += n;
		len -= n;
	}
	return 0;
}

int ne_ns_probe_wanted(void)
{
	return probe_on;
}

/* nsprobe=1: connect, open, read sector 16, ONE log line, then the caller stops the client and carries on as if no ns keys were given */
void ne_ns_probe(void)
{
	ns_t *S = NS;
	u8 *b = ne_shared + 0x1000;		/* past the client state, inside the scratch */
	u64 size = 0, t0 = lr_tb();
	int r;

	quiet = 1;
	r = ne_ns_open(&size);
	if (!r)
		r = ne_ns_read(0x8000, b, 0x800);
	quiet = 0;
	if (r)
		lr_log("ns: probe %u.%u.%u.%u failed (%d) %u ms\n", S->srv_ip >> 24, (S->srv_ip >> 16) & 255, (S->srv_ip >> 8) & 255, S->srv_ip & 255, r,
			ms_since(t0));
	else
		lr_log("ns: probe %u.%u.%u.%u size %lx pvd %s %u ms\n", S->srv_ip >> 24, (S->srv_ip >> 16) & 255, (S->srv_ip >> 8) & 255,
			S->srv_ip & 255, (unsigned long)size, b[0] == 1 && !memcmp(b + 1, "CD001", 5) ? "CD001" : "bad", ms_since(t0));
}
