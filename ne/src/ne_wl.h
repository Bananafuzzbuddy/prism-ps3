/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
/* W7: Wi-Fi scan, join and data on the slim's internal chip, after the bring-up (ne_jup.c). See ne_wl.c. */
#ifndef PRISM_NE_WL_H
#define PRISM_NE_WL_H
#include "ne.h"

#define NE_WL_SCAN	9	/* cfg jup=9: list the networks, then stop */
#define NE_WL_JOIN	10	/* jup=10: + join the one in the credentials, watch the events 10 s, stop */
#define NE_WL_DATA	11	/* jup=11: + carry the PS2 adapter's frames on EP6 until the game ends */

typedef struct
{
	int dev, pout;			/* the device, the EP5 OUT pipe (open) */
	const u8 *ein, *eout;		/* EP6's endpoint descriptors (0 = not found) */
	u32 eps;			/* how many endpoints the search looked at */
} ne_wl_dev;

/* the 33-byte name, 64-byte key and their lengths; never logged */
void ne_wl_cred(const u8 *ssid, u32 ssid_n, const u8 *key, u32 key_n, const char *from);
int  ne_wl_cred_ok(void);
void ne_wl_boot_block(const u8 *blk, u32 n);	/* the start file's first bytes (XMB settings) */
void ne_wl_cred_file(char *text);		/* ssid= / key= lines */
void ne_wl_cred_read(void);			/* both of them from the HDD */

void ne_wl_start(u32 mode, const ne_wl_dev *d);
int  ne_wl_poll(void);				/* 0 running, 1 done, < 0 failed (logged) */
void ne_wl_answer(const u8 *pkt, u32 n);	/* a type-6 packet (usbd's delivery thread: stores only) */
void ne_wl_event(const u8 *rec);		/* one 64-byte event record (same) */
void ne_wl_stop(int gone);			/* closes EP6 unless the device is gone; nothing is taken after it */
int  ne_wl_up(void);				/* 1 = the PS2 adapter's frames go over Wi-Fi */

#endif
