/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
/* W7 (12-15): scan, join and data on the slim's internal Wi-Fi chip, after ne_jup.c's bring-up.
 * Source of every command, order and layout: the XMB's own code, read statically (re_notes/vsh_eurus_scan_join_2026-12-15.md:
 * vsh 0x27D9C and 0x27AB8; events and EP6: lv2 0xA7B60, 0xB696C, 0xB6CE8). The chip takes the passphrase itself.
 * ne_wl_poll (the USB frame pass) sends commands and logs; the callbacks store, or hand a frame to the PS2 adapter.
 * NEVER logged: the key, its length, BSSIDs, or a network name beyond its first 3 characters. */
#include "ne.h"
#include "ne_libc.h"
#include "ne_api.h"
#include "lr.h"
#include "ne_usb.h"
#include "ne_net.h"
#include "ne_dev9.h"
#include "ne_wl.h"

#define WLD __attribute__((section(".data")))	/* the .bss is full */
#define HDRS		36		/* 3 + 21 + 12: packet, command and eurus headers */
#define CMD_MAX		1536		/* the longest: 0x1033, 36 + 0x5A4 */
#define ANS_MAX		1536
#define EP6_MAX		0x620
#define RX_N		3
#define TX_N		2
#define CMD_TMO_MS	3000
#define SCAN_TMO_MS	8000		/* 14 channels of 250 ms, twice; then the list is asked for anyway */
#define SCANS		4
#define SCAN_GAP_MS	2000
#define JOIN_TMO_MS	15000
#define WATCH_MS	10000		/* jup=10: events after the join */
#define TX_TMO_MS	5000
#define EVQ		32
#define DQ_MAX		576		/* the longest DNS question kept for a repeat: 14 + 20 + 8 + 512, and some IP options */
#define DQ_AGAIN_MS	1000		/* no answer after this long: the question goes out again */
#define DQ_AGAIN	2		/* repeats of one question at most */

/* the tail of the patch table's window (ne_dev9.h NE_CHT_BASE..END, ne_cht.c uses 45 KB of 64): zeroed every boot */
typedef struct
{
	u8 cmd[CMD_MAX] __attribute__((aligned(64)));
	u8 ans[ANS_MAX] __attribute__((aligned(64)));
	u8 rx[RX_N][(EP6_MAX + 63) & ~63] __attribute__((aligned(64)));
	u8 tx[TX_N][(EP6_MAX + 63) & ~63] __attribute__((aligned(64)));
	u32 ev[EVQ][7];		/* type, id, length, u32 at +0x18, u32 at +0x24, u32 at +0x14, ms since the command */
	u8 ssid[32], key[64];
	u8 bssid[6], rates[16], xrates[16], group[4];
	u8 dq[DQ_MAX];		/* ne64dns: the PS2's last DNS question, the whole frame */
} wl_area;
typedef char wl_area_fits[(sizeof(wl_area) <= NE_WL_END - NE_WL_BASE) ? 1 : -1];
#define W	(*(wl_area *)NE_WL_BASE)

enum { S_OFF, S_RUN, S_WATCH, S_DATA, S_END };
enum { C_1037, C_1031, C_1041, C_SCAN, C_LIST, C_01ED, C_1025, C_1005, C_SEC, C_JOIN, C_N };
enum { SEC_OPEN, SEC_WPA, SEC_WPA2, SEC_WEP, SEC_NO };

static u32 ssid_n WLD, key_n WLD, cred WLD;
static u32 mode WLD, st WLD, c_i WLD, sent WLD, code WLD, tag WLD, ev_done WLD, ev_log WLD;
static volatile u32 gen WLD, out_ok WLD, out_bad WLD, got WLD, ans_st WLD, ans_len WLD, ans_n WLD, evn WLD, fin WLD, stray WLD;
static u64 t0 WLD, t_rep WLD, t_hold WLD;
static u32 scans WLD, hold WLD;
static volatile u32 fin_ev WLD, fin_ms WLD;	/* the event that ended the last wait */
static ne_wl_dev dv WLD;
static u32 sec WLD, cap WLD, chan WLD, rates_n WLD, xrates_n WLD, aes WLD;
static int pin WLD = -1, pout WLD = -1;
static volatile u32 up WLD, rx_ok WLD, rx_empty WLD, rx_bad WLD, rx_dead WLD, tx_ok WLD, tx_bad WLD, tx_busy WLD, ev_lost WLD;
static u64 tx_t[TX_N] WLD;
static u32 ep6_pkt WLD = 512;
#define SEEN_N	12		/* the first frames each way: length and type only, never an address */
static u32 rx_seen[SEEN_N] WLD, tx_seen[SEEN_N] WLD;
static volatile u32 rx_sn WLD, tx_sn WLD;
static u32 rx_sl WLD, tx_sl WLD;
static u32 n_rep WLD;
#define DNS_N	16		/* the first DNS questions and answers: when, and the answer's code; never a name or an address */
static u32 dq_ms[DNS_N] WLD, da_ms[DNS_N] WLD, da_rc[DNS_N] WLD;
static volatile u32 dq_n WLD, da_n WLD;
static u32 dq_l WLD, da_l WLD;
static u32 dq_id[DNS_N] WLD;			/* the question's id, bit 31 = its server is on the local network */
/* ne64dns: an unanswered question is sent again. The frame pass owns all of it but dr_ans, which only the read callback writes:
 * dr_key = a count << 16 | the question's id, one word, so the callback can never mix two questions up. 0 = none is open */
static volatile u32 dr_key WLD, dr_ans WLD;
static u32 dr_cnt WLD, dr_len WLD, dr_n WLD, dr_log WLD;
static u64 dr_t WLD;
static u64 t_data WLD;

static u32 le16(const u8 *p) { return (u32)(p[0] | p[1] << 8); }
static u32 le32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
static int late(u64 t, u32 ms) { return lr_tb() - t > (u64)ms * LR_TB_PER_MS; }

/* ------------------------------------------------------------------ the network to join */

static int hexv(u8 c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

void ne_wl_cred(const u8 *s, u32 sn, const u8 *k, u32 kn, const char *from)
{
	u32 i;

	if (!sn || sn > 32 || kn > 64)
	{
		lr_log("wl: no usable network in %s\n", from);
		return;
	}
	if (kn == 64)
	{
		/* 64 hex digits = the 32-byte key itself */
		for (i = 0; i < 64; i++)
			if (hexv(k[i]) < 0)
			{
				lr_log("wl: the key in %s is not usable\n", from);
				return;
			}
		for (i = 0; i < 32; i++)
			W.key[i] = (u8)(hexv(k[2 * i]) << 4 | hexv(k[2 * i + 1]));
		kn = 32;
		cred = 2;
	}
	else
	{
		if (kn && kn < 8)
		{
			lr_log("wl: the key in %s is too short for WPA\n", from);
			return;
		}
		memcpy(W.key, k, kn);
		cred = 1;
	}
	memcpy(W.ssid, s, sn);
	ssid_n = sn;
	key_n = kn;
	lr_log("wl: network taken from %s (%s)\n", from, kn ? "with a key" : "no key");
}

int ne_wl_cred_ok(void)
{
	return cred != 0;
}

/* ps2_emu's start block (lr/app/src/ps2cap_core.c's table): 0x32 name[33], 0x54 key[65] */
void ne_wl_boot_block(const u8 *b, u32 n)
{
	u32 s, k;

	if (n < 0x54 + 0x41)
		return;
	for (s = 0; s < 33 && b[0x32 + s]; s++)
		;
	for (k = 0; k < 65 && b[0x54 + k]; k++)
		;
	ne_wl_cred(b + 0x32, s, b + 0x54, k, "the XMB's settings");
}

void ne_wl_cred_file(char *t)
{
	const char *s = 0, *k = 0;
	u32 sn = 0, kn = 0, n;

	while (*t)
	{
		for (n = 0; t[n] && t[n] != '\n' && t[n] != '\r'; n++)
			;
		if (n >= 5 && !memcmp(t, "ssid=", 5))
		{
			s = t + 5;
			sn = n - 5;
		}
		else if (n >= 4 && !memcmp(t, "key=", 4))
		{
			k = t + 4;
			kn = n - 4;
		}
		t += n;
		while (*t == '\n' || *t == '\r')
			t++;
	}
	if (s)
		ne_wl_cred((const u8 *)s, sn, (const u8 *)k, kn, "prism_wifi.txt");
	else
		lr_log("wl: prism_wifi.txt has no ssid= line\n");
}

/* The network to join: the XMB's own settings in the start file, or prism_wifi.txt if there is one. Read into the command
 * buffer (idle until the chip is up), which is wiped after; only which source was used is logged. */
#define START_FILE	"/tmp/game/ps2bootparam.dat"
#define CRED_FILE	"/tmp/prism_wifi.txt"
#define CRED_MAX	0x200

void ne_wl_cred_read(void)
{
	int fd = ne_ufs_open(START_FILE);
	s64 n;

	memset(W.cmd, 0, sizeof(W.cmd));
	if (fd >= 0)
	{
		if (ne_ufs_read(fd, 0, W.cmd, CRED_MAX) == CRED_MAX)
			ne_wl_boot_block(W.cmd, CRED_MAX);
		ne_ufs_close(fd);
	}
	memset(W.cmd, 0, sizeof(W.cmd));
	fd = ne_ufs_open(CRED_FILE);
	if (fd >= 0)
	{
		n = ne_ufs_size(fd);
		if (n > 0 && n < CRED_MAX && ne_ufs_read(fd, 0, W.cmd, (u64)n) == n)
			ne_wl_cred_file((char *)W.cmd);
		else
			lr_log("wl: prism_wifi.txt is empty, too long or not readable\n");
		ne_ufs_close(fd);
	}
	memset(W.cmd, 0, sizeof(W.cmd));
	if (!ne_wl_cred_ok())
		lr_log("wl: no network name and key: a scan only\n");
}

/* ------------------------------------------------------------------ EP5: commands, answers, events */

void ne_wl_answer(const u8 *b, u32 n)
{
	u32 m;

	if (st != S_RUN || !sent || got || n < HDRS || le16(b + 24) != code + 1 || le16(b + 8) != tag || le16(b + 26) != tag)
	{
		stray++;
		return;
	}
	ans_st = le16(b + 28);
	ans_len = le16(b + 30);
	m = n - HDRS < ans_len ? n - HDRS : ans_len;
	if (m > ANS_MAX)
		m = ANS_MAX;
	memcpy(W.ans, b + HDRS, m);
	ans_n = m;
	__asm__ volatile("sync" ::: "memory");
	got = 1;
}

/* lv2 0xA6BC4: an event that finishes a command finishes ANY waiting one; it never looks at which (the slim's scan ends
 * with 80/4, 12-15 W7). 1 = scan, 2 = join; only 400/4 is kept off the join: a late one of the scan's. */
static u32 finishes(u32 t, u32 id)
{
	if (t == 0x400 && id == 4)
		return 1;
	if ((t == 0x100 && id == 0x10) || (t == 0x80 && (id == 2 || id == 4 || id == 8)))
		return 3;
	return 0;
}

void ne_wl_event(const u8 *r)
{
	u32 k = evn, f, ms = (u32)((lr_tb() - t0) / LR_TB_PER_MS);

	if (st == S_OFF || st == S_END)
		return;
	if (k - ev_log < EVQ)
	{
		u32 *e = W.ev[k % EVQ];

		e[0] = le32(r);
		e[1] = le32(r + 4);
		e[2] = le32(r + 12);
		e[3] = le32(r + 0x18);
		e[4] = le32(r + 0x24);
		e[5] = le32(r + 0x14);
		e[6] = ms;
		__asm__ volatile("sync" ::: "memory");
		evn = k + 1;
	}
	else
		ev_lost++;
	f = finishes(le32(r), le32(r + 4));
	if (f & ~fin)
	{
		fin_ev = le32(r) << 16 | (le32(r + 4) & 0xFFFF);
		fin_ms = ms;
		__asm__ volatile("sync" ::: "memory");
		fin |= f;
	}
}

static void out_cb(int result, int count, void *arg)
{
	(void)count;
	if ((u32)(unsigned long)arg != gen)
		return;
	if (result)
		out_bad = 1;
	else
		out_ok = 1;
}

/* send the command whose payload (plen bytes) is already in W.cmd after the headers */
static int send(u32 c, u32 plen)
{
	u8 *b = W.cmd;

	code = c;
	tag++;
	b[0] = b[1] = 1;
	b[2] = 6;
	b[4] = 1;
	b[8] = (u8)tag;
	b[9] = (u8)(tag >> 8);
	b[24] = (u8)c;
	b[25] = (u8)(c >> 8);
	b[26] = (u8)tag;
	b[27] = (u8)(tag >> 8);
	b[28] = 0x0A;
	b[30] = (u8)plen;
	b[31] = (u8)(plen >> 8);
	out_ok = out_bad = got = 0;
	gen++;
	t0 = lr_tb();
	sent = 1;
	__asm__ volatile("sync" ::: "memory");
	return ne_usbd_intr(dv.pout, b, (int)(HDRS + plen), (ne_usb_cb)(void *)out_cb, (void *)(unsigned long)gen);
}

static u32 ie(u8 *p, u32 id, const u8 *d, u32 n)
{
	p[0] = (u8)id;
	p[1] = (u8)n;
	memcpy(p + 2, d, n);
	return n + 2;
}

/* ------------------------------------------------------------------ the scan's list */

static int oui(const u8 *p, u32 a, u32 t)
{
	return le32(p) == (a | t << 24);
}
#define RSN	0xAC0F00u		/* 00 0F AC */
#define MSO	0xF25000u		/* 00 50 F2 */

/* a WPA2 (o = RSN) or WPA (o = MSO) element's body: 1 = a PSK network this chip can join; *a = AES; group copied */
static int suites(const u8 *p, u32 n, u32 o, u32 *a, u8 *grp)
{
	u32 k, c, at, ccmp = 0, tkip = 0, psk = 0;

	if (n < 8 || le16(p) != 1)
		return 0;
	memcpy(grp, p + 2, 4);
	c = le16(p + 6);
	at = 8;
	if (c > 8 || at + 4 * c + 2 > n)
		return 0;
	for (k = 0; k < c; k++, at += 4)
	{
		ccmp |= oui(p + at, o, 4);
		tkip |= oui(p + at, o, 2);
	}
	c = le16(p + at);
	at += 2;
	if (c > 8 || at + 4 * c > n)
		return 0;
	for (k = 0; k < c; k++, at += 4)
		psk |= oui(p + at, o, 2);
	*a = ccmp;
	return psk && (ccmp || tkip);
}

/* vsh 0x27AB8: count, then records {u16 length, BSSID, signal, .., capability at +0x13, elements from +0x15}.
 * 1 = the wanted network was found and kept */
static int list(void)
{
	static const char *const nm[] = { "open", "WPA", "WPA2", "WEP", "not usable" };
	const u8 *a = W.ans;
	u32 n, at = 1, k, found = 0;

	n = ans_n ? a[0] : 0;
	lr_log("wl: scan: %u networks (%u bytes)\n", n, ans_n);
	for (k = 0; k < n && at + 0x15 <= ans_n; k++)
	{
		const u8 *r = a + at, *s = 0;
		u32 end = 2 + le16(r), q = 0x15, sn = 0, ch = 0, sc, wa = 0, va = 0, have = 0, rn = 0, xn = 0;
		u8 rt[16], xr[16], g2[4], g1[4];

		if (end < 0x15 || at + end > ans_n)
		{
			lr_log("wl: record %u is cut off\n", k);
			break;
		}
		while (q + 2 <= end && q + 2 + r[q + 1] <= end)
		{
			const u8 *d = r + q + 2;
			u32 dn = r[q + 1];

			if (r[q] == 0 && !s)
			{
				s = d;
				sn = dn;
			}
			else if (r[q] == 1)
				memcpy(rt, d, rn = dn > 16 ? 16 : dn);
			else if (r[q] == 0x32)
				memcpy(xr, d, xn = dn > 16 ? 16 : dn);
			else if (r[q] == 3 && dn)
				ch = d[0];
			else if (r[q] == 48)
				have |= 1 | (u32)suites(d, dn, RSN, &wa, g2) << 1;
			else if (r[q] == 221 && dn >= 4 && oui(d, MSO, 1))
				have |= 4 | (u32)suites(d + 4, dn - 4, MSO, &va, g1) << 3;
			q += 2 + dn;
		}
		sc = have & 2 ? SEC_WPA2 : have & 8 ? SEC_WPA : have ? SEC_NO : le16(r + 0x13) & 0x10 ? SEC_WEP : SEC_OPEN;
		q = cred && sn == ssid_n && !memcmp(s, W.ssid, sn);
		if (q || k < 12)		/* never a name or an address: these are the neighbours' networks too */
			lr_log("wl: net %u: ch %u signal %u %s%s\n", k, ch, r[8], nm[sc], q ? "  <- ours" : "");
		/* the first one that can be joined, as the XMB takes the first match */
		if (q && (!found || (sec >= SEC_WEP && sc < SEC_WEP)))
		{
			found = 1;
			sec = sc;
			cap = (u32)r[0x13] << 8 | r[0x14];	/* as the XMB keeps it: the two bytes in order */
			chan = ch;
			memcpy(W.bssid, r + 2, 6);
			memcpy(W.rates, rt, rates_n = rn);
			memcpy(W.xrates, xr, xrates_n = xn);
			aes = sc == SEC_WPA2 ? wa : va;
			memcpy(W.group, sc == SEC_WPA2 ? g2 : g1, 4);
		}
		at += end;
	}
	return (int)found;
}

static int rate54(const u8 *r, u32 n)		/* vsh 0x279D0: 54 Mbit/s in the list */
{
	u32 k;

	for (k = 0; k < n && r[k]; k++)
		if ((r[k] & 0x7F) == 0x6C)
			return 1;
	return 0;
}

/* ------------------------------------------------------------------ the sequence (vsh 0x27D9C) */

static int next(void)
{
	u8 *p = W.cmd + HDRS;
	u32 n, k, b, suite;

	memset(W.cmd, 0, sizeof(W.cmd));
	switch (c_i)
	{
	case C_1037:					/* disconnect: vsh 0x28710, after a try that failed */
		return send(0x1037, 1);
	case C_1031:
		return send(0x1031, 2);
	case C_1041:
		memcpy(p, ne_net.mac, 6);
		return send(0x1041, 6);
	case C_SCAN:
		p[1] = 1;
		p[2] = 250;
		n = 10;
		b = ne_net_chan_r ? 0x7FF : (u32)(ne_net_chan >> 48);
		for (k = 0; k < 14; k++)
			if (b >> k & 1)
				p[n + 2 + p[n + 1]++] = (u8)(k + 1);
		p[n] = 3;
		n += 2 + p[n + 1];
		fin = 0;
		scans++;
		return send(0x1035, n);
	case C_LIST:
		return send(0x1033, 0x5A4);
	case C_01ED:
		p[4] = 1;
		p[5] = 2;
		p[6] = 0xFF;
		p[7] = p[8] = p[10] = 4;
		p[9] = 10;
		if (rate54(W.rates, rates_n) || rate54(W.xrates, xrates_n))
			p[7] = p[10] = 0x16;
		return send(0x01ED, 11);
	case C_1025:
		p[0] = !(cap & 0x2000);			/* no short preamble */
		return send(0x1025, 4);
	case C_1005:
		memcpy(p + 4, W.bssid, 6);
		k = cap & ~2u;
		p[10] = (u8)(k >> 8);
		p[11] = (u8)k;
		n = 12;
		n += ie(p + n, 0, W.ssid, ssid_n);
		n += ie(p + n, 1, W.rates, rates_n);
		k = xrates_n;
		/* a transfer of a whole number of 64-byte packets would need an empty packet after it: one rate fewer */
		if (k && (HDRS + n + 2 + k + 3) % 64 == 0)
			k--;
		n += ie(p + n, 0x32, W.xrates, k);
		p[n] = 3;
		p[n + 1] = 1;
		p[n + 2] = (u8)chan;
		return send(0x1005, n + 3);
	case C_SEC:
		if (sec == SEC_OPEN)
			return send(0x1015, 68);
		p[0] = 1;
		p[1] = sec == SEC_WPA2;
		p[2] = cred == 2;
		memcpy(p + 3, W.key, key_n);
		suite = sec == SEC_WPA2 ? RSN : MSO;
		memcpy(p + 0x43, W.group, 4);
		for (k = 0; k < 3; k++)
			p[0x47 + k] = p[0x4B + k] = (u8)(suite >> (8 * k));
		p[0x4A] = aes ? 4 : 2;
		p[0x4E] = 2;
		return send(0x1019, 79);
	default:
		fin = 0;
		return send(0x1001, 1);
	}
}

static int stopped(const char *why)
{
	lr_log("wl: stopped: %s\n", why);
	st = S_END;
	return -1;
}

/* disconnect, then the whole sequence again (the XMB's order); 0 = often enough */
static int again(const char *why)
{
	if (scans >= SCANS)
		return 0;
	lr_log("wl: scan %u of %u: %s: again in 2 s\n", scans, SCANS, why);
	c_i = C_1037;
	sent = ev_done = 0;
	hold = 1;
	t_hold = lr_tb();
	return 1;
}

static void log_events(void)
{
	while (ev_log != evn)
	{
		const u32 *e = W.ev[ev_log % EVQ];

		/* the first data bytes only of a short one: a longer one may start with an access point's address */
		if (e[2] <= 4)
			lr_log("wl: event type %x id %x len %u (%x, %x) +%u ms data %08x\n", e[0], e[1], e[2], e[3], e[4], e[6], e[5]);
		else
			lr_log("wl: event type %x id %x len %u (%x, %x) +%u ms\n", e[0], e[1], e[2], e[3], e[4], e[6]);
		ev_log++;
	}
}

/* ------------------------------------------------------------------ EP6: the PS2 adapter's frames */

static void seen(u32 *t, volatile u32 *n, const u8 *f, u32 len)
{
	if (*n >= SEEN_N)
		return;
	t[*n] = len << 16 | (u32)f[12] << 8 | f[13];
	__asm__ volatile("sync" ::: "memory");
	++*n;
}

static void seen_log(const char *dir, const u32 *t, u32 n, u32 *done)
{
	for (; *done < n; ++*done)
		lr_log("wl: %s frame %u: %u bytes, type %04x\n", dir, *done + 1, t[*done] >> 16, t[*done] & 0xFFFF);
}

/* a whole DNS message over IPv4 / UDP: its offset in the frame, or 0. port: 2 = sent to port 53, 0 = sent from it */
static u32 dns_at(const u8 *f, u32 len, u32 port)
{
	u32 h = (f[14] & 15u) * 4, u = 14 + h;

	if (len < 14 + 20 + 8 + 12 || f[12] != 8 || f[13] || f[14] >> 4 != 4 || h < 20 || f[23] != 17 || (f[20] & 0x1F) || f[21] ||
	    len < u + 8 + 12 || f[u + port] || f[u + port + 1] != 53)
		return 0;
	return u + 8;
}

/* Is the server on the local network? The frame holds no netmask, so this is an estimate: a private or link-local target (10/8,
 * 172.16/12, 192.168/16, 169.254/16), or one that shares the sender's first 3 bytes. Only the yes / no is kept. */
static u32 dns_local(const u8 *f)
{
	const u8 *d = f + 30;

	return d[0] == 10 || (d[0] == 172 && (d[1] & 0xF0) == 16) || (d[0] == 192 && d[1] == 168) || (d[0] == 169 && d[1] == 254) ||
	       !memcmp(d, f + 26, 3);
}

/* dq_* is written by the frame pass only, da_* by the read callback only; the count goes last */
static void dns_note(const u8 *f, u32 len, int answer)
{
	u32 at = dns_at(f, len, answer ? 0 : 2), ms = (u32)((lr_tb() - t_data) / LR_TB_PER_MS), n, id, key;

	if (!at)
		return;
	id = (u32)f[at] << 8 | f[at + 1];
	n = answer ? da_n : dq_n;
	if (n < DNS_N)
	{
		if (answer)
		{
			da_ms[n] = ms;
			da_rc[n] = id << 16 | (f[at + 3] & 15u);
		}
		else
		{
			dq_ms[n] = ms;
			dq_id[n] = dns_local(f) << 31 | id;
		}
	}
	__asm__ volatile("sync" ::: "memory");
	if (answer)
	{
		da_n = n + 1;
		key = dr_key;
		if (key && (key & 0xFFFF) == id)
			dr_ans = key;
	}
	else
		dq_n = n + 1;
}

/* A question of the PS2 is about to leave: keep it. The newest one only; one too long to keep is not repeated. */
static void dns_keep(const u8 *f, u32 len)
{
	u32 at = dns_at(f, len, 2);

	if (!at)
		return;
	dr_key = 0;
	if (len > DQ_MAX)
		return;
	memcpy(W.dq, f, len);
	dr_len = len;
	dr_n = 0;
	dr_t = lr_tb();
	dr_cnt = (dr_cnt & 0x7FFF) + 1;		/* never 0 */
	dr_key = dr_cnt << 16 | (u32)f[at] << 8 | f[at + 1];
	__asm__ volatile("sync" ::: "memory");
}

/* The open question's frame once more, if it is due: its length, or 0 */
static u32 dns_again(u8 *to)
{
	if (!dr_key || dr_ans == dr_key || dr_n >= DQ_AGAIN || !late(dr_t, DQ_AGAIN_MS))
		return 0;
	dr_n++;
	dr_t = lr_tb();
	memcpy(to, W.dq, dr_len);
	if (dr_log < DNS_N)
	{
		dr_log++;
		lr_log("wl: dns question %u: no answer, repeat %u at +%u ms\n", dq_n, dr_n, (u32)((dr_t - t_data) / LR_TB_PER_MS));
	}
	return dr_len;
}

static void dns_log(void)
{
	for (; dq_l < dq_n && dq_l < DNS_N; dq_l++)
		lr_log("wl: dns question %u at +%u ms, id %04x, %s\n", dq_l + 1, dq_ms[dq_l], dq_id[dq_l] & 0xFFFF,
		       dq_id[dq_l] >> 31 ? "local server" : "outside server");
	for (; da_l < da_n && da_l < DNS_N; da_l++)
		lr_log("wl: dns answer %u at +%u ms, id %04x, code %u\n", da_l + 1, da_ms[da_l], da_rc[da_l] >> 16, da_rc[da_l] & 15);
}

static void rx_cb(int result, int count, void *arg);

static int rx_submit(u32 k)
{
	return ne_usbd_bulk(pin, W.rx[k], EP6_MAX, (ne_usb_cb)(void *)rx_cb, (void *)(unsigned long)(gen << 2 | k));
}

static void rx_cb(int result, int count, void *arg)
{
	u32 a = (u32)(unsigned long)arg, k = a & 3;

	if (st != S_DATA || a >> 2 != (gen & 0x3FFFFFFF) || k >= RX_N)
		return;
	if (result)
	{
		rx_bad++;
		rx_dead++;		/* not resubmitted from here: the poll decides */
		return;
	}
	if (count == 0x10)
		rx_empty++;
	else if (count >= 14 && count <= EP6_MAX)
	{
		rx_ok++;
		seen(rx_seen, &rx_sn, W.rx[k], (u32)count);
		dns_note(W.rx[k], (u32)count, 1);
		ne_dev9_wl_rx(W.rx[k], (u32)count);
	}
	else
		rx_bad++;
	if (rx_submit(k))
		rx_dead++;
}

static void tx_cb(int result, int count, void *arg)
{
	u32 a = (u32)(unsigned long)arg, k = a & 3;

	(void)count;
	if (a >> 2 != (gen & 0x3FFFFFFF) || k >= TX_N)
		return;
	if (result)
		tx_bad++;
	else
		tx_ok++;
	__sync_fetch_and_and(&tx_busy, ~(1u << k));
}

static void tx_pump(void)
{
	u32 k, n;

	for (k = 0; k < TX_N; k++)
	{
		if (tx_busy >> k & 1)
			continue;
		n = ne_dev9_wl_tx(W.tx[k], EP6_MAX - 1);
		if (n)
		{
			seen(tx_seen, &tx_sn, W.tx[k], n);
			dns_note(W.tx[k], n, 0);
			dns_keep(W.tx[k], n);
		}
		else if (tx_busy || !(n = dns_again(W.tx[k])))	/* a repeat: no frame of the PS2 waits, and one buffer stays free for the next */
			return;
		if (n % ep6_pkt == 0)
			W.tx[k][n++] = 0;	/* no empty packet can be sent: one byte of Ethernet padding ends the transfer */
		__sync_fetch_and_or(&tx_busy, 1u << k);
		tx_t[k] = lr_tb();
		if (ne_usbd_bulk(pout, W.tx[k], (int)n, (ne_usb_cb)(void *)tx_cb, (void *)(unsigned long)(gen << 2 | k)))
		{
			tx_bad++;
			__sync_fetch_and_and(&tx_busy, ~(1u << k));
		}
	}
}

static int data_start(void)
{
	u32 k;

	if (!dv.ein || !dv.eout)
	{
		lr_log("wl: EP6 in %s, out %s, %u endpoints looked at\n", dv.ein ? "found" : "missing", dv.eout ? "found" : "missing", dv.eps);
		return stopped("no EP6 in the chip's descriptors");
	}
	k = le16(dv.eout + 4) & 0x7FF;
	ep6_pkt = k ? k : 512;
	pin = ne_usbd_open_pipe(dv.dev, dv.ein);
	pout = ne_usbd_open_pipe(dv.dev, dv.eout);
	lr_log("wl: EP6 pipes %d %d, packet %u\n", pin, pout, ep6_pkt);
	if (pin < 0 || pout < 0)
		return stopped("EP6 did not open");
	gen++;
	st = S_DATA;
	n_rep = 0;
	dr_key = 0;
	t_rep = t_data = lr_tb();
	__asm__ volatile("sync" ::: "memory");
	for (k = 0; k < RX_N; k++)
		if (rx_submit(k))
			return stopped("EP6 refused a read");
	up = 1;
	lr_log("wl: the PS2 network adapter is on Wi-Fi now\n");
	lr_log_flush();
	return 0;
}

static int data_poll(void)
{
	u32 k;

	tx_pump();
	seen_log("tx", tx_seen, tx_sn, &tx_sl);
	seen_log("rx", rx_seen, rx_sn, &rx_sl);
	dns_log();
	for (k = 0; k < TX_N; k++)
		if ((tx_busy >> k & 1) && late(tx_t[k], TX_TMO_MS))
			return stopped("a send did not finish in 5 s");
	if (rx_dead)
		return stopped("a read from the chip failed");
	if (late(t_rep, n_rep < 12 ? 5000 : 60000))	/* the log has 32 KB for the whole game */
	{
		n_rep++;
		t_rep = lr_tb();
		lr_log("wl: rx %u empty %u bad %u | tx %u bad %u | events %u lost %u | dns asked %u answered %u\n", rx_ok, rx_empty, rx_bad, tx_ok, tx_bad, evn,
		       ev_lost, dq_n, da_n);
	}
	return 0;
}

/* ------------------------------------------------------------------ the frame pass */

void ne_wl_start(u32 m, const ne_wl_dev *d)
{
	mode = m;
	dv = *d;
	c_i = C_1031;
	sent = evn = ev_log = fin = stray = scans = hold = ev_done = 0;
	t0 = lr_tb();
	tag = 0x100;			/* the bring-up used 1..15 */
	gen++;
	lr_log("wl: jup=%u: scan%s\n", m, m >= NE_WL_DATA ? ", join, PS2 network traffic" : m == NE_WL_JOIN ? ", join" : " only");
	__asm__ volatile("sync" ::: "memory");
	st = S_RUN;
}

int ne_wl_up(void)
{
	return up != 0;
}

void ne_wl_stop(int gone)
{
	up = 0;
	dr_key = 0;
	if (st == S_OFF)
		return;
	st = S_END;
	gen++;
	__asm__ volatile("sync" ::: "memory");
	if (!gone)
	{
		if (pin >= 0)
			ne_usbd_close_pipe(pin);
		if (pout >= 0)
			ne_usbd_close_pipe(pout);
	}
	if (pin >= 0 || pout >= 0)
		lr_log("wl: EP6 pipes %s\n", gone ? "left open (the device detached)" : "closed");
	pin = pout = -1;
	st = S_OFF;
}

int ne_wl_poll(void)
{
	u32 want;

	log_events();
	if (st == S_DATA)
		return data_poll();
	if (st == S_WATCH)
		return late(t0, WATCH_MS) ? 1 : 0;
	if (st != S_RUN)
		return st == S_END ? -1 : 1;
	if (!sent)
	{
		if (c_i == C_1031 && hold)
		{
			if (!late(t_hold, SCAN_GAP_MS))
				return 0;
			hold = 0;
		}
		if (next())
			return stopped("a command was not accepted by the USB driver");
		return 0;
	}
	if (out_bad)
		return stopped("sending a command failed");
	if (!got || !out_ok)
	{
		if (!late(t0, CMD_TMO_MS))
			return 0;
		lr_log("wl: cmd %04x: no answer (sent %u, other packets %u)\n", code, out_ok, stray);
		return stopped("no answer");
	}
	__asm__ volatile("isync" ::: "memory");
	if (!ev_done)
	{
		lr_log("wl: cmd %04x -> st %u len %u\n", code, ans_st, ans_len);
		ev_done = 1;
		if (ans_st != 1 && c_i != C_1037)	/* nothing to disconnect is no fault */
		{
			if (scans && c_i <= C_LIST && again("the chip refused a command"))
				return 0;
			return stopped("the chip refused a command");
		}
	}
	want = c_i == C_SCAN ? 1 : c_i == C_JOIN ? 2 : 0;
	if (want && !(fin & want))
	{
		if (!late(t0, want == 1 ? SCAN_TMO_MS : JOIN_TMO_MS))
			return 0;
		if (want == 2 && mode != NE_WL_DATA)
			return stopped("no join event");
		lr_log("wl: %s: no end event, going on\n", want == 1 ? "scan" : "join");
	}
	else if (want)
		lr_log("wl: %s ended by event %x/%x after %u ms\n", want == 1 ? "scan" : "join", fin_ev >> 16, fin_ev & 0xFFFF, fin_ms);
	ev_done = 0;
	sent = 0;
	if (c_i == C_LIST)
	{
		int f = list();

		lr_log_flush();
		if (cred && mode != NE_WL_SCAN ? !f : !ans_n || !W.ans[0])
			if (again(W.ans[0] ? "our network is not in the list" : "the list is empty"))
				return 0;
		if (mode == NE_WL_SCAN)
		{
			lr_log("wl: scan complete\n");
			st = S_OFF;
			return 1;
		}
		if (!cred)
			return stopped("no network name and key to join with");
		if (!f)
			return stopped("our network is not in the list");
		if (sec >= SEC_WEP)
			return stopped("our network's security is not supported (WPA or WPA2 with a password is needed)");
		if (sec != SEC_OPEN && !key_n)
			return stopped("our network needs a key and none was given");
	}
	if (c_i == C_JOIN)
	{
		log_events();
		lr_log("wl: join command finished\n");
		lr_log_flush();
		if (mode == NE_WL_DATA)
			return data_start();
		t0 = lr_tb();
		st = S_WATCH;
		return 0;
	}
	c_i++;
	return 0;
}
