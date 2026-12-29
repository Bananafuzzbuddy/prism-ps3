/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
/* ne_lat (ne78lat): writes down when things happen in netemu, to find the input delay. Test build only. See ne_lat.c */
#ifndef PRISM_NE_LAT_H
#define PRISM_NE_LAT_H

#include "ne.h"

/* All state, in the gap between netemu's _end and NE_DATA_BASE: 0 after every boot, nobody else uses it */
typedef struct
{
	u32 want;		/* cfg lat=: 1 record, 2 record and slide the frame from part 4 on, 3 record, and from part 4 on with the fix (ne_fix.c); anything else = off */
	u32 taken;		/* ne_shared belongs to a network game */
	u32 phase;		/* LAT_*, 0 = nothing to do */
	u32 busy;		/* one thread at a time */
	u64 t;			/* when the next step is due */
	u32 part, parts;
	u32 piece;		/* pieces of this part still to write */
	u32 ms;			/* time spent writing this part */
	u32 slide;		/* ticks added to every frame now, by us */
	u32 own;		/* the game's own settings use that already */
} ne_lat;
#define NE_LAT			((volatile ne_lat *)0x3175800ULL)
_Static_assert(0x3175800ULL + sizeof(ne_lat) <= NE_DATA_BASE, "ne_lat must end before our data");

#define NE_LAT_LOG_BEGIN	14
#define NE_LAT_LOG_END		15

void ne_lat_setup(void);		/* the game's settings are ours: look at the file, start the clock */
void ne_lat_pass(u64 lr);		/* from h_usleep: works only at NE_USBH_SITE_A / _B, netemu's USB thread */
void ne_lat_mark(u32 kind);		/* an event of our own */

#endif
