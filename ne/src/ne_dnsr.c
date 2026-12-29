/* L2: the PS2's DNS questions go to the server Prism chose (cfg dns=). Spec: lr/netemu_dnsr/SPEC_L2_dns_redirect.md.
 *
 * TX (ne_dev9.c d9_tx, on the queued copy): an IPv4 / UDP frame to port 53, not a fragment, not broadcast or multicast, not
 * already to the server: its destination becomes the server; {dns id, the PS2's port, the address it asked, when} is kept.
 * RX (ne_dev9.c, wired and Wi-Fi, just before smap_rx): an IPv4 / UDP frame from the server's port 53 whose id and port match a
 * kept question younger than 10 s: its source becomes the address the PS2 asked, and the entry is freed.
 * Both checksums are patched (RFC 1624); a UDP checksum of 0 (none) stays 0. Nothing is ever dropped or consumed: what does not
 * match passes unchanged. 802.1Q-tagged frames pass unchanged. The log has counts only, never an address or a name.
 * Locking: d9_tx runs only inside d9_stop's lock(); both RX points take the same lock: one writer of the map at a time. */
#include "ne_dnsr.h"
#include "ne_libc.h"
#include "lr.h"
#include "ne_dev9.h"

#define DR_N		8
#define DR_AGE_TB	(10000ULL * LR_TB_PER_MS)

/* all state in XBUF's NE_DNSR window (ne_dev9.h): the module's .bss is full. The boot clear zeroes it: off. */
typedef struct
{
	u32 ip;				/* ne_dnsr_ip */
	u8 have, bad;
	struct { u64 t; u32 ip; u16 id, port; u8 used; } m[DR_N];
	u32 q, red, a, rest, unm, full;
	u32 last, lines;		/* the log */
} dr_state;
typedef char dr_fits[(sizeof(dr_state) <= NE_DNSR_END - NE_DNSR_BASE) ? 1 : -1];
#define D	((dr_state *)NE_DNSR_BASE)
#define dr	D->m
#define dr_have	D->have
#define dr_bad	D->bad
#define dr_q	D->q
#define dr_red	D->red
#define dr_a	D->a
#define dr_rest	D->rest
#define dr_unm	D->unm
#define dr_full	D->full

/* strict dotted quad (as ne_ns.c's): 0 = bad */
static u32 dr_parse(const char *s)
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
	return *s ? 0 : ip;
}

/* the one place for what a server address may not be: 0.x, 127.x, 224 and up (multicast, 240+, 255.x) */
static int dr_ip_ok(u32 ip)
{
	u32 a = ip >> 24;

	return ip && a != 0 && a != 127 && a < 224;
}

int ne_dnsr_cfg(const char *k, const char *v)
{
	u32 ip;

	if (strcmp(k, "dns"))
		return 0;
	ne_dnsr_ip = 0;
	dr_have = 1;
	dr_bad = 0;
	if (!v[0])
		return 1;		/* empty: off */
	ip = dr_parse(v);
	if (dr_ip_ok(ip))
		ne_dnsr_ip = ip;
	else
		dr_bad = 1;
	return 1;
}

void ne_dnsr_start(void)
{
	if (ne_dnsr_ip)
		lr_log("dnsr: on\n");
	else if (dr_have && dr_bad)
		lr_log("dnsr: bad dns= value, off\n");
}

static u32 g32(const u8 *p)
{
	return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3];
}

static u16 g16(const u8 *p)
{
	return (u16)(p[0] << 8 | p[1]);
}

static void s32(u8 *p, u32 v)
{
	p[0] = (u8)(v >> 24);
	p[1] = (u8)(v >> 16);
	p[2] = (u8)(v >> 8);
	p[3] = (u8)v;
}

static void s16(u8 *p, u16 v)
{
	p[0] = (u8)(v >> 8);
	p[1] = (u8)v;
}

/* RFC 1624 eqn 3: HC' = ~(~HC + ~m + m') over the two 16-bit halves of a changed 32-bit field */
static u16 adj(u16 hc, u32 was, u32 now)
{
	u32 s = (u16)~hc;

	s += (u16)~(was >> 16);
	s += (u16)~(was & 0xFFFF);
	s += now >> 16;
	s += now & 0xFFFF;
	s = (s & 0xFFFF) + (s >> 16);
	s = (s & 0xFFFF) + (s >> 16);
	return (u16)~s;
}

/* the UDP header's offset in an untagged IPv4 / UDP frame that is no fragment, or 0 */
static u32 udp_at(const u8 *f, u32 n)
{
	u32 ihl, tot;

	if (n < 14 + 20 + 8 || f[12] != 0x08 || f[13] != 0x00)
		return 0;		/* not IPv4, or 802.1Q-tagged: unchanged */
	if ((f[14] >> 4) != 4 || f[23] != 17)
		return 0;
	ihl = (u32)(f[14] & 15) * 4;
	tot = g16(f + 16);
	if (ihl < 20 || tot < ihl + 8 || 14 + tot > n)
		return 0;
	if (g16(f + 20) & 0x3FFF)
		return 0;		/* MF set or an offset: a fragment */
	return 14 + ihl;
}

/* a new address in the IP header at f+14+off: both checksums follow */
static void put_ip(u8 *f, u32 off, u32 u, u32 ip)
{
	u32 was = g32(f + 14 + off);
	u16 c;

	s32(f + 14 + off, ip);
	s16(f + 24, adj(g16(f + 24), was, ip));
	c = g16(f + u + 6);
	if (c)
	{
		c = adj(c, was, ip);
		s16(f + u + 6, c ? c : 0xFFFF);
	}
}

void ne_dnsr_tx(u8 *f, u32 n)
{
	u32 u, dst, i, k = DR_N;
	u16 id, port;

	if (!ne_dnsr_ip || !(u = udp_at(f, n)) || g16(f + u + 2) != 53 || u + 8 + 2 > n)
		return;
	dr_q++;
	dst = g32(f + 30);
	if (dst == ne_dnsr_ip || (dst >> 24) >= 224)
		return;		/* already to the server; multicast, 240+ and broadcast */
	id = g16(f + u + 8);
	port = g16(f + u);
	for (i = 0; i < DR_N; i++)
		if (dr[i].used && dr[i].id == id && dr[i].port == port)
			k = i;	/* the same question again: one entry */
	for (i = 0; k == DR_N && i < DR_N; i++)
		if (!dr[i].used)
			k = i;
	if (k == DR_N)
	{
		for (k = 0, i = 1; i < DR_N; i++)
			if (dr[i].t < dr[k].t)
				k = i;
		dr_full++;
	}
	dr[k].t = lr_tb();
	dr[k].ip = dst;
	dr[k].id = id;
	dr[k].port = port;
	dr[k].used = 1;
	put_ip(f, 16, u, ne_dnsr_ip);
	dr_red++;
}

void ne_dnsr_rx(u8 *f, u32 n)
{
	u32 u, i;
	u16 id, port;
	u64 now;

	if (!ne_dnsr_ip || !(u = udp_at(f, n)) || g16(f + u) != 53 || g32(f + 26) != ne_dnsr_ip || u + 8 + 2 > n)
		return;
	dr_a++;
	id = g16(f + u + 8);
	port = g16(f + u + 2);
	now = lr_tb();
	for (i = 0; i < DR_N; i++)
		if (dr[i].used && dr[i].id == id && dr[i].port == port)
		{
			if (now - dr[i].t > DR_AGE_TB)
				break;
			put_ip(f, 12, u, dr[i].ip);
			dr[i].used = 0;
			dr_rest++;
			return;
		}
	dr_unm++;
}

/* from ne_dev9_log (a thread, every 1024 reads): one line when a count moved, at most 16 (the log has 32 KB for the game).
 * Not lr_log_tail: the tail is one record and dev9's own lines own it. */
void ne_dnsr_log(void)
{
	u32 sum = dr_q + dr_red + dr_a + dr_rest + dr_unm + dr_full;

	if (!ne_dnsr_ip || sum == D->last || D->lines >= 16)
		return;
	D->last = sum;
	D->lines++;
	lr_log("dnsr: questions %u redirected %u answers %u restored %u unmatched %u map-full %u\n", dr_q, dr_red, dr_a, dr_rest,
	       dr_unm, dr_full);
}
