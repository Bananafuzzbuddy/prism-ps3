/* ne66ns: a minimal TCP client on the NE wired NIC (ARP, IPv4, one TCP connection, in-order data only).
 * Written from the protocol standards (RFC 826 ARP, 791 IPv4, 793 TCP) and NS_SPEC.md part 1; nothing else.
 * The state lives in the module's shared scratch (ne_shared, mod_main.c), not in .bss: see ne_ns.h. */
#ifndef PRISM_NE_TCP_H
#define PRISM_NE_TCP_H

#include "ne.h"

#define NS_PATH_MAX	256
#define NS_REQ_MAX	(16 + NS_PATH_MAX)
#define NS_RXBUF	1600
#define NS_MSS		1460
#define NS_WIN		11680		/* 8 segments: the NIC ring holds 16 frames, the guest's traffic shares it */

enum { TCP_CLOSED = 0, TCP_SYN, TCP_EST, TCP_FIN /* the peer closed */, TCP_RST /* reset or abandoned */ };

typedef struct
{
	/* ---- from the cfg: kept when the client starts (ne_ns_start) */
	u32 srv_ip, our_ip;
	u16 srv_port;
	u8 have, bad;			/* bit 0 ns=, 1 nsfile=, 2 nsip=: seen / malformed */
	char path[NS_PATH_MAX];
	/* ---- zeroed at start from here on (the lock is the first of them) */
	volatile u32 lock;
	u8 srv_mac[6];
	u8 mac_ok, st;
	u16 sport, ipid;
	u32 snd_una, snd_nxt, rcv_nxt, ack_sent, unacked;
	u32 req_seq;
	u16 reqlen;
	u8 req_live, req_acked;
	u8 *dst;			/* where the reply goes: the caller's buffer, written by the receive path */
	u32 want, got;
	s64 fsize;
	u32 conns, nfail, bad_sum, ooo, dup_tx, rexmit, eaten;
	u8 req[NS_REQ_MAX];
	u8 rx[NS_RXBUF];
} ns_t;

/* the one instance: the module's shared scratch (mod_main.c), 0x20000 bytes, USB speed-test buffer in USB mode */
#define NS_SCRATCH_SZ	0x20000
extern u8 ne_shared[NS_SCRATCH_SZ];
#define NS		((ns_t *)(void *)ne_shared)

extern int ne_ns_active;		/* 1 once the client runs: ne_dev9_poll hands it the frames that are its own */

int  ne_ns_rx(const u8 *f, u32 n);	/* RX demux: 1 = the frame is ours (TCP from the server to nsip; ARP is never consumed), 0 = leave it to the adapter */
int  ne_tcp_connect(ns_t *S);		/* ARP the server, then SYN; 0 = established */
int  ne_tcp_exchange(ns_t *S, const u8 *req, u32 rl, u8 *dst, u32 want);	/* send req, receive exactly want bytes into dst */
void ne_tcp_abandon(ns_t *S);		/* RST (if up) and forget the connection */

#endif
