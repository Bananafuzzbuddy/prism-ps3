/* ne66ns/ne67ns: ARP + IPv4 + one TCP connection for the ps3netsrv client (ne_ns.c). See ne_tcp.h.
 *
 * Who runs what. The receive path (ne_ns_rx) is called from ne_dev9_poll, which runs in the reader's thread (the pump below) and in
 * netemu's timer 13 (decrementer context); both take the client lock with MSR[EE] = 0, as ne_net_tx does, so a holder is never
 * interrupted on its own thread. The receive path copies a reply's bytes straight from the received frame into the caller's buffer
 * (S->dst), after the checksums passed and only for the next in-order byte: no second copy of a read. */
#include "ne_tcp.h"
#include "ne_net.h"
#include "ne_dev9.h"
#include "ne_api.h"
#include "ne_libc.h"
#include "lr.h"

#define F_FIN	0x01
#define F_SYN	0x02
#define F_RST	0x04
#define F_PSH	0x08
#define F_ACK	0x10

#define SEQ_LT(a, b)	((s32)((a) - (b)) < 0)
#define SEQ_LEQ(a, b)	((s32)((a) - (b)) <= 0)
#define SEQ_GEQ(a, b)	((s32)((a) - (b)) >= 0)

#define RTO_MS		40	/* first retry; doubles; RETRIES retries, then the attempt fails (40+80+160+320 = 600 ms) */
#define RETRIES		4
#define ARP_TRIES	5
#define ARP_MS		40
#define SPIN_TB		15960	/* 200 us: busy-poll the RX descriptor this long before sleeping */

typedef int32_t s32;

static u32 g16(const u8 *p)
{
	return ((u32)p[0] << 8) | p[1];
}

static u32 g32(const u8 *p)
{
	return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
}

static void p16(u8 *p, u32 v)
{
	p[0] = (u8)(v >> 8);
	p[1] = (u8)v;
}

static void p32(u8 *p, u32 v)
{
	p[0] = (u8)(v >> 24);
	p[1] = (u8)(v >> 16);
	p[2] = (u8)(v >> 8);
	p[3] = (u8)v;
}

/* Internet checksum: the 16-bit one's complement sum, folded; cs_fin gives the value to store (0 over a good packet). */
static u32 csum(const u8 *p, u32 n, u32 sum)
{
	for (; n > 1; n -= 2, p += 2)
		sum += ((u32)p[0] << 8) | p[1];
	if (n)
		sum += (u32)p[0] << 8;
	return sum;
}

static u32 cs_fin(u32 s)
{
	while (s >> 16)
		s = (s & 0xFFFF) + (s >> 16);
	return ~s & 0xFFFF;
}

/* ---------------------------------------------------------------- lock (EE off, as ne_net_tx) */

static u64 nl(ns_t *S)
{
	u64 msr;

	__asm__ volatile("mfmsr %0" : "=r"(msr));
	__asm__ volatile("mtmsrd %0,1" : : "r"(msr & ~0x8000ULL) : "memory");
	while (__sync_lock_test_and_set(&S->lock, 1))
		;
	return msr;
}

static void nu(ns_t *S, u64 msr)
{
	__sync_lock_release(&S->lock);
	__asm__ volatile("mtmsrd %0,1" : : "r"(msr) : "memory");
}

/* ---------------------------------------------------------------- transmit */

/* Ethernet header with the same 802.1Q handling as the guest's TX path (ne_dev9_poll): tagged when lv1 gave a VLAN id.
 * Returns the offset of what follows the EtherType. */
static u32 eth(u8 *f, const u8 *dst, u32 type)
{
	u32 o = 12;

	memcpy(f, dst, 6);
	memcpy(f + 6, ne_net.mac, 6);
	if (ne_net.vlan_tx >= 0)
	{
		f[o++] = 0x81;
		f[o++] = 0x00;
		f[o++] = (u8)(ne_net.vlan_tx >> 8);
		f[o++] = (u8)ne_net.vlan_tx;
	}
	p16(f + o, type);
	return o + 2;
}

static void tx_arp(ns_t *S, u32 op, const u8 *dmac, const u8 *tmac, u32 tip)
{
	u8 f[18 + 28 + 14];
	u32 o = eth(f, dmac, 0x0806);

	p16(f + o, 1);
	p16(f + o + 2, 0x0800);
	f[o + 4] = 6;
	f[o + 5] = 4;
	p16(f + o + 6, op);
	memcpy(f + o + 8, ne_net.mac, 6);
	p32(f + o + 14, S->our_ip);
	memcpy(f + o + 18, tmac, 6);
	p32(f + o + 24, tip);
	ne_net_tx(f, o + 28);
}

static void tx_tcp(ns_t *S, u32 fl, u32 seq, u32 ack, const u8 *pl, u32 pn)
{
	u8 f[18 + 20 + 24 + NS_REQ_MAX];
	u32 ip = eth(f, S->srv_mac, 0x0800), t = ip + 20, hl = (fl & F_SYN) ? 24 : 20, tl = hl + pn, sum;

	f[ip] = 0x45;
	f[ip + 1] = 0;
	p16(f + ip + 2, 20 + tl);
	p16(f + ip + 4, S->ipid++);
	p16(f + ip + 6, 0x4000);			/* DF */
	f[ip + 8] = 64;
	f[ip + 9] = 6;
	p16(f + ip + 10, 0);
	p32(f + ip + 12, S->our_ip);
	p32(f + ip + 16, S->srv_ip);
	p16(f + ip + 10, cs_fin(csum(f + ip, 20, 0)));
	p16(f + t, S->sport);
	p16(f + t + 2, S->srv_port);
	p32(f + t + 4, seq);
	p32(f + t + 8, ack);
	f[t + 12] = (u8)((hl / 4) << 4);
	f[t + 13] = (u8)fl;
	p16(f + t + 14, NS_WIN);
	p16(f + t + 16, 0);
	p16(f + t + 18, 0);
	if (fl & F_SYN)
	{
		f[t + 20] = 2;			/* MSS option */
		f[t + 21] = 4;
		p16(f + t + 22, NS_MSS);
	}
	if (pn)
		memcpy(f + t + hl, pl, pn);
	sum = (S->our_ip >> 16) + (S->our_ip & 0xFFFF) + (S->srv_ip >> 16) + (S->srv_ip & 0xFFFF) + 6 + tl;
	p16(f + t + 16, cs_fin(csum(f + t, tl, sum)));
	ne_net_tx(f, t + tl);
}

static void tx_ack(ns_t *S)
{
	tx_tcp(S, F_ACK, S->snd_nxt, S->rcv_nxt, NULL, 0);
	S->ack_sent = S->rcv_nxt;
	S->unacked = 0;
}

/* ---------------------------------------------------------------- receive (the lock is held) */

static void learn(ns_t *S, const u8 *mac)
{
	if (mac[0] & 1)
		return;
	memcpy(S->srv_mac, mac, 6);
	S->mac_ok = 1;
}

static void arp_rx(ns_t *S, const u8 *a)
{
	u32 op = g16(a + 6), sip = g32(a + 14);

	if (g16(a) != 1 || g16(a + 2) != 0x0800 || a[4] != 6 || a[5] != 4)
		return;
	if (sip == S->srv_ip && (op == 1 || op == 2))
		learn(S, a + 8);
	if (op == 1 && !(a[8] & 1))
		tx_arp(S, 2, a + 8, a + 8, sip);	/* who-has our_ip: is-at, to the asker */
}

static void tcp_rx(ns_t *S, const u8 *t, u32 tl)
{
	u32 off, seq, ack, fl, pn, sum;
	const u8 *pl;

	if (tl < 20)
		return;
	off = (u32)(t[12] >> 4) * 4;
	if (off < 20 || off > tl)
		return;
	if (g16(t) != S->srv_port || g16(t + 2) != S->sport)
		return;
	sum = (S->srv_ip >> 16) + (S->srv_ip & 0xFFFF) + (S->our_ip >> 16) + (S->our_ip & 0xFFFF) + 6 + tl;
	if (cs_fin(csum(t, tl, sum)))
	{
		S->bad_sum++;
		return;
	}
	if (S->st == TCP_CLOSED || S->st == TCP_RST)
		return;
	seq = g32(t + 4);
	ack = g32(t + 8);
	fl = t[13];
	pl = t + off;
	pn = tl - off;

	if (S->st == TCP_SYN)
	{
		if (fl & F_RST)
		{
			if ((fl & F_ACK) && ack == S->snd_nxt)
				S->st = TCP_RST;
			return;
		}
		if ((fl & (F_SYN | F_ACK)) == (F_SYN | F_ACK) && ack == S->snd_nxt)
		{
			S->rcv_nxt = seq + 1;
			S->snd_una = ack;
			S->st = TCP_EST;
			tx_ack(S);
		}
		return;
	}
	/* established, or the peer has closed */
	if (fl & F_RST)
	{
		if (SEQ_GEQ(seq, S->rcv_nxt) && SEQ_LT(seq, S->rcv_nxt + NS_WIN))
			S->st = TCP_RST;
		return;
	}
	if (fl & F_SYN)			/* the SYN-ACK again (our ACK was lost) */
	{
		tx_ack(S);
		return;
	}
	if ((fl & F_ACK) && SEQ_LT(S->snd_una, ack) && SEQ_LEQ(ack, S->snd_nxt))
	{
		S->snd_una = ack;
		if (S->req_live && SEQ_GEQ(ack, S->req_seq + S->reqlen))
			S->req_acked = 1;
	}
	if (!pn && !(fl & F_FIN))
		return;
	if (seq != S->rcv_nxt || S->st != TCP_EST)
	{
		S->ooo++;		/* a gap, or old data again: say what we expect (the sender's fast retransmit counts these) */
		tx_ack(S);
		return;
	}
	if (pn)
	{
		if (pn > S->want - S->got)	/* more than was asked for: the stream is out of step */
		{
			S->st = TCP_RST;
			tx_tcp(S, F_RST | F_ACK, S->snd_nxt, S->rcv_nxt, NULL, 0);
			return;
		}
		memcpy(S->dst + S->got, pl, pn);
		S->got += pn;
		S->rcv_nxt += pn;
		S->unacked++;
	}
	if (fl & F_FIN)
	{
		S->rcv_nxt++;
		S->st = TCP_FIN;
		tx_ack(S);
	}
	else if (S->unacked >= 4)
		tx_ack(S);
}

static void ip_rx(ns_t *S, const u8 *smac, const u8 *ip, u32 len)
{
	u32 ihl, tot;

	if (len < 20 || (ip[0] >> 4) != 4)
		return;
	ihl = (u32)(ip[0] & 15) * 4;
	tot = g16(ip + 2);
	if (ihl < 20 || tot < ihl || tot > len)
		return;
	if (cs_fin(csum(ip, ihl, 0)))
	{
		S->bad_sum++;
		return;
	}
	if ((g16(ip + 6) & 0x3FFF) || ip[9] != 6 || g32(ip + 12) != S->srv_ip)	/* fragments, other protocols, other hosts: dropped */
		return;
	learn(S, smac);
	tcp_rx(S, ip + ihl, tot - ihl);
}

/* The demux (ne67ns). nsip may be the guest's own IP, so only what is certainly ours is consumed: TCP from the server's ip:port to
 * nsip (also when no connection is live: stale segments of an earlier connection). Everything else, UDP, ICMP, other TCP, and ALL
 * ARP, is left for the adapter untouched. ARP is still looked at (the lock is taken): a request for nsip is answered, a frame from the
 * server teaches its MAC, but the frame is passed on so the guest's adapter sees it too. */
int ne_ns_rx(const u8 *f, u32 n)
{
	ns_t *S = NS;
	u32 o = 14, et, ihl;
	u64 m;

	if (n < 14)
		return 0;
	et = g16(f + 12);
	if (et == 0x8100)
	{
		if (n < 18)
			return 0;
		et = g16(f + 16);
		o = 18;
	}
	if (et == 0x0806)
	{
		if (n < o + 28 || g32(f + o + 24) != S->our_ip)
			return 0;
		m = nl(S);
		arp_rx(S, f + o);
		nu(S, m);
		return 0;			/* never consumed: the guest may use this IP too */
	}
	if (et == 0x0800)
	{
		if (n < o + 20 || (f[o] >> 4) != 4)
			return 0;
		ihl = (u32)(f[o] & 15) * 4;
		if (ihl < 20 || n < o + ihl + 4)
			return 0;
		if (f[o + 9] != 6 || g32(f + o + 16) != S->our_ip || g32(f + o + 12) != S->srv_ip || g16(f + o + ihl) != S->srv_port)
			return 0;
		m = nl(S);
		ip_rx(S, f + 6, f + o, n - o);
		nu(S, m);
		S->eaten++;
		return 1;
	}
	return 0;
}

/* ---------------------------------------------------------------- the reader's side */

/* Run the receive path once: through the adapter's poll when it is installed (it also moves the guest's frames), else our own drain. */
static void pump(ns_t *S)
{
	u64 m;

	if (ne_dev9_on())
		ne_dev9_poll();
	else
	{
		int n;

		while ((n = ne_net_rx_poll(S->rx, sizeof(S->rx))) > 0)
			ne_ns_rx(S->rx, (u32)n);
	}
	m = nl(S);
	if ((S->st == TCP_EST || S->st == TCP_FIN) && S->rcv_nxt != S->ack_sent)
		tx_ack(S);
	nu(S, m);
}

/* nothing arrived this pass: spin on the descriptor a little (a LAN answers in well under a millisecond), then sleep */
static void idle(u64 waited)
{
	u64 e = lr_tb() + SPIN_TB;

	if (waited < LR_TB_PER_MS)
		while (!ne_net_rx_pending() && (s64)(lr_tb() - e) < 0)
			;
	if (!ne_net_rx_pending())
		ne_usleep(waited < 2 * LR_TB_PER_MS ? 50 : 500);
}

void ne_tcp_abandon(ns_t *S)
{
	u64 m = nl(S);

	if ((S->st == TCP_EST || S->st == TCP_FIN) && S->mac_ok)
		tx_tcp(S, F_RST | F_ACK, S->snd_nxt, S->rcv_nxt, NULL, 0);
	S->st = TCP_RST;
	S->req_live = 0;
	S->dst = NULL;
	S->want = S->got = 0;
	nu(S, m);
}

int ne_tcp_connect(ns_t *S)
{
	u32 i, rto;
	u64 m, t0, iss;

	for (i = 0; i < ARP_TRIES && !S->mac_ok; i++)
	{
		static const u8 bc[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }, zero[6] = { 0, 0, 0, 0, 0, 0 };

		m = nl(S);
		tx_arp(S, 1, bc, zero, S->srv_ip);
		nu(S, m);
		t0 = lr_tb();
		while (!S->mac_ok && lr_tb() - t0 < ARP_MS * LR_TB_PER_MS)
		{
			pump(S);
			if (!S->mac_ok)
				idle(lr_tb() - t0);
		}
	}
	if (!S->mac_ok)
		return LR_E_NODEV;

	m = nl(S);
	S->conns++;
	if (++S->sport < 49152)
		S->sport = 49152;
	iss = lr_tb() * 2654435761ULL + S->sport;
	S->snd_una = (u32)iss;
	S->snd_nxt = (u32)iss + 1;
	S->rcv_nxt = S->ack_sent = S->unacked = 0;
	S->req_live = 0;
	S->dst = NULL;
	S->want = S->got = 0;
	S->st = TCP_SYN;
	nu(S, m);
	for (i = 0, rto = RTO_MS; i < RETRIES && S->st == TCP_SYN; i++, rto <<= 1)
	{
		m = nl(S);
		tx_tcp(S, F_SYN, S->snd_una, 0, NULL, 0);
		nu(S, m);
		t0 = lr_tb();
		while (S->st == TCP_SYN && lr_tb() - t0 < rto * LR_TB_PER_MS)
		{
			pump(S);
			if (S->st == TCP_SYN)
				idle(lr_tb() - t0);
		}
	}
	if (S->st == TCP_EST)
		return 0;
	i = S->st == TCP_RST;
	S->st = TCP_CLOSED;
	return i ? LR_E_XACT : LR_E_TIMEOUT;
}

int ne_tcp_exchange(ns_t *S, const u8 *req, u32 rl, u8 *dst, u32 want)
{
	u64 m, tp, now;
	u32 rto = RTO_MS, tries = 0, last_got = 0;
	u8 last_acked = 0;
	int r;

	if (S->st != TCP_EST || rl > NS_REQ_MAX)
		return LR_E_STATE;
	pump(S);				/* a FIN or reset that arrived while idle: do not send the request into a closed connection */
	if (S->st != TCP_EST)
		return LR_E_STATE;
	m = nl(S);
	S->dst = dst;
	S->want = want;
	S->got = 0;
	memcpy(S->req, req, rl);
	S->reqlen = (u16)rl;
	S->req_seq = S->snd_nxt;
	S->snd_nxt += rl;
	S->req_acked = 0;
	S->req_live = 1;
	tx_tcp(S, F_ACK | F_PSH, S->req_seq, S->rcv_nxt, S->req, rl);
	S->ack_sent = S->rcv_nxt;
	S->unacked = 0;
	nu(S, m);
	tp = lr_tb();
	for (;;)
	{
		pump(S);
		now = lr_tb();
		if (S->got == S->want)
		{
			r = 0;
			break;
		}
		if (S->st != TCP_EST)
		{
			r = LR_E_XACT;		/* reset, or the server closed on us (its way of saying the read failed) */
			break;
		}
		if (S->got != last_got || S->req_acked != last_acked)
		{
			last_got = S->got;
			last_acked = S->req_acked;
			tp = now;
			rto = RTO_MS;
			tries = 0;
		}
		else if ((s64)(now - tp) >= (s64)(rto * LR_TB_PER_MS))
		{
			if (tries >= RETRIES)
			{
				r = LR_E_TIMEOUT;
				break;
			}
			m = nl(S);
			if (!S->req_acked)
			{
				tx_tcp(S, F_ACK | F_PSH, S->req_seq, S->rcv_nxt, S->req, S->reqlen);	/* the request again */
				S->rexmit++;
			}
			else
			{
				int k;

				for (k = 0; k < 3; k++)		/* three duplicate ACKs: the sender's fast retransmit */
					tx_ack(S);
				S->dup_tx += 3;
			}
			nu(S, m);
			tries++;
			rto <<= 1;
			tp = now;
		}
		idle(now - tp);
	}
	m = nl(S);
	S->req_live = 0;
	S->dst = NULL;
	nu(S, m);
	return r;
}
