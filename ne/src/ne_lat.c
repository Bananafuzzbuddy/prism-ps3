/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
/* ne_lat (ne78lat, 2026-12-25; ne81fix, 12-26): when does what happen between a controller's report and the TV? A test build that measures and changes nothing by
 * itself. Design and reasons: lr/netemu_latency/DESIGN_measure_2026-12-25.md. The reader is tools/lat_read.py.
 *
 * Eight places in netemu (tools/ne_patch.py) come here. With cfg lat=1 each leaves a word in a list: 4 bits kind, 28 bits clock / 16 (0.2 us).
 *    1 planned start of the emulated frame    2 the moment it was handled     3 picture started      4 the same, after it had to wait
 *    5 its drawing is queued                  6 handed to the graphics chip   7 TV refresh           8 flip done      9 flip queued
 *   10 game reads another controller         12 controllers sampled         13 game reads controller 1
 *   14 our log is being written              15 done                         (11 was the controller loop's wake-up: 8,000 a second filled the list in 4 s)
 * The list is ne_shared: 512 bytes head, the number of events, the events. Network games use that memory too, so never together; the USB speed test is over
 * before the first part. It is written to /tmp/prism_ne.trc part by part. Nothing is recorded while a part is written.
 *
 * Rules for the hooks: netemu may come here before the module is set up, and from its interrupt handler: no .data, no .bss, no stack, no calls. One word
 * decides, NE_CARD_LOG->lat (0 after every boot): 0 = on to netemu's function as before, else the list's address. A place in the list is taken with
 * lwarx / stwcx., because both hardware threads and the interrupt handler write into it. */
#include "lr.h"
#include "ne.h"
#include "ne_libc.h"
#include "ne_api.h"
#include "ne_usbh.h"
#include "ne_ns.h"
#include "ne_tcp.h"
#include "ne_hook.h"
#include "ne_lat.h"
#include "ne_fix.h"

#define LIST_SIZE	0x20000
#define LIST_HEAD	0x200
#define LIST_MAX	((LIST_SIZE - LIST_HEAD) / 4 - 1)		/* a part has about 7,000 events, or 18,500 with the fix */
_Static_assert(LIST_SIZE <= NS_SCRATCH_SZ, "the list lies in ne_shared");
_Static_assert(LIST_MAX == 32639, "EVENT compares with this number");
_Static_assert(NE_SLOTS + sizeof(ne_slots) + __builtin_offsetof(ne_card_log, lat) == 0x31760FCULL, "ON reads the switch there");

/* ------------------------------------------------------------------ the eight places */
/* r12 = the list, or on to 9: */
#define ON \
	"	lis	12,0x317\n" \
	"	lwz	12,0x60FC(12)\n" \
	"	cmplwi	0,12,0\n" \
	"	beq+	0,9f\n"
#define NOW		CLOCK("0", "0x7C0C42E6")
/* r0 = clock -> one event. Uses r11, cr0. The number is always taken, also behind the list's end: leaving between lwarx and stwcx. would leave a reservation
 * to the code that the TV interrupt has interrupted, and netemu does not clear it on its way back */
#define EVENT(kind) \
	"	rldicl	0,0,60,36\n" \
	"	oris	0,0,(" #kind "<<12)\n" \
	"2:	lwarx	11,0,12\n" \
	"	addi	11,11,1\n" \
	"	stwcx.	11,0,12\n" \
	"	bne-	0,2b\n" \
	"	cmplwi	0,11,32639\n" \
	"	bgt-	0,3f\n" \
	"	slwi	11,11,2\n" \
	"	stwx	0,12,11\n" \
	"3:\n"
/* on to netemu's function as if netemu had called it: the return address is still the caller's */
#define GO(target) \
	"9:	lis	12,(" XSTR(target) ")@h\n" \
	"	ori	12,12,(" XSTR(target) ")@l\n" \
	"	mtctr	12\n" \
	"	bctr\n"

/* 0x306F308, the planned start of the frame that begins now, is on netemu's own clock; what that clock says now is at 0xD0(r1) (see ne_fix.c). Event 1 is that
 * start on the time base, as all the others */
ENTRY(ne_lat_frame, ON NOW "	ld	11,0xD0(1)\n	subf	0,11,0\n	lis	11,0x307\n	ld	11,-0xCF8(11)\n	add	0,0,11\n" EVENT(1) NOW EVENT(2) GO(0x122D18));
ENTRY(ne_lat_start, ON NOW EVENT(3) GO(0x261F18));
ENTRY(ne_lat_late, ON NOW EVENT(4) GO(0x261F18));
ENTRY(ne_lat_queued, ON NOW EVENT(5) GO(0x115EE4));
ENTRY(ne_lat_given, ON NOW EVENT(6) GO(0x2859D4));
ENTRY(ne_lat_pads, ON NOW EVENT(12) GO(0xBC168));
ENTRY(ne_lat_read, ON NOW "	cmpldi	0,3,0\n	bne-	0,8f\n" EVENT(13) "	b	9f\n8:\n" EVENT(10) GO(0xBC838));

/* a place that was no call: the replaced instruction is done here, at the end */
#define KIND(mask, next, kind)	"	andi.	0,31," #mask "\n	beq	0," #next "f\n	mr	0,9\n" EVENT(kind) #next ":\n"
ENTRY(ne_lat_tv, ON CLOCK("9", "0x7D2C42E6") KIND(3, 5, 7) KIND(0x18, 6, 8) KIND(0x60, 7, 9) "9:	rlwinm	0,31,0,29,29\n	blr\n");	/* 0x4C99C: r31 = reason */

void ne_lat_mark(u32 kind)
{
	volatile u32 *list = (volatile u32 *)(u64)NE_CARD_LOG->lat;
	u32 n;

	if (!list)
		return;
	n = __sync_add_and_fetch(list, 1);
	if (n <= LIST_MAX)
		list[n] = kind << 28 | (u32)(lr_tb() >> 4 & 0xFFFFFFF);
}

/* ------------------------------------------------------------------ the worker */
#define TRC_FILE	"/tmp/prism_ne.trc"
#define PIECE		0x4000
#define MS		((u64)LR_TB_PER_MS)
#define PART_MS		12000
#define NEXT_MS		13000				/* from one part's start to the next one's, also when a list was full before its time */
#define SLIDE_PART	4
#define FIX_PART	4
#define SLIDE_TICKS	800				/* 0.01 ms a frame: past the TV's refresh once in 28 s */
#define SET_MODE	(*(volatile u32 *)0x306F350ULL)	/* Sony's hidden setting "VSYNC DELAY": 0 off, 3 always; how much longer each frame is */
#define SET_TICKS	(*(volatile u32 *)0x306F354ULL)

enum { LAT_OFF, LAT_WAIT, LAT_RECORD, LAT_STOP, LAT_WRITE };

typedef struct
{
	char magic[8];
	u32 part, parts, want, n;
	u64 start, stop;
	u32 full, slide, ms, fails;	/* ms: writing the part before this one */
	u32 fix, pad;			/* what of ne_fix.c is on */
	u32 at0[32], at1[32];		/* words() at the start and at the end */
} lat_head;
_Static_assert(__builtin_offsetof(lat_head, at0) == 0x40 && sizeof(lat_head) <= LIST_HEAD, "tools/lat_read.py knows the head");

/* netemu's frame: lengths, moments, mode; the picture's way; the hidden settings; what goes to the TV; how far netemu's clock is behind */
static void words(u32 *to)
{
	static const u32 at[] = {
		0xB5B108, 0xB5B10C, 0xB5B198, 0xB5B19C, 0xB5B268, 0xB5B26C, 0xB5B270, 0xB5B274, 0xB5B278, 0xB5B27C, 0xB5B280, 0xB5B284, 0xB5B2B0,
		0x306F308, 0x306F30C, 0x306F310, 0x306F314, 0x306F318, 0x306F31C, 0x306F320, 0x306F32C, 0x306F350, 0x306F354, 0x306F36C,
		0xB28B10, 0xB28B14, 0x306F38C, 0x31760F4, NE_FIX_AT + 0x30, NE_FIX_AT + 0x34 };
	u32 i;

	_Static_assert(sizeof(at) <= sizeof(((lat_head *)0)->at0), "too many words");
	for (i = 0; i < sizeof(at) / sizeof(at[0]); i++)
		to[i] = *(volatile u32 *)(u64)at[i];
}

static void slide_off(volatile ne_lat *l)
{
	if (l->slide)
	{
		SET_MODE = 0;
		__sync_synchronize();
		SET_TICKS = 0;
		l->slide = 0;
	}
}

static void finish(volatile ne_lat *l)
{
	slide_off(l);
	l->phase = LAT_OFF;
	lr_log_flush();
}

static int write_piece(u32 part, u32 piece)
{
	int fd = ne_ufs_open(TRC_FILE), r;

	if (fd < 0)
		return fd;
	r = ne_ufs_write(fd, (u64)part * LIST_SIZE + piece * PIECE, ne_shared + piece * PIECE, PIECE);
	ne_ufs_close(fd);
	return r;
}

void ne_lat_setup(void)
{
	volatile ne_lat *l = NE_LAT;
	s64 size;
	int fd;

	if (l->want < 1 || l->want > 3)
		return;
	if (l->taken)
	{
		lr_log("lat: not with a network game\n");
		return;
	}
	fd = ne_ufs_open(TRC_FILE);
	if (fd < 0)
	{
		lr_log("lat: no " TRC_FILE "\n");
		return;
	}
	size = ne_ufs_size(fd);
	ne_ufs_close(fd);
	if (size < LIST_SIZE)
	{
		lr_log("lat: " TRC_FILE " is too short, %ld bytes\n", (long)size);
		return;
	}
	l->parts = (u32)(size / LIST_SIZE);
	l->t = lr_tb() + 15000 * MS;
	lr_log("lat: %u parts of %u s, the first one in 15 s (lat=%u)\n", l->parts, PART_MS / 1000, l->want);
	__sync_synchronize();
	l->phase = LAT_WAIT;
}

static void step(volatile ne_lat *l, u64 now)
{
	lat_head *h = (lat_head *)(void *)ne_shared;
	volatile u32 *list = (volatile u32 *)(void *)(ne_shared + LIST_HEAD);
	int r;

	switch (l->phase)
	{
	case LAT_WAIT:
		if (l->want == 3 && l->part >= FIX_PART)
		{
			if (!NE_FIX->on)
			{
				slide_off(l);
				__sync_synchronize();
				NE_FIX->on = NE_FIX_PADS | NE_FIX_PICTURE;
				lr_log("lat: from part %u on with the fix\n", l->part);
			}
		}
		else if (l->want >= 2 && l->part >= SLIDE_PART && !l->slide && !l->own)
		{
			if (SET_MODE)
			{
				l->own = 1;
				lr_log("lat: the game's own setting is in use, the frame is not touched\n");
			}
			else
			{
				SET_TICKS = SLIDE_TICKS;
				__sync_synchronize();
				SET_MODE = 3;
				l->slide = SLIDE_TICKS;
				lr_log("lat: from part %u on each frame is %u ticks longer\n", l->part, SLIDE_TICKS);
			}
		}
		memset(h, 0, sizeof(*h));
		memcpy(h->magic, "PRLAT002", 8);
		h->part = l->part;
		h->parts = l->parts;
		h->want = l->want;
		h->slide = l->slide;
		h->ms = l->ms;
		h->fix = NE_FIX->on;
		l->ms = 0;
		words(h->at0);
		*list = 0;
		h->start = lr_tb();
		__sync_synchronize();
		NE_CARD_LOG->lat = (u32)(u64)list;
		l->t = h->start + PART_MS * MS;
		l->phase = LAT_RECORD;
		break;
	case LAT_RECORD:
		NE_CARD_LOG->lat = 0;
		h->stop = lr_tb();
		words(h->at1);
		l->t = h->stop + 20 * MS;		/* a hook that has seen the switch on is done long before that */
		l->phase = LAT_STOP;
		break;
	case LAT_STOP:
		h->n = *list > LIST_MAX ? LIST_MAX : *list;
		h->full = h->n == LIST_MAX;
		l->piece = (LIST_HEAD + 4 + 4 * h->n + PIECE - 1) / PIECE;
		l->phase = LAT_WRITE;
		/* fall through */
	case LAT_WRITE:
		l->piece--;				/* the first piece, with the head, comes last: a part with a head is a whole one */
		r = write_piece(l->part, l->piece);
		l->ms += (u32)((lr_tb() - now) / MS);
		if (r != PIECE)
		{
			lr_log("lat: part %u could not be written (%d), stopped\n", l->part, r);
			finish(l);
			break;
		}
		l->t = lr_tb() + 50 * MS;
		if (l->piece)
			break;
		lr_log("lat: part %u: %u events in %u ms, written in %u ms\n", l->part, h->n, (u32)((h->stop - h->start) / MS), l->ms);
		if (++l->part == l->parts)
		{
			lr_log("lat: done\n");
			finish(l);
			break;
		}
		l->t += 250 * MS;
		if ((s64)(h->start + NEXT_MS * MS - l->t) > 0)
			l->t = h->start + NEXT_MS * MS;
		l->phase = LAT_WAIT;
		break;
	}
}

void ne_lat_pass(u64 lr)
{
	volatile ne_lat *l = NE_LAT;
	u64 now;

	if (!l->phase || (lr != NE_USBH_SITE_A && lr != NE_USBH_SITE_B))
		return;
	if (__sync_lock_test_and_set(&l->busy, 1))
		return;
	now = lr_tb();
	if ((s64)(now - l->t) >= 0 || (l->phase == LAT_RECORD && *(volatile u32 *)(void *)(ne_shared + LIST_HEAD) >= LIST_MAX))
		step(l, now);
	__sync_lock_release(&l->busy);
}
