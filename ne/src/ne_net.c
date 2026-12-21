/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
/* NE wired network: the PS3 gelic NIC driven through lv1, for the UDP log mirror and the virtual PS2 adapter. */
#include "lr.h"
#include "ne_net.h"
#include "ne_libc.h"

extern s64 ne_hvcall(u64 n, u64 *regs);

#define HV_REPO		91
#define HV_OPEN		170
#define HV_DMA_ALLOC	174
#define HV_DMA_FREE	175
#define HV_DMA_MAP	176
#define HV_TX_START	187
#define HV_TX_STOP	188
#define HV_RX_START	189
#define HV_RX_STOP	190
#define HV_IRQ_STATUS	191
#define HV_IRQ_MASK	193
#define HV_NET_CTRL	194
#define WLAN_IRQ_BITS	0xc0000000ULL
#define GET_MAC		1
#define GET_PORT	2
#define GET_VLAN	4
#define GET_CHANNEL	6
#define WLAN_POST	9
#define WLAN_RESULT	10
#define WLAN_EVENT	11
#define EURUS_GET_COMMON_CFG	6
#define EURUS_GET_RSSI_CFG	11
#define VLAN_TX_ETH0	2
#define VLAN_RX_ETH0	0x12

#define D_CARDOWNED	0xa0000000u
#define D_STAT_MASK	0xf0000000u
#define D_TX_IKE	0x00080000u
#define D_TX_TAIL	0x00040000u
#define D_FRAME_END	0x40000000u
#define D_NOT_IN_USE	0xb0000000u
#define D_RX_CHAIN_END	0x00000002u

typedef struct
{
	volatile u32 buf_addr, buf_size, next, cmd_status, result_size, valid_size, data_status, data_error;
} __attribute__((aligned(32))) gdesc;

typedef struct
{
	gdesc tx;
	gdesc rx[NE_RX_N];
	u8 txbuf[NE_FRAME_MAX] __attribute__((aligned(128)));
	u8 rxbuf[NE_RX_N][NE_FRAME_MAX] __attribute__((aligned(128)));
} netblk;

static netblk blk __attribute__((aligned(4096)));

ne_net_state ne_net;
int ne_net_wifiprobe __attribute__((section(".data")));
s64 ne_net_chan_r __attribute__((section(".data"))) = 1;
u64 ne_net_chan __attribute__((section(".data"))) = 0;
static volatile u64 wl_irq_status __attribute__((section(".data"), aligned(64)));
static u64 bus_base;
static u32 rx_next;
static volatile int tx_lock __attribute__((section(".data")));
static u16 ip_id __attribute__((section(".data")));

/* One lv1 call with six arguments; outputs 1 and 2 through o1 / o2. */
static s64 hv(u64 n, u64 a0, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5, u64 *o1, u64 *o2)
{
	u64 r[8];
	s64 st;

	r[0] = a0;
	r[1] = a1;
	r[2] = a2;
	r[3] = a3;
	r[4] = a4;
	r[5] = a5;
	r[6] = 0;
	r[7] = 0;
	st = ne_hvcall(n, r);
	if (o1)
		*o1 = r[1];
	if (o2)
		*o2 = r[2];
	return st;
}

static u32 bus_of(const void *p)
{
	return (u32)(bus_base + (u64)((const u8 *)p - (const u8 *)&blk));
}

/* Repository: read_repository_node(lpar 1, key1..key4) -> output 1. */
static s64 repo(u64 k1, u64 k2, u64 k3, u64 k4, u64 *val)
{
	return hv(HV_REPO, 1, k1, k2, k3, k4, 0, val, NULL);
}

#define REC_TEXT	0x931798ULL
#define REC_DATA_RO	0x9317B0ULL
#define REC_DATA_RW	0x9317C8ULL
#define MAP_ENTRY2	0x931048ULL
#define RA_DATA_RW_EA	0x800000ULL
#define RA_DATA_RW_END	0x3200000ULL

#define K_TYPE	0x7479706500000000ULL
#define K_ID	0x6964000000000000ULL
#define K_NUMDEV 0x6e756d5f64657600ULL
#define K_DEV	0x6465760000000000ULL
#define K_BUS	0x62757300ULL

/* ne49 (Bananafuzzbuddy 12-13: PS2 online over Wi-Fi): WIRELESS_RESEARCH.md sec 4 P4 + P5b, READ-ONLY, only with cfg wifiprobe=1.
 * Does the eurus command channel answer us inside netemu? The event queue is read (up to 4 pops: a leftover event says
 * GameOS used the chip), then two GET commands, each POST + RESULT polled for up to ~1 s (the completion interrupt is
 * not ours to wait on). Never GET_WPA_CFG / GET_WEP_CFG (they hold the key), no scan, no association. The RESULT buffer
 * is the last RX buffer: RX is not started yet, and lpar = ea in ra_data_rw (as the DMA block). */
static void wifi_get(u32 cmd, const char *name, u32 len)
{
	u8 *buf = blk.rxbuf[NE_RX_N - 1];
	u64 lp = ne_net.lpar + (u64)(buf - (u8 *)&blk), tag = 0, b = 0, st = 0, sz = 0, t0;
	s64 q;
	u32 n = 0;

	memset(buf, 0, 64);
	q = hv(HV_NET_CTRL, (u64)ne_net.bus, (u64)ne_net.dev, WLAN_POST, cmd, 0, 0, &tag, &b);
	lr_log("wifi cmd: post %s -> %d tag %lx v2 %lx\n", name, (int)q, (unsigned long)tag, (unsigned long)b);
	if (q)
		return;
	t0 = lr_tb();
	do
	{
		st = sz = 0;
		q = hv(HV_NET_CTRL, (u64)ne_net.bus, (u64)ne_net.dev, WLAN_RESULT, tag, lp, len, &st, &sz);
		n++;
	}
	while (q && lr_tb() - t0 < 79800000ULL);
	(void)len;
	lr_log("wifi cmd: result %s -> %d after %u polls %u us: cmd_status %lx size %lx data %02x%02x %02x%02x %02x%02x %02x%02x irq %lx\n",
	       name, (int)q, n, (u32)((lr_tb() - t0) * 10 / 798), (unsigned long)st, (unsigned long)sz, buf[0], buf[1],
	       buf[2], buf[3], buf[4], buf[5], buf[6], buf[7], (unsigned long)wl_irq_status);
	memset(buf, 0, 64);
}

static void wifi_cmd_probe(void)
{
	u64 a, b;
	s64 q, qm = 1;
	int k;

	/* ne50 (W1 12-13: every eurus call -> LV1 -16 CONDITION_NOT_SATISFIED): wifiprobe=2 first does what Linux's
	 * gelic_wl_driver_probe does "to allow wireless commands while both interfaces are down": a status indicator, then
	 * the mask with the two WLAN bits only (no RX / TX interrupt). No IRQ outlet is connected: we poll, as for wired.
	 * The mask goes back to 0 after the probe. */
	if (ne_net_wifiprobe >= 2)
	{
		wl_irq_status = 0;
		q = hv(HV_IRQ_STATUS, (u64)ne_net.bus, (u64)ne_net.dev, (u64)&wl_irq_status, 0, 0, 0, NULL, NULL);
		qm = hv(HV_IRQ_MASK, (u64)ne_net.bus, (u64)ne_net.dev, WLAN_IRQ_BITS, 0, 0, 0, NULL, NULL);
		lr_log("wifi cmd: status indicator %lx -> %d, mask %lx -> %d\n", (unsigned long)(u64)&wl_irq_status, (int)q,
		       (unsigned long)WLAN_IRQ_BITS, (int)qm);
	}
	for (k = 0; k < 4; k++)
	{
		a = b = 0;
		q = hv(HV_NET_CTRL, (u64)ne_net.bus, (u64)ne_net.dev, WLAN_EVENT, 0, 0, 0, &a, &b);
		lr_log("wifi cmd: event %d -> %d v1 %lx v2 %lx\n", k, (int)q, (unsigned long)a, (unsigned long)b);
		if (q)
			break;
	}
	wifi_get(EURUS_GET_RSSI_CFG, "rssi", 2);
	wifi_get(EURUS_GET_COMMON_CFG, "common", 8);
	if (qm == 0)
		lr_log("wifi cmd: mask back to 0 -> %d, irq %lx\n",
		       (int)hv(HV_IRQ_MASK, (u64)ne_net.bus, (u64)ne_net.dev, 0, 0, 0, 0, NULL, NULL),
		       (unsigned long)wl_irq_status);
}


/* ---- init ---- */

int ne_net_init(u32 src_ip, u16 port)
{
	u64 t8, ro8, rw8, me8;
	u64 size, v1 = 0, v2 = 0, nd, bt, bid, did, ty;
	s64 st;
	int b, d, found = 0, i;

	memset(&ne_net, 0, sizeof(ne_net));
	ne_net.ip = src_ip;
	ne_net.port = port;
	ne_net.vlan_tx = -1;

	for (b = 0; b < 10 && !found; b++)
	{
		u64 k1 = K_BUS + (u64)b;

		if (repo(k1, K_TYPE, 0, 0, &bt) || repo(k1, K_ID, 0, 0, &bid) || repo(k1, K_NUMDEV, 0, 0, &nd))
			continue;
		if (nd > 32)
			nd = 32;
		for (d = 0; d < (int)nd; d++)
		{
			u64 k2 = K_DEV + (u64)d;

			if (repo(k1, k2, K_TYPE, 0, &ty) || repo(k1, k2, K_ID, 0, &did))
				continue;
			if (ty == 3)
			{
				ne_net.bus = (int)bid;
				ne_net.dev = (int)did;
				found = 1;
				break;
			}
		}
	}
	if (!found)
	{
		lr_log("net: no gelic device in the repository\n");
		return -1;
	}

	st = hv(HV_OPEN, (u64)ne_net.bus, (u64)ne_net.dev, 0, 0, 0, 0, NULL, NULL);
	lr_log("net: gelic bus %d dev %d, open -> %lx\n", ne_net.bus, ne_net.dev, (unsigned long)st);

	t8 = *(volatile u64 *)(REC_TEXT + 8);
	ro8 = *(volatile u64 *)(REC_DATA_RO + 8);
	rw8 = *(volatile u64 *)(REC_DATA_RW + 8);
	me8 = *(volatile u64 *)(MAP_ENTRY2 + 8);
	lr_log("net: records text %lx/%x ro %lx/%x rw %lx/%x, map2 ea %lx res %x\n",
		(unsigned long)t8, *(volatile u32 *)(REC_TEXT + 16), (unsigned long)ro8, *(volatile u32 *)(REC_DATA_RO + 16),
		(unsigned long)rw8, *(volatile u32 *)(REC_DATA_RW + 16), (unsigned long)me8, *(volatile u32 *)(MAP_ENTRY2 + 36));
	lr_log("net: records +0 %lx %lx %lx, G+472 %x\n", (unsigned long)*(volatile u64 *)REC_TEXT,
		(unsigned long)*(volatile u64 *)REC_DATA_RO, (unsigned long)*(volatile u64 *)REC_DATA_RW,
		*(volatile u32 *)(0x933F80ULL + 472));
	/* ne5 console (11-30): those records sit in whole 4 KB pages that read zero BEFORE our first open_iso, beside other
	 * recycled boot pages, while G (0x933f80) and usbd's state read live: boot-only data, reused. They say nothing about
	 * the mapping. lpar = ea rests on the mapper (RPN = EA) and on netemu's own DMA wrapper 0x160fc, which hands lv1
	 * the RA it gave the mapper (lr-f7). The block only has to lie inside ra_data_rw. */
	(void)t8;
	(void)ro8;
	(void)rw8;

	size = (sizeof(blk) + 4095) & ~4095ULL;
	if ((u64)&blk < RA_DATA_RW_EA || (u64)&blk + size > RA_DATA_RW_END)
	{
		lr_log("net: block %lx is outside ra_data_rw; no DMA\n", (unsigned long)(u64)&blk);
		return -2;
	}
	ne_net.lpar = (u64)&blk;

	st = hv(HV_DMA_ALLOC, (u64)ne_net.bus, (u64)ne_net.dev, size, 12, 0, 0, &bus_base, NULL);
	if (st)
	{
		lr_log("net: dma alloc %lx\n", (unsigned long)st);
		return -3;
	}
	st = hv(HV_DMA_MAP, (u64)ne_net.bus, (u64)ne_net.dev, ne_net.lpar, bus_base, size, 0xf800000000000000ULL, NULL,
		NULL);
	if (st)
	{
		lr_log("net: dma map lpar %lx -> %lx\n", (unsigned long)ne_net.lpar, (unsigned long)st);
		hv(HV_DMA_FREE, (u64)ne_net.bus, (u64)ne_net.dev, bus_base, 0, 0, 0, NULL, NULL);
		return -4;
	}

	st = hv(HV_NET_CTRL, (u64)ne_net.bus, (u64)ne_net.dev, GET_MAC, 0, 0, 0, &v1, &v2);
	if (st)
	{
		lr_log("net: get mac %lx\n", (unsigned long)st);
		return -5;
	}
	v1 <<= 16;
	for (i = 0; i < 6; i++)
		ne_net.mac[i] = (u8)(v1 >> (56 - 8 * i));

	if (!hv(HV_NET_CTRL, (u64)ne_net.bus, (u64)ne_net.dev, GET_VLAN, VLAN_TX_ETH0, 0, 0, &v1, &v2))
		ne_net.vlan_tx = (int)v1;
	if (!hv(HV_NET_CTRL, (u64)ne_net.bus, (u64)ne_net.dev, GET_VLAN, VLAN_RX_ETH0, 0, 0, &v1, &v2))
		ne_net.vlan_rx = (int)v1;
	if (!hv(HV_NET_CTRL, (u64)ne_net.bus, (u64)ne_net.dev, GET_PORT, VLAN_TX_ETH0, 0, 0, &v1, &v2))
		ne_net.port_status = v1;

	/* ne40: the Wi-Fi probe, READ-ONLY (WIRELESS_RESEARCH.md sec 4 P0/P1/P3; Bananafuzzbuddy 12-10). The raw lv1 status and both
	 * outputs of GET_VLAN_ID for the wired and wireless TX/RX indices, then GET_CHANNEL. No eurus command is posted and
	 * nothing reaches the radio. P0: the "vlan tx -1" above is our own init value; the raw status says why. */
	{
		static const u8 idx[4] = { 0x02, 0x12, 0x03, 0x13 };
		u64 a, b;
		s64 q;
		int k;

		for (k = 0; k < 4; k++)
		{
			a = b = 0;
			q = hv(HV_NET_CTRL, (u64)ne_net.bus, (u64)ne_net.dev, GET_VLAN, idx[k], 0, 0, &a, &b);
			lr_log("wifi probe: get_vlan %02x -> %ld v1 %lx v2 %lx\n", idx[k], (long)q, (unsigned long)a,
			       (unsigned long)b);
		}
		a = b = 0;
		q = hv(HV_NET_CTRL, (u64)ne_net.bus, (u64)ne_net.dev, GET_CHANNEL, 0, 0, 0, &a, &b);
		ne_net_chan_r = q;
		ne_net_chan = a;
		lr_log("wifi probe: get_channel -> %ld v1 %lx v2 %lx (chan bitmap %lx)\n", (long)q, (unsigned long)a,
		       (unsigned long)b, (unsigned long)(a >> 48));
		if (ne_net_wifiprobe)
			wifi_cmd_probe();
	}


	memset(&blk, 0, sizeof(blk));
	ne_net.up = 1;
	lr_log("net: up: lpar %lx bus %lx mac %02x:%02x:%02x:%02x:%02x:%02x vlan tx %d rx %d port %lx\n",
	       (unsigned long)ne_net.lpar, (unsigned long)bus_base, ne_net.mac[0], ne_net.mac[1], ne_net.mac[2],
	       ne_net.mac[3], ne_net.mac[4], ne_net.mac[5], ne_net.vlan_tx, ne_net.vlan_rx,
	       (unsigned long)ne_net.port_status);
	return 0;
}

/* ---- send ---- */

int ne_net_tx(const u8 *frame, u32 len)
{
	u64 msr, t0;
	int ret = 0;
	gdesc *t = &blk.tx;

	__asm__ volatile("mfmsr %0" : "=r"(msr));
	__asm__ volatile("mtmsrd %0,1" : : "r"(msr & ~0x8000ULL) : "memory");
	while (__sync_lock_test_and_set(&tx_lock, 1))
		;

	if (!ne_net.up || len == 0 || len > NE_FRAME_MAX)
		ret = -1;
	else if ((t->cmd_status & D_STAT_MASK) == D_CARDOWNED)
	{
		ne_net.tx_busy++;
		ret = -2;
	}
	else
	{
		u32 n = len;

		memcpy(blk.txbuf, frame, len);
		if (n < 60)
		{
			memset(blk.txbuf + n, 0, 60 - n);
			n = 60;
		}
		t->buf_addr = bus_of(blk.txbuf);
		t->buf_size = n;
		t->next = 0;
		t->result_size = 0;
		t->data_status = 0;
		__asm__ volatile("sync" : : : "memory");
		t->cmd_status = D_CARDOWNED | D_TX_IKE | D_TX_TAIL;
		__asm__ volatile("sync" : : : "memory");
		if (hv(HV_TX_START, (u64)ne_net.bus, (u64)ne_net.dev, bus_of(t), 0, 0, 0, NULL, NULL))
		{
			t->cmd_status = 0;
			ne_net.tx_err++;
			ret = -3;
		}
		else
		{
			t0 = lr_tb();
			while ((t->cmd_status & D_STAT_MASK) == D_CARDOWNED && lr_tb() - t0 < 2 * LR_TB_PER_MS)
				;
			if ((t->cmd_status & D_STAT_MASK) == D_CARDOWNED)
			{
				hv(HV_TX_STOP, (u64)ne_net.bus, (u64)ne_net.dev, 0, 0, 0, 0, NULL, NULL);
				t->cmd_status = 0;
				ne_net.tx_timeout++;
				if (ne_net.tx_timeout >= 8 && ne_net.tx_ok == 0)
					ne_net.up = 0;
				ret = -4;
			}
			else
				ne_net.tx_ok++;
		}
	}

	__sync_lock_release(&tx_lock);
	__asm__ volatile("mtmsrd %0,1" : : "r"(msr) : "memory");
	return ret;
}

/* One broadcast IPv4/UDP datagram: Ethernet (+802.1Q), IPv4 (RFC 791), UDP (RFC 768, checksum 0). */
void ne_net_udp(const char *msg, int len)
{
	u8 f[NE_FRAME_MAX];
	u32 o = 0, ip0, plen, tot, sum = 0, i;
	u16 id;

	if (!ne_net.up || len <= 0)
		return;
	memset(f, 0xff, 6);
	memcpy(f + 6, ne_net.mac, 6);
	o = 12;
	if (ne_net.vlan_tx >= 0)
	{
		f[o++] = 0x81;
		f[o++] = 0x00;
		f[o++] = (u8)(ne_net.vlan_tx >> 8);
		f[o++] = (u8)ne_net.vlan_tx;
	}
	f[o++] = 0x08;
	f[o++] = 0x00;
	ip0 = o;
	plen = (u32)len;
	if (o + 28 + plen > NE_FRAME_MAX)
		plen = NE_FRAME_MAX - o - 28;
	tot = 28 + plen;
	id = ip_id++;
	f[o + 0] = 0x45;
	f[o + 1] = 0;
	f[o + 2] = (u8)(tot >> 8);
	f[o + 3] = (u8)tot;
	f[o + 4] = (u8)(id >> 8);
	f[o + 5] = (u8)id;
	f[o + 6] = f[o + 7] = 0;
	f[o + 8] = 16;
	f[o + 9] = 17;
	f[o + 10] = f[o + 11] = 0;
	f[o + 12] = (u8)(ne_net.ip >> 24);
	f[o + 13] = (u8)(ne_net.ip >> 16);
	f[o + 14] = (u8)(ne_net.ip >> 8);
	f[o + 15] = (u8)ne_net.ip;
	f[o + 16] = f[o + 17] = f[o + 18] = f[o + 19] = 0xff;
	for (i = 0; i < 20; i += 2)
		sum += ((u32)f[ip0 + i] << 8) | f[ip0 + i + 1];
	while (sum >> 16)
		sum = (sum & 0xffff) + (sum >> 16);
	sum = ~sum & 0xffff;
	f[o + 10] = (u8)(sum >> 8);
	f[o + 11] = (u8)sum;
	o += 20;
	f[o + 0] = (u8)(ne_net.port >> 8);
	f[o + 1] = (u8)ne_net.port;
	f[o + 2] = f[o + 0];
	f[o + 3] = f[o + 1];
	f[o + 4] = (u8)((8 + plen) >> 8);
	f[o + 5] = (u8)(8 + plen);
	f[o + 6] = f[o + 7] = 0;
	o += 8;
	memcpy(f + o, msg, plen);
	ne_net_tx(f, o + plen);
}

/* ---- RX (for the virtual network adapter; off unless asked) ---- */

int ne_net_rx_start(void)
{
	int i;

	if (!ne_net.up)
		return -1;
	for (i = 0; i < NE_RX_N; i++)
	{
		blk.rx[i].buf_addr = bus_of(blk.rxbuf[i]);
		blk.rx[i].buf_size = NE_FRAME_MAX;
		/* 12-01 console (ne14): a circular hardware ring let the DMAC run onto an unread descriptor and stop for
		 * good (gelic rx froze at 200 frames in MGO). Linux keeps the chain TERMINATED at its newest descriptor and
		 * restarts the DMAC when it reports the chain end (gelic_card_decode_one_descr). */
		blk.rx[i].next = i + 1 < NE_RX_N ? bus_of(&blk.rx[i + 1]) : 0;
		blk.rx[i].result_size = blk.rx[i].valid_size = blk.rx[i].data_status = blk.rx[i].data_error = 0;
		blk.rx[i].cmd_status = D_CARDOWNED;
	}
	__asm__ volatile("sync" : : : "memory");
	rx_next = 0;
	if (hv(HV_RX_START, (u64)ne_net.bus, (u64)ne_net.dev, bus_of(&blk.rx[0]), 0, 0, 0, NULL, NULL))
		return -2;
	ne_net.rx_on = 1;
	return 0;
}

int ne_net_rx_pending(void)
{
	return ne_net.rx_on && (blk.rx[rx_next].cmd_status & D_STAT_MASK) != D_CARDOWNED;
}

/* The next received frame, copied out (VLAN tag left in, as gelic delivers it). 0 = none. */
int ne_net_rx_poll(u8 *out, u32 max)
{
	gdesc *d = &blk.rx[rx_next];
	u32 st = d->cmd_status & D_STAT_MASK, n;

	if (!ne_net.rx_on || st == D_CARDOWNED)
		return 0;
	__asm__ volatile("isync" : : : "memory");
	n = d->valid_size;
	/* the card puts 2 bytes in front of every frame (Linux ps3_gelic_net.c: skb_pull(skb, 2)); 12-01 console */
	if (st != D_FRAME_END || n < 2 + 14 || n > NE_FRAME_MAX || n - 2 > max)
	{
		ne_net.rx_err++;
		n = 0;
	}
	else
	{
		n -= 2;
		memcpy(out, blk.rxbuf[rx_next] + 2, n);
	}
	{
		int ended = (d->cmd_status & D_RX_CHAIN_END) || st == D_NOT_IN_USE;
		u32 k = rx_next;

		d->valid_size = d->data_status = d->data_error = d->result_size = 0;
		d->next = 0;					/* this descriptor is the new end of the chain */
		__asm__ volatile("sync" : : : "memory");
		d->cmd_status = D_CARDOWNED;
		__asm__ volatile("sync" : : : "memory");
		blk.rx[(k + NE_RX_N - 1) % NE_RX_N].next = bus_of(d);	/* ... linked behind the previous end */
		__asm__ volatile("sync" : : : "memory");
		rx_next = (k + 1) % NE_RX_N;
		if (ended)
		{
			hv(HV_RX_START, (u64)ne_net.bus, (u64)ne_net.dev, bus_of(&blk.rx[rx_next]), 0, 0, 0, NULL, NULL);
			ne_net.rx_restarts++;
		}
	}
	ne_net.rx_frames += n ? 1 : 0;
	return (int)n;
}
