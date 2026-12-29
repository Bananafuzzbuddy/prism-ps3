/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
/* ne_fix (ne81fix): less delay between controller and picture. See ne_fix.c */
#ifndef PRISM_NE_FIX_H
#define PRISM_NE_FIX_H

#include "ne.h"

#define NE_FIX_PADS	1
#define NE_FIX_PICTURE	2

/* All state, in the gap between netemu's _end and NE_DATA_BASE, behind ne_lat's: 0 after every boot, nobody else uses it */
typedef struct
{
	u32 want;		/* cfg fix=: 1 controllers, 2 picture, 3 both */
	u32 on;			/* what is on now; the hooks look here */
	/* the hooks' notes, in ticks of the time base. A count goes up before its times are written and again after: odd = not whole */
	u64 given;		/* when the picture was started that went to the graphics chip last */
	u64 tv;			/* the TV's last refresh */
	u64 done;		/* when the chip had finished a picture, */
	u64 begun;		/* ... and when that picture was started */
	u32 ntv, ndone;		/* their counts, two for each */
	u64 behind;		/* the time base minus netemu's own clock, on which it plans its frames, at the last frame's start; 0 = no frame seen yet */
	/* the rest is ne_fix_pass's own. From here on all moments are on netemu's own clock */
	u32 busy;
	u32 lost;		/* somebody else uses netemu's setting: hands off for good */
	int mode, ticks;	/* what we left in the setting */
	u64 len, taken;		/* netemu's video mode now: length of a frame, and when its picture is taken */
	u64 next;		/* the planned start seen last */
	u64 at;			/* TV: its last refresh, */
	u64 ref;		/* the one the present 32 began with, */
	u32 ref_n, ntv_seen;
	u32 period;		/* ... and the time from one to the next; 0 = not known, or too far from len */
	u32 bad;		/* measurements in a row that were too far from len */
	u32 ndone_seen;
	u32 count, top, top2;	/* pictures: the present 64, their longest and second longest way */
	u32 nblock, block[4];	/* the second longest of the last four times 64 */
	u32 said, lines;	/* the log knows about this video mode: 1 lined up, 2 also how long the pictures really wait; modes logged */
	u32 nwait, waits, wait_lo, wait_hi;	/* ... from the end of a picture to the refresh that shows it: how many, their sum, shortest, longest */
} ne_fix;
#define NE_FIX_AT		0x3175880
#define NE_FIX			((volatile ne_fix *)0x3175880ULL)
_Static_assert(0x3175880ULL + sizeof(ne_fix) <= NE_DATA_BASE, "ne_fix must end before our data");

void ne_fix_setup(void);	/* the game's settings are ours: switch on what they ask for */
void ne_fix_pass(u64 lr);	/* h_usleep, in netemu's USB thread */

#endif
