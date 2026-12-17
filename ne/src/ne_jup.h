/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
/* Start-up of the slim's internal Wi-Fi chip (USB 054c:036f) under ps2_netemu; hands over to ne_wl.c. See ne_jup.c. */
#ifndef PRISM_NE_JUP_H
#define PRISM_NE_JUP_H

#include "ne.h"
#include "ne_wl.h"

#define NE_JUP_RX	2048		/* the EP5 read */
#define NE_JUP_TX	1344		/* the largest command is 1340 bytes; also lent to EP0 before any command */

/* The caller owns one: 64-aligned, zeroed, sizeof <= 3700 (checked below). It sets mode (9, 10 or 11) before
 * ne_jup_enable and reads the four counters. Everything else belongs to ne_jup.c.
 * Writers: probe / attach / detach (usbd's USB thread), the three transfer callbacks (usbd's delivery thread) and
 * ne_jup_poll (the frame pass). Flags are published after the data they guard (sync) and read before it (isync). */
typedef struct
{
	u8 rx[NE_JUP_RX] __attribute__((aligned(64)));	/* EP5 IN data */
	u8 tx[NE_JUP_TX] __attribute__((aligned(64)));	/* EP5 OUT data; before the bring-up: EP0's 32 bytes at +0, status word at +64 */
	ne_wl_dev wd;				/* what ne_wl_start gets */
	const u8 *itf, *ep5i, *ep5o, *ep6i, *ep6o;	/* descriptors inside usbd's cached blob */
	u64 t_attach, t_idle, t_wait;		/* timebase stamps */
	ne_usb_req req;			/* the EP0 request in flight */

	u32 mode;
	u32 attaches, xreg, xprobes, xaccepts;

	volatile u32 gen, ev_count;		/* run number; events 0x400 id 8 / 0x10 seen since the EP5 open */
	u32 step, idx, ev_mark, kl_last, klogs;
	u32 ans_st, ans_len, exp_id, exp_tag;	/* the answer the callback stored; the one expected (exp_tag 0 = none) */
	int dev, ep0, pin, pout;
	volatile int ep0_res, tx_res, rx_res;

	volatile u8 attached, detached, closing, ended, handed, wl_started;
	volatile u8 ep0_done, ep0_queued, tx_done, ans_have, ans_mac, rx_err;	/* ans_mac: 0 none, 1 is lv1's, 2 is not */
	u8 ep0_open, pin_open, pout_open, eplimit, phase;
} ne_jup;

typedef char ne_jup_size_ok[(sizeof(ne_jup) <= 3700) ? 1 : -1];

void ne_jup_enable(ne_jup *j);		/* j->mode 9, 10 or 11, else nothing is wanted */
int  ne_jup_wanted(void);
int  ne_jup_register_extra(void);	/* 0, or the register call's error (also in xreg); 0 and nothing done if not wanted */
void ne_jup_poll(void);			/* the frame pass: all sends, timeouts, pipe opens / closes and log lines */
u32  ne_jup_state(void);		/* step | attaches << 8 */

#endif
