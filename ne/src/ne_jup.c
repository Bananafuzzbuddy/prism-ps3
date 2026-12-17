/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
/* Start-up of the PS3 slim's internal Wi-Fi chip (054c:036f) inside ps2_netemu: claim its Wi-Fi interface, wait for
 * netemu's Bluetooth driver (kgbt) to go quiet, the two EP0 requests, the EP5 pipes, then 14 commands one at a time.
 * Afterwards ne_wl.c runs the chip. Sources: only the notes in lr/wifi_cleanwrite/notes (see PROVENANCE.md).
 * Threads: probe / attach / detach (usbd's USB thread) and the callbacks (usbd's delivery thread) never log, wait or
 * send; ne_jup_poll (the frame pass) does every send, timeout, pipe open / close and log line. */
#include "ne.h"
#include "ne_libc.h"
#include "ne_api.h"
#include "lr.h"
#include "ne_usb.h"
#include "ne_net.h"
#include "ne_wl.h"
#include "ne_jup.h"

#define SYNC()		__asm__ volatile("sync" ::: "memory")
#define ISYNC()		__asm__ volatile("isync" ::: "memory")
#define DATA		__attribute__((section(".data")))

#define KGBT_STATE	0x2445a20ULL	/* netemu's Bluetooth driver's state word; 4 = idle */
#define EP_LIMIT	64
#define NCMD		14
#define HDR		0x24		/* 3 + 21 + 12: the framing in front of a command's payload */

/* steps (ne_jup_state) */
#define ST_IDLE		0
#define ST_KGBT		1
#define ST_AUTH		2
#define ST_STATUS	3
#define ST_EP5		4
#define ST_UP		0x10		/* + the command index */
#define ST_WL		0x20
#define ST_END		0x30

/* lv2's commands, in the order it sends them (payload note sec. 2) and their payload sizes */
static const u16 cmd_code[NCMD] = { 0x114F, 0x1171, 0x116F, 0x115B, 0x1161, 0x110D, 0x1031,
				    0x1041, 0x0029, 0x110B, 0x1109, 0x0207, 0x0203, 0x105F };
static const u16 cmd_plen[NCMD] = { 0x518, 0, 4, 0x5E, 0x20, 0x80, 2, 6, 2, 0xC, 0x16, 4, 4, 0xA };
static const u8 k1109[22] = { 1, 0, 0, 0, 0x15, 0x27, 0x12, 0, 6, 0, 0, 0, 9, 0, 1, 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
/* The 32 bytes the chip wants first are Sony's, so they are NOT here. They are in every stock 4.93 ps2_netemu
 * (ELF sha1 e92af025, file offset 0x88a1b0, EA 0x94a1b0; sha256 of the 32 bytes 3402f029363697c4d1a4d0566043289fafb3ca0886d814d17a8551e1135ecf13).
 * tools/ne_patch.py pack fills them in from your own copy; the .nepatch only says where to copy them from. */
static const u8 auth_key[32] = { 0 };
static const char jup_name[] = "prismwl";

static ne_jup *g DATA = 0;
static ne_ldd_ops ops DATA = { 0, 0, 0, 0 };

static u32 le16(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); }
static u32 le32(const u8 *p) { return le16(p) | (le16(p + 2) << 16); }
static void put16(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }
static u32 ms_since(u64 t) { return (u32)((lr_tb() - t) / LR_TB_PER_MS); }

/* ------------------------------------------------------------------ usbd's threads: store only */

/* The interface's own endpoints are the ones between its descriptor and the next interface descriptor; EP6 may be anywhere. */
static void scan_eps(ne_jup *j, int dev)
{
	const u8 *n, *e = 0, *end = 0;
	u32 cnt = 0, i, a, t;

	n = ne_usbd_scan(dev, 0, USB_DT_INTERFACE);
	for (i = 0; n && i < EP_LIMIT; i++)
	{
		if (n > j->itf)
		{
			end = n;
			break;
		}
		n = ne_usbd_scan(dev, n, USB_DT_INTERFACE);
	}
	while (cnt < EP_LIMIT)
	{
		e = ne_usbd_scan(dev, e, USB_DT_ENDPOINT);
		if (!e)
			break;
		cnt++;
		if (e[0] < 7)
			continue;
		a = e[2];
		t = e[3] & 3;
		if (t == 3 && e > j->itf && (!end || e < end))
		{
			if (a == 0x85 && !j->ep5i)
				j->ep5i = e;
			if (a == 0x05 && !j->ep5o)
				j->ep5o = e;
		}
		if (t == 2)
		{
			if (a == 0x86 && !j->ep6i)
				j->ep6i = e;
			if (a == 0x06 && !j->ep6o)
				j->ep6o = e;
		}
	}
	if (cnt == EP_LIMIT && e && ne_usbd_scan(dev, e, USB_DT_ENDPOINT))
		j->eplimit = 1;
	j->wd.eps = cnt;
}

static int jup_probe(int dev, u64 *out)
{
	ne_jup *j = g;
	const u8 *d, *it;
	u32 i;

	if (!j)
		return -1;
	j->xprobes++;
	if (j->attached)			/* one run per game session: refused once we have ATTACHED (a repeated or failed claim must not lose the chip) */
		return -1;
	d = ne_usbd_scan(dev, 0, USB_DT_DEVICE);
	if (!d || d[0] < 18 || le16(d + 8) != 0x054c || le16(d + 10) != 0x036f)
		return -1;
	it = ne_usbd_scan(dev, 0, USB_DT_INTERFACE);
	for (i = 0; it && i < EP_LIMIT; i++)
	{
		if (it[0] >= 9 && it[3] == 0 && it[5] == 0xff && it[6] == 2 && it[7] == 1)
		{
			j->itf = it;
			*out = (u64)(uintptr_t)it;
			j->xaccepts++;
			return 0;
		}
		it = ne_usbd_scan(dev, it, USB_DT_INTERFACE);
	}
	return -1;
}

static int jup_attach(int dev)
{
	ne_jup *j = g;

	if (!j || !j->itf || j->attached)
		return -1;
	j->dev = dev;
	scan_eps(j, dev);
	j->gen = j->gen + 1;
	j->attaches++;
	SYNC();
	j->attached = 1;
	return 0;
}

static int jup_detach(int dev)
{
	ne_jup *j = g;

	if (j && j->attached && dev == j->dev)
	{
		SYNC();
		j->detached = 1;
	}
	return 0;
}

/* ------------------------------------------------------------------ usbd's delivery thread: store, resubmit, hand over */

static void ep0_cb(int result, int count, void *arg)
{
	ne_jup *j = g;

	(void)count;
	if (!j || (u32)(uintptr_t)arg != j->gen)
		return;
	j->ep0_res = result;
	SYNC();
	j->ep0_done = 1;
}

static void tx_cb(int result, int count, void *arg)
{
	ne_jup *j = g;

	(void)count;
	if (!j || (u32)(uintptr_t)arg != j->gen)
		return;
	j->tx_res = result;
	SYNC();
	j->tx_done = 1;
}

/* An answer during the bring-up: keep it only if it is the one expected (id = command + 1, both tags = the ones sent). */
static void answer_bringup(ne_jup *j, const u8 *p, u32 n)
{
	u32 len;

	if (!j->exp_tag || j->ans_have || n < 0x20)
		return;
	ISYNC();
	if (le16(p + 0x18) != j->exp_id || le16(p + 0x1A) != j->exp_tag || le16(p + 8) != j->exp_tag)
		return;
	len = le16(p + 0x1E);
	j->ans_st = le16(p + 0x1C);
	j->ans_len = len;
	/* the 6 MAC bytes count only with status 1 and only if they really were received (the length field is not trusted) */
	j->ans_mac = 0;
	if (le16(p + 0x18) == 0x1150 && j->ans_st == 1 && n >= 0x34)
		j->ans_mac = (memcmp(p + 0x2E, ne_net.mac, 6) == 0) ? 1 : 2;
	SYNC();
	j->ans_have = 1;
}

static void events(ne_jup *j, const u8 *p, u32 n)
{
	u32 i, off, nrec = p[3];
	const u8 *rec;

	for (i = 0; i < nrec; i++)
	{
		off = 4 + 64 * i;
		if (off + 64 > n)		/* whole records inside the received bytes only */
			break;
		rec = p + off;
		if (le32(rec + 0xC) > 0x2C)	/* length + 0x14 > 0x40: dropped */
			continue;
		if (le32(rec) == 0x400 && (le32(rec + 4) == 8 || le32(rec + 4) == 0x10))
			j->ev_count = j->ev_count + 1;
		if (j->handed)
			ne_wl_event(rec);
	}
}

static void rx_cb(int result, int count, void *arg)
{
	ne_jup *j = g;
	int r;

	if (!j || (u32)(uintptr_t)arg != j->gen || j->closing)
		return;
	if (result != 0)
	{
		j->rx_res = result;
		SYNC();
		j->rx_err = 1;
		return;
	}
	if (count >= 4 && count <= NE_JUP_RX)
	{
		if (j->rx[2] == 6)
		{
			if (j->handed)
				ne_wl_answer(j->rx, (u32)count);
			else
				answer_bringup(j, j->rx, (u32)count);
		}
		else if (j->rx[2] == 8)
			events(j, j->rx, (u32)count);
	}
	if (j->closing)
		return;
	r = ne_usbd_intr(j->pin, j->rx, NE_JUP_RX, rx_cb, arg);
	if (r != 0)
	{
		j->rx_res = r;
		SYNC();
		j->rx_err = 2;
	}
}

/* ------------------------------------------------------------------ the frame pass */

/* The end, once, whatever the reason: ne_wl first, then our pipes (never after a detach). */
static void end_run(ne_jup *j)
{
	int gone = j->detached;
	u32 n = 0;

	if (j->ended)
		return;
	j->closing = 1;
	j->ended = 1;
	j->step = ST_END;
	SYNC();
	if (j->wl_started)
		ne_wl_stop(gone ? 1 : 0);
	if (gone)
	{
		if (j->pin_open || j->pout_open || j->ep0_open)
			lr_log("jup: pipes left open (the device detached)\n");
	}
	else
	{
		if (j->pout_open)
		{
			ne_usbd_close_pipe(j->pout);
			j->pout_open = 0;
			n++;
		}
		if (j->pin_open)
		{
			ne_usbd_close_pipe(j->pin);
			j->pin_open = 0;
			n++;
		}
		if (j->ep0_open && !j->ep0_queued)	/* a queued request keeps the pipe: closing the last reference removes EP0 */
		{
			ne_usbd_close_pipe(j->ep0);
			j->ep0_open = 0;
			n++;
		}
		if (n)
			lr_log("jup: pipes closed\n");
	}
	lr_log("jup: done\n");
	lr_log_flush();				/* the last lines must reach the file */
}

static void stop(ne_jup *j, const char *why, int code, int has_code)
{
	if (j->ended)
		return;
	if (has_code)
		lr_log("jup: stopped: %s (%d)\n", why, code);
	else
		lr_log("jup: stopped: %s\n", why);
	end_run(j);
}

/* Reads kgbt, logs a change (at most 12 lines), tracks how long it has read 4 without a break. */
static u32 kgbt_watch(ne_jup *j)
{
	u32 k = *(volatile u32 *)(uintptr_t)KGBT_STATE;

	if (k != j->kl_last)
	{
		j->kl_last = k;
		if (j->klogs < 12)
		{
			j->klogs++;
			lr_log("jup: kgbt %u at +%u ms\n", k, ms_since(j->t_attach));
		}
	}
	if (k == 4)
	{
		if (!j->t_idle)
			j->t_idle = lr_tb();
	}
	else
		j->t_idle = 0;
	return k;
}

/* The reasons not to touch the chip at all: no MAC, or a region byte lv2 treats in ways nobody read. */
static const char *gate_reason(void);

/* Tries to send an EP0 request; called every poll until it is sent. which 0: the auth (kgbt idle for need_ms
 * unbroken), 1: the status read. Waits (0) while kgbt is not idle long enough, or left idle after the flush; stops
 * (-1) at 120 s after the attach, or on a pipe count that is not 0 or unreadable. 1 = sent (exactly once: the
 * caller leaves the waiting step when it gets 1). */
static int ep0_try(ne_jup *j, int which, u32 need_ms)
{
	u64 obj;
	u32 type, count;
	int r;
	void *buf;
	const char *why;

	if (j->ep0_queued)
		return 0;
	kgbt_watch(j);
	if (ms_since(j->t_attach) >= 120000)
	{
		stop(j, "an EP0 request could not be sent within 120 s of the attach", which, 1);
		return -1;
	}
	if (!j->t_idle || ms_since(j->t_idle) < need_ms)
		return 0;
	if (!j->ep0_open)
	{
		why = gate_reason();
		if (why)
		{
			stop(j, why, 0, 0);
			return -1;
		}
		j->ep0 = ne_usbd_open_pipe(j->dev, 0);
		if (j->ep0 < 0)
		{
			stop(j, "the EP0 pipe did not open", j->ep0, 1);
			return -1;
		}
		j->ep0_open = 1;
	}
	r = ne_usb_pipe_depth(j->ep0, &obj, &type, &count);
	if (r != 0)
	{
		stop(j, "the EP0 pipe could not be read", r, 1);
		return -1;
	}
	if (count != 0)
	{
		stop(j, "the EP0 pipe is not empty", (int)count, 1);
		return -1;
	}
	lr_log_flush();				/* a hang must leave a log */
	if (kgbt_watch(j) != 4)			/* the flush takes time: kgbt left idle, back to waiting */
		return 0;
	if (which == 0)
	{
		j->req.bmRequestType = 0x40;
		j->req.bRequest = 1;
		j->req.wValue = 9;
		j->req.wIndex = 0;
		j->req.wLength = 0x20;
		memcpy(j->tx, auth_key, 32);
		buf = j->tx;
	}
	else
	{
		j->req.bmRequestType = 0xC0;
		j->req.bRequest = 0;
		j->req.wValue = 2;
		j->req.wIndex = 0;
		j->req.wLength = 2;
		j->tx[64] = 0;
		j->tx[65] = 0;
		buf = j->tx + 64;
	}
	j->ep0_done = 0;
	j->ep0_queued = 1;
	SYNC();
	r = ne_usbd_ctrl(j->ep0, &j->req, buf, ep0_cb, (void *)(uintptr_t)j->gen);
	if (r != 0)
	{
		j->ep0_queued = 0;
		if (which == 0)
			lr_log("jup: auth -> %d\n", r);
		stop(j, "usbd refused the EP0 request", r, 1);
		return -1;
	}
	j->t_wait = lr_tb();
	if (which == 0)
		lr_log("jup: auth sent\n");
	return 1;
}

static const char *gate_reason(void)
{
	u32 i, any = 0, k;

	for (i = 0; i < 6; i++)
		any |= ne_net.mac[i];
	if (!any)
		return "the MAC is all zero";
	if (ne_net_chan_r == 0)
	{
		k = (u32)((ne_net_chan >> 40) & 0xff);
		if (k == 1 || k == 2)
			return "region byte 1 or 2 (not handled)";
	}
	return 0;
}

/* Frames command i in j->tx; returns the bytes to send. */
static u32 build(ne_jup *j, u32 i)
{
	u8 *b = j->tx, *p = b + HDR;
	u32 plen = cmd_plen[i], tag = i + 1, bitmap = 0x07FF;
	const u8 *mac = ne_net.mac;

	if (ne_net_chan_r == 0)
		bitmap = (u32)((ne_net_chan >> 48) & 0xffff);
	memset(b, 0, HDR + plen);
	b[0] = 1;
	b[1] = 1;
	b[2] = 6;
	b[3] = 0;
	put16(b + 4, 1);
	put16(b + 8, tag);			/* the packet tag */
	put16(b + 0x18, cmd_code[i]);
	put16(b + 0x1A, tag);			/* the command's own tag */
	put16(b + 0x1C, 0x000A);
	put16(b + 0x1E, plen);
	switch (i)
	{
	case 2:  p[0] = 1; break;
	case 3:  p[0] = 1; memcpy(p + 4, mac, 6); break;
	case 4:  p[0x1F] = 0x20; break;					/* 00 00 00 20, not swapped */
	case 5:  memset(p + 0x0C, 0xff, 24); memset(p + 0x28, 0xff, 4); break;
	case 7:  memcpy(p, mac, 6); break;
	case 8:  p[0] = 2; p[1] = 2; break;				/* region k is not 1 or 2 here */
	case 9:  p[0] = 1; p[10] = 0x20; break;				/* 1, 0, 0x00200000 little-endian */
	case 10: memcpy(p, k1109, 22); break;
	case 11: p[0] = 1; break;
	case 12: p[0] = 4; break;
	case 13: put16(p, bitmap); memcpy(p + 2, mac, 6); p[8] = 2; p[9] = 2; break;
	default: break;
	}
	return HDR + plen;
}

/* 0 = sent, else stopped. */
static int send_cmd(ne_jup *j, u32 i)
{
	u32 total = build(j, i), mps = le16(j->ep5o + 4) & 0x7ff;
	int r;

	if (mps && total % mps == 0)		/* would need a zero-length packet after it */
	{
		stop(j, "a command is a multiple of the packet size", (int)i + 1, 1);
		return -1;
	}
	j->exp_id = cmd_code[i] + 1u;
	j->ans_have = 0;
	j->tx_done = 0;
	if (i == 1)
		j->ev_mark = j->ev_count;	/* the event for 0x116F must come after this send */
	SYNC();
	j->exp_tag = i + 1;
	SYNC();
	r = ne_usbd_intr(j->pout, j->tx, (int)total, tx_cb, (void *)(uintptr_t)j->gen);
	if (r != 0)
	{
		j->exp_tag = 0;
		stop(j, "usbd refused a command", r, 1);
		return -1;
	}
	j->t_wait = lr_tb();
	return 0;
}

static void handover(ne_jup *j)
{
	lr_log("jup: bring-up complete\n");
	lr_log_flush();
	j->wd.dev = j->dev;
	j->wd.pout = j->pout;
	j->wd.ein = j->ep6i;			/* whichever was found; ne_wl logs the missing one */
	j->wd.eout = j->ep6o;
	ne_wl_start(j->mode, &j->wd);
	j->wl_started = 1;
	SYNC();
	j->handed = 1;
	j->step = ST_WL;
}

/* One poll's worth of the 14 commands. */
static void bringup(ne_jup *j)
{
	u32 i = j->idx;

	if (j->phase == 0)
	{
		if (i == 0 && j->ev_count < 1)
		{
			if (ms_since(j->t_wait) >= 5000)
				stop(j, "no event after the EP5 open", 0, 0);
			return;
		}
		if (i == 2 && j->ev_count == j->ev_mark)
		{
			if (ms_since(j->t_wait) >= 5000)
				stop(j, "no event after cmd 1171", 0, 0);
			return;
		}
		if (send_cmd(j, i) == 0)
			j->phase = 1;
		return;
	}
	if (j->tx_done && j->tx_res != 0)
	{
		stop(j, "a command's send failed", j->tx_res, 1);
		return;
	}
	if (j->tx_done && j->ans_have)
	{
		ISYNC();
		j->exp_tag = 0;
		lr_log("jup: up %u/14 cmd %04x -> st %u len %u\n", i + 1, (u32)cmd_code[i], j->ans_st, j->ans_len);
		if (i == 0 && j->ans_mac == 1)
			lr_log("jup: the chip's MAC is lv1's\n");
		else if (i == 0 && j->ans_mac == 2)
			lr_log("jup: the chip's MAC is NOT lv1's\n");
		if (j->ans_st != 1 && cmd_code[i] != 0x114F)
		{
			stop(j, "an answer's status is not 1", (int)j->ans_st, 1);
			return;
		}
		j->idx = i + 1;
		j->phase = 0;
		j->t_wait = lr_tb();
		if (j->idx == NCMD)
			handover(j);
		return;
	}
	if (ms_since(j->t_wait) >= 2000)
		stop(j, j->tx_done ? "no answer in 2 s" : "a command's send did not complete in 2 s", 0, 0);
}

void ne_jup_poll(void)
{
	ne_jup *j = g;
	u32 w;
	int r;

	if (!j || j->step == ST_END)
		return;
	if (j->step == ST_IDLE)
	{
		if (!j->attached)
			return;
		ISYNC();
		lr_log("jup: attach dev %x\n", (u32)j->dev);
		if (j->eplimit)
			lr_log("jup: the endpoint search stopped at its limit\n");
		j->t_attach = lr_tb();
		j->kl_last = 0xffffffffu;
		j->step = ST_KGBT;
		if (!j->ep5i || !j->ep5o)
		{
			stop(j, "EP5 not found", 0, 0);
			return;
		}
	}
	if (j->detached)
	{
		ISYNC();
		stop(j, "the device detached", 0, 0);
		return;
	}
	if (j->step >= ST_UP && j->rx_err)
	{
		ISYNC();
		stop(j, j->rx_err == 2 ? "the EP5 read could not be posted again" : "an EP5 read failed", j->rx_res, 1);
		return;
	}

	if (j->step == ST_KGBT)
	{
		r = ep0_try(j, 0, 5000);		/* waits for 5 s of unbroken idle */
		if (r <= 0)
			return;
		j->step = ST_AUTH;
	}
	if (j->step == ST_AUTH)
	{
		kgbt_watch(j);				/* sampled on every poll while the request is out */
		if (j->ep0_done)
		{
			ISYNC();
			j->ep0_queued = 0;
			r = j->ep0_res;
			lr_log("jup: auth -> %d\n", r);
			if (r != 0)
			{
				stop(j, "the auth request failed", r, 1);
				return;
			}
			/* the status read waits 1 s of idle counted from now or from kgbt's next idle, whichever is later */
			j->t_idle = (kgbt_watch(j) == 4) ? lr_tb() : 0;
			j->step = ST_STATUS;
			j->phase = 0;
		}
		else if (ms_since(j->t_wait) >= 1000)
		{
			stop(j, "the auth request timed out (EP0 left open)", 0, 0);
			return;
		}
	}
	if (j->step == ST_STATUS && j->phase == 0)
	{
		r = ep0_try(j, 1, 1000);
		if (r <= 0)
			return;
		j->phase = 1;
		return;
	}
	if (j->step == ST_STATUS)
	{
		kgbt_watch(j);
		if (j->ep0_done)
		{
			ISYNC();
			j->ep0_queued = 0;
			r = j->ep0_res;
			if (r != 0)
			{
				stop(j, "the status read failed", r, 1);
				return;
			}
			w = le16(j->tx + 64);
			lr_log("jup: status word %04x\n", w);		/* logged, not judged */
			r = ne_usbd_close_pipe(j->ep0);			/* nothing of ours is queued on it */
			j->ep0_open = 0;
			if (r != 0)
			{
				stop(j, "the EP0 pipe did not close", r, 1);
				return;
			}
			j->step = ST_EP5;
		}
		else if (ms_since(j->t_wait) >= 1000)
		{
			stop(j, "the status read timed out (EP0 left open)", 0, 0);
			return;
		}
	}
	if (j->step == ST_EP5)
	{
		j->pin = ne_usbd_open_pipe(j->dev, j->ep5i);
		if (j->pin < 0)
		{
			stop(j, "EP5 IN did not open", j->pin, 1);
			return;
		}
		j->pin_open = 1;
		j->pout = ne_usbd_open_pipe(j->dev, j->ep5o);
		if (j->pout < 0)
		{
			stop(j, "EP5 OUT did not open", j->pout, 1);
			return;
		}
		j->pout_open = 1;
		SYNC();
		r = ne_usbd_intr(j->pin, j->rx, NE_JUP_RX, rx_cb, (void *)(uintptr_t)j->gen);
		if (r != 0)
		{
			stop(j, "the first EP5 read was refused", r, 1);
			return;
		}
		j->step = ST_UP;
		j->idx = 0;
		j->phase = 0;
		j->t_wait = lr_tb();
		return;
	}
	if (j->step == ST_UP)
	{
		bringup(j);
		return;
	}
	if (j->step == ST_WL)
	{
		r = ne_wl_poll();
		if (r == 1)
			end_run(j);			/* a normal end: no "stopped" line */
		else if (r < 0)
			stop(j, "the Wi-Fi layer failed", r, 1);
	}
}

/* ------------------------------------------------------------------ the caller's side */

void ne_jup_enable(ne_jup *j)
{
	if (j && j->mode >= NE_WL_SCAN && j->mode <= NE_WL_DATA)
		g = j;
}

int ne_jup_wanted(void)
{
	return g != 0;
}

int ne_jup_register_extra(void)
{
	int r;

	if (!g)
		return 0;
	ops.name = (u64)(uintptr_t)jup_name;
	ops.probe = (u64)(uintptr_t)jup_probe;		/* function pointers are descriptors already */
	ops.attach = (u64)(uintptr_t)jup_attach;
	ops.detach = (u64)(uintptr_t)jup_detach;
	r = ne_usbd_register_extra(&ops);
	g->xreg = (u32)r;
	return r;
}

u32 ne_jup_state(void)
{
	ne_jup *j = g;
	u32 s;

	if (!j)
		return 0;
	s = j->step;
	if (s == ST_UP)
		s += j->idx;
	return (s & 0xff) | (j->attaches << 8);
}
