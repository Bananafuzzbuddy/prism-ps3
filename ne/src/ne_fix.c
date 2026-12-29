/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
/* ne_fix (ne79fix, 2026-12-25; ne81fix, 12-26): less delay between controller and picture. Design and reasons: lr/netemu_latency/DESIGN_fix_2026-12-25.md.
 * cfg fix=1 controllers, 2 picture, 3 both; anything else: netemu as it is.
 *
 * Controllers (F1): netemu looks at the pads when a report wakes it, but then not again for 16.0 ms. With the fix: 0.9 ms, so every report counts (not 1.0: a pad
 * that reports every 1 ms would be seen every other time). With nothing new its drivers give the last state again, but for one: the slot of a DS3 on the
 * cable said "49 bytes" when it was empty and copied nothing. Netemu then took old memory for a report, and the PS menu stopped everything at a battery
 * value it did not know (on the slim 12-28). tools/ne_patch.py corrects that word, 0x64400, with the fix on or off (ne82fix).
 *
 * Picture (F2): netemu's emulated frame runs on its own clock, so a finished picture waits 0 to 16.7 ms for the TV. With the fix each frame starts so early
 * before a refresh that its picture is just done in time. Two hooks note when the TV refreshes and when a picture is done; ne_fix_pass, in netemu's USB
 * thread, works out how long pictures take and makes the next frame a little longer or shorter, through a setting that Sony built in ("VSYNC DELAY").
 *
 * Two clocks: the frames are planned on the timer thread's own clock, the TV and the pictures are noted on the time base. That own clock is the countdown
 * register's, and it loses a few ticks whenever the countdown is set again: on the slim it was 4.9 s behind and 0.23 ms more every second (MEASURED 12-26;
 * ne79fix took the two for one and lined the pictures up 8 to 12 ms beside the refresh). A third hook notes at every frame's start how far it is behind. */
#include "lr.h"
#include "ne.h"
#include "ne_libc.h"
#include "ne_usbh.h"
#include "ne_hook.h"
#include "ne_fix.h"

#define AT(field)	__builtin_offsetof(ne_fix, field)
_Static_assert(NE_FIX_AT == 0x3175880 && AT(on) == 4 && AT(given) == 0x08 && AT(tv) == 0x10 && AT(done) == 0x18 && AT(begun) == 0x20 && AT(ntv) == 0x28 &&
	AT(ndone) == 0x2C && AT(behind) == 0x30, "the hooks have these addresses");

/* 0xBAF24, addis r9,r9,0x13: with netemu's next instruction 0x137B80 ticks = 16.0 ms, or 0x1188C = 0.9 ms */
ENTRY(ne_fix_pads,
	"	lis	12,0x317\n"
	"	lwz	12,0x5884(12)\n"
	"	andi.	12,12,1\n"
	"	bne-	0,1f\n"
	"	addis	9,9,0x13\n"
	"	blr\n"
	"1:	addis	9,9,1\n"
	"	addi	9,9,-0x62F4\n"
	"	blr\n");

/* 0x497C0: an emulated frame starts. netemu's frame clock (0x49700) was called with its own clock's time and still has it at 0xD0(r1). On to the recorder's hook */
ENTRY(ne_fix_frame,
	"	lis	12,0x317\n"
	"	lwz	0,0x5884(12)\n"
	"	andi.	0,0,2\n"
	"	beq+	0,1f\n"
	CLOCK("0", "0x7C0C42E6")
	"	ld	11,0xD0(1)\n"
	"	subf	0,11,0\n"
	"	std	0,0x58B0(12)\n"
	"1:	b	ne_lat_frame_code\n");

/* 0x4A188: a picture's last list goes to the graphics chip. 0x306F318 is netemu's own note of when it was started. On to the recorder's hook */
ENTRY(ne_fix_given,
	"	lis	12,0x317\n"
	"	lwz	0,0x5884(12)\n"
	"	andi.	0,0,2\n"
	"	beq+	0,1f\n"
	"	lis	11,0x307\n"
	"	ld	0,-0xCE8(11)\n"
	"	std	0,0x5888(12)\n"
	"1:	b	ne_lat_given_code\n");

/* 0x4C99C, the TV interrupt, r31 = reason. Bits 0 and 1: the TV refreshes (netemu switches off the one of the output that is not in use). Bits 5 and 6: the
 * chip has reached the end of a picture, output A, then B: only B's counts, so each picture once. ne_fix_pass may read on the other hardware thread at the same
 * moment: a count is odd while its times are being written. On to the recorder's hook, which does netemu's instruction.
 * The hand-over runs on the other hardware thread: at worst a start gets lost between the two, then that picture does not count */
ENTRY(ne_fix_tv,
	"	lis	12,0x317\n"
	"	lwz	0,0x5884(12)\n"
	"	andi.	0,0,2\n"
	"	beq+	0,9f\n"
	CLOCK("9", "0x7D2C42E6")
	"	andi.	0,31,3\n"
	"	beq	0,5f\n"
	"	lwz	11,0x58A8(12)\n"
	"	addi	11,11,1\n"
	"	stw	11,0x58A8(12)\n"
	"	.long	0x7C2004AC\n"			/* lwsync */
	"	std	9,0x5890(12)\n"
	"	.long	0x7C2004AC\n"
	"	addi	11,11,1\n"
	"	stw	11,0x58A8(12)\n"
	"5:	andi.	0,31,0x40\n"
	"	beq	0,9f\n"
	"	lwz	11,0x58AC(12)\n"
	"	addi	11,11,1\n"
	"	stw	11,0x58AC(12)\n"
	"	.long	0x7C2004AC\n"
	"	ld	0,0x5888(12)\n"
	"	std	9,0x5898(12)\n"
	"	std	0,0x58A0(12)\n"
	"	li	0,0\n"				/* each start is used once: with the PS menu open netemu sends the last picture again, past the hand-over */
	"	std	0,0x5888(12)\n"
	"	.long	0x7C2004AC\n"
	"	addi	11,11,1\n"
	"	stw	11,0x58AC(12)\n"
	"9:	b	ne_lat_tv_code\n");

void ne_fix_setup(void)
{
	volatile ne_fix *f = NE_FIX;

	if (!f->want || f->want > (NE_FIX_PADS | NE_FIX_PICTURE))
		return;
	lr_log("fix:%s%s\n", f->want & NE_FIX_PADS ? " controllers with every report" : "", f->want & NE_FIX_PICTURE ? " picture lined up with the TV" : "");
	f->on = f->want;
}

/* ------------------------------------------------------------------ the picture: ne_fix_pass */
#define MS		((s64)LR_TB_PER_MS)
#define RESERVE		(1 * MS)				/* between a finished picture and the TV: pictures and reports are not that regular */
#define PULL		16					/* how much of the distance one frame makes good */
#define PULL_MAX	8000					/* ... at most 0.1 ms */
#define FRAME		(*(volatile u64 *)0xB5B268ULL)		/* netemu: how long an emulated frame is, */
#define START		(*(volatile u64 *)0x306F308ULL)		/* when it starts by plan: this one until its picture is taken, from then on the next one, */
#define TAKEN		(*(volatile u64 *)0x306F310ULL)		/* and how long after its start its picture is taken */
#define SET_MODE	(*(volatile int *)0x306F350ULL)		/* the setting: 0 off, 3 always; how many ticks longer a frame is. Used once a frame, when START moves on */
#define SET_TICKS	(*(volatile int *)0x306F354ULL)

static void set(volatile ne_fix *f, int mode, int ticks)
{
	if (SET_MODE != f->mode || SET_TICKS != f->ticks)		/* not as we left it: the game's own config file uses it */
	{
		f->lost = 1;
		lr_log("fix: the game has its own setting (%d, %d), the picture is left alone\n", SET_MODE, SET_TICKS);
		return;
	}
	SET_TICKS = ticks;
	SET_MODE = mode;
	f->mode = mode;
	f->ticks = ticks;
}

static void let_go(volatile ne_fix *f)
{
	if (f->mode)
		set(f, 0, 0);
}

/* how long did the picture wait that this refresh shows? Both moments are the TV interrupt's: whatever is wrong with the plan, the log says what really happens */
#define WAITS		128
#define US(ticks)	((u32)((ticks) * 1000LL / MS))
static void waited(volatile ne_fix *f, u64 shown)
{
	u32 n = f->ndone;
	u64 w;

	if (f->said != 1)
		return;
	__sync_synchronize();
	w = shown - f->done;
	__sync_synchronize();
	if ((n & 1) || n != f->ndone || w > f->len)			/* done behind this refresh (below 0), or nothing new was shown */
		return;
	f->waits += (u32)w;
	if (w < f->wait_lo)
		f->wait_lo = (u32)w;
	if (w > f->wait_hi)
		f->wait_hi = (u32)w;
	if (++f->nwait < WAITS)
		return;
	f->said = 2;
	if (f->lines <= 4)
		lr_log("fix: %u pictures waited %u us for the TV in the mean, %u to %u\n", WAITS, US(f->waits / WAITS), US(f->wait_lo), US(f->wait_hi));
}

/* the TV's refresh: 32 of them give its period */
static void refresh(volatile ne_fix *f, u64 now)
{
	u32 n = f->ntv;
	u64 t, p;

	__sync_synchronize();
	t = f->tv;
	__sync_synchronize();
	if ((n & 1) || n != f->ntv)
		return;						/* being written, or the next one came while we were reading: at the next visit */
	if ((s64)(now - t) > 100 * MS)
	{
		f->period = 0;
		return;
	}
	if (n == f->ntv_seen)
		return;
	f->ntv_seen = n;
	waited(f, t);
	f->at = t -= f->behind;
	if (f->ref && n - f->ref_n < 2 * 32)
		return;
	if (f->ref)
	{
		p = (t - f->ref) / ((n - f->ref_n) / 2);
		if (p - (f->len - f->len / 100) <= f->len / 50)
		{
			f->period = (u32)p;
			f->bad = 0;
		}
		else if (++f->bad > 1)				/* once: a report got lost on the way */
			f->period = 0;
	}
	f->ref = t;
	f->ref_n = n;
}

/* x modulo m, 0 to m - 1 */
static u32 mod(s64 x, u32 m)
{
	x %= m;
	return (u32)(x < 0 ? x + m : x);
}

/* a finished picture: how long after the planned start of its frame was it done? */
static void picture(volatile ne_fix *f)
{
	u32 n = f->ndone, d, late;
	u64 done, begun;

	if (n == f->ndone_seen)
		return;
	__sync_synchronize();
	done = f->done;
	begun = f->begun;
	__sync_synchronize();
	if ((n & 1) || n != f->ndone)
		return;
	f->ndone_seen = n;
	if (done - begun > 100 * (u64)MS)				/* loading; or no start known (0) */
		return;
	/* netemu's timer thread may be a little behind its plan. More than 2 ms late: the picture had to wait for a slow one before it, that does not count as its own */
	late = mod((s64)(begun - f->behind - START - f->taken), (u32)f->len);
	d = (u32)(f->taken + done - begun) + (late < 2 * MS ? late : 0);
	if (d > f->top)
	{
		f->top2 = f->top;
		f->top = d;
	}
	else if (d > f->top2)
		f->top2 = d;
	if (++f->count == 64)
	{
		f->block[f->nblock++ & 3] = f->top2;
		f->count = f->top = f->top2 = 0;
	}
}

static void steer(volatile ne_fix *f)
{
	u64 start = START;
	u32 way = f->top2, i;
	s64 x;

	if (start == f->next)
		return;
	f->next = start;
	for (i = 0; i < 4; i++)
		if (f->block[i] > way)
			way = f->block[i];
	if (!f->period || !f->nblock)
	{
		let_go(f);
		return;
	}
	/* from the moment the picture of that frame should be done to the nearest refresh */
	x = mod((s64)(start + way + RESERVE - f->at), f->period);
	x = x > f->period / 2 ? f->period - x : -x;
	if (!f->said && x < MS / 10 && x > -MS / 10)
	{
		f->said = 1;
		f->nwait = f->waits = f->wait_hi = 0;
		f->wait_lo = ~0u;
		if (f->lines++ < 4)
			lr_log("fix: lined up: frame %u ticks, TV %u, a picture is done %u us after its frame's start\n", (u32)f->len, f->period, US(way));
	}
	x /= PULL;
	x = x > PULL_MAX ? PULL_MAX : x < -PULL_MAX ? -PULL_MAX : x;
	set(f, 3, (int)(f->period - f->len + x));
}

void ne_fix_pass(u64 lr)
{
	volatile ne_fix *f = NE_FIX;

	if ((lr != NE_USBH_SITE_A && lr != NE_USBH_SITE_B) || f->lost || (!(f->on & NE_FIX_PICTURE) && !f->mode))
		return;
	if (__sync_lock_test_and_set(&f->busy, 1))
		return;
	if (!(f->on & NE_FIX_PICTURE))
		let_go(f);
	else if (f->len != FRAME || f->taken != TAKEN)		/* the beginning, or another video mode */
	{
		let_go(f);
		f->len = FRAME;
		f->taken = TAKEN;
		f->next = START;
		f->period = 0;
		f->count = f->top = f->top2 = f->nblock = f->said = 0;
		memset((void *)f->block, 0, sizeof(f->block));
	}
	else if (f->len && f->behind)
	{
		refresh(f, lr_tb());
		picture(f);
		steer(f);
	}
	__sync_lock_release(&f->busy);
}
