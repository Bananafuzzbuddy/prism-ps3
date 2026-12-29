/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
/* ne_vout (ne77vo, 2026-12-25; the PS menu at 1080: ne80vo, 2026-12-26): the picture size the PS3 sends to the TV, chosen per game. cfg video=: 0 or no line = as before, 1 native, 2 720p,
 * 3 1080i, 4 1080p.
 *
 * netemu's output chooser 0x262664 has a switch for these sizes in its display record (+0x10) that nothing in netemu ever sets to 2, 3 or 4; left
 * alone it takes 720p at most. For 1080 three more things are needed, because netemu knows only pictures of 1280x720: another line length for the
 * drawing and in the HDMI message, and larger buffers. Design, addresses and what was read or run where: DESIGN_output_choice.md.
 *
 * tools/ne_patch.py sends eight calls of netemu here (VO_*) and makes the PS menu's memory smaller (0x262B48): all of them or none.
 *
 * Rules this file keeps:
 *   - Everything hangs on one word, NE_CARD_LOG->vout. It goes from 0 to the choice once, when the module has read its cfg. 0 = every picture, address
 *     and message as before.
 *   - 3 and 4 (1080) move the four picture buffers for good, whatever is drawn. The drawing thread fills the buffer's address into a list that was
 *     prepared for a certain size; a rule by the size of the moment could bring a large picture into a small buffer.
 *   - The first picture that sees the choice is still made as before, so a drawing that began without it ends before the size changes.
 *   - netemu may come here before the NE loader has set the module up: no .data, no .bss, code and constants only. */
#include "lr.h"
#include "ne.h"
#include "ne_entry.h"

#define SWITCH(d)	(*(volatile u32 *)((d) + 0x10))		/* the display record's switch; netemu writes 0 or 1 before every call */
#define FIT		(*(volatile u32 *)0x3172F70ULL)		/* 0 off, 1 normal (4:3 with borders), 2 full; set at the start and when the setting changes */
#define ALLOWED		(*(volatile u32 *)0xB4611CULL)		/* the sizes the PS3's own settings allow, a bit each */

typedef void (*f_choose)(u64, s64);
static const ne_fdesc d_choose = { 0x262664ULL, NE_TOC };

/* the chooser's two calls (0x262B30 at the start, 0x262E24 for every picture): d = display record, cls = the PS2's video mode (0 480i, 1 480p, 2 PAL, 7 1080i) */
NE_ENTRY(void, ne_vo_choose, (u64 d, s64 cls))
{
	static const u16 bit[2][3] = { { 0x200, 0x100, 0x400 }, { 0x1000, 0x800, 0x2000 } };	/* 720p 1080i 1080p, at 60 Hz and at 50 Hz */
	volatile ne_card_log *l = NE_CARD_LOG;
	u32 v = l->vout, seen = l->vseen;

	if (v && seen)
	{
		u32 pal = cls == 2, ok = v == 1 || (ALLOWED & bit[pal][v - 2]);

		if (!ok && (ALLOWED & bit[!pal][v - 2]))
		{
			/* allowed only at the other rate: that one, as netemu does it for 720p. The chooser goes by the video mode it is given, and nothing
			 * else reads the one it notes */
			ok = 1;
			cls = pal ? 0 : 2;
		}
		if (ok)
		{
			SWITCH(d) = v;
			if (v != 1 && FIT == 0)
				FIT = 1;	/* scaling Off: a 4:3 picture would fill the whole width */
		}
	}
	((f_choose)(void *)&d_choose)(d, cls);
	if (v && seen < 2)
		l->vseen = seen + 1;
}

/* Hooks in front of netemu functions that take more arguments than registers: nothing on the stack, only r0, r11, r12, ctr and cr0 are used, then on to
 * the function as if netemu had called it. 0x317:0x60F4 is NE_CARD_LOG->vout (checked below). */
#define STR(x)		#x
#define XSTR(x)		STR(x)
#define VO_HOOK(name, body, target) \
	__asm__( \
	".pushsection \".opd\",\"aw\"\n" \
	"	.align 3\n" \
	"	.globl " #name "\n" \
	"	.type " #name ",@function\n" \
	#name ":\n" \
	"	.quad .L." #name ",.TOC.@tocbase,0\n" \
	"	.size " #name ",24\n" \
	".popsection\n" \
	".pushsection \".text\"\n" \
	"	.align 2\n" \
	".L." #name ":\n" \
	"	lis	12,0x317\n" \
	"	lwz	12,0x60F4(12)\n" \
	"	cmplwi	0,12,3\n" \
	"	blt-	0,1f\n" \
	body \
	"1:	lis	12,(" XSTR(target) ")@h\n" \
	"	ori	12,12,(" XSTR(target) ")@l\n" \
	"	mtctr	12\n" \
	"	bctr\n" \
	".popsection\n")

_Static_assert(NE_SLOTS + sizeof(ne_slots) + __builtin_offsetof(ne_card_log, vout) == 0x31760F4ULL, "the hooks read the choice at 0x31760F4");

/* r5 = the picture's width, r7 = line length: 0x1400 stands in netemu's code */
#define LINE		"	cmplwi	0,5,1280\n	ble-	0,1f\n	li	7,0x1E00\n"
VO_HOOK(ne_vo_draw, LINE, 0x2859F8);	/* the game's picture, drawn directly (0x4A308) */

/* buffer r3 (0 to 3) -> its address: 0x3000000 + r3 * 0x7E9000 (0x1E00 * 1080), behind the PS menu's memory. 0x4A090 to draw, 0x49510 to show it again */
VO_HOOK(ne_vo_buf, "	mulli	3,3,0x7E9\n	slwi	3,3,12\n	addis	3,3,0x300\n	blr\n", 0x285954);

/* the HDMI message at r29: r24 = the mode's width, line length at +0x1C (netemu has just written 0x1400). 0x1175FC HDMI, 0x117F28 AV cable */
VO_HOOK(ne_vo_av, "	cmplwi	0,24,1280\n	ble-	0,1f\n	li	0,0x1E00\n	stw	0,0x1C(29)\n", 0x11B35C);

/* The prepared list, with the PS menu (0x262F18). Sony draws the menu in fixed pixels, letters 16.2 high and lines 26 apart, whatever the picture's size: at
 * 1080 it would be two thirds of what it is at 720p. So at 1080 the list is made for 1280x720, and the finished list then tells the graphics chip to draw it 3/2
 * as large (scale of the viewport): places, letters and icons take the same share of the TV as at 720p. This goes for the TV's picture only; most pages also
 * draw into small surfaces of their own, and those stay as they are. */
#define HOLE		0x87654321u				/* stands in a list where the address of the picture's buffer goes, filled in before each use */

typedef void (*f_list)(u64, u64, u64, u64, u64, u64, u64, u64);
static const ne_fdesc d_list = { 0x276008ULL, NE_TOC };

/* a window's x (or y) and its length, in one word: 3/2 of both, and no pixel lost at the far side */
static u32 by_3_2(u32 v)
{
	u32 at = v & 0xFFFF, end = at + (v >> 16), a = at * 3 / 2;

	return ((end * 3 + 1) / 2 - a) << 16 | a;
}

NE_ENTRY(void, ne_vo_list, (u64 menu, u64 list, u64 w, u64 h, u64 line, u64 game, u64 game_line, u64 x))
{
	int big = NE_CARD_LOG->vout >= 3 && (u32)w > 1280, tv = 0;
	volatile u32 *p, *end;
	u32 head;

	if (big)
	{
		w = 1280;
		h = 720;
		line = 0x1E00;
	}
	((f_list)(void *)&d_list)(menu, list, w, h, line, game, game_line, x);
	if (!big)
		return;

	/* the list: its end, how many HOLEs, where they are; from +0x110 on commands: a head (method, number of words), then the words */
	end = *(volatile u32 *volatile *)list;
	for (p = (volatile u32 *)(list + 0x110); p < end; p += (head >> 18 & 0x7FF) + 1)
	{
		head = *p;
		if (head & 0xA0030003)				/* a jump, call or return. Sony's lists have none */
			break;
		if (!tv && (head & 0xFFFC) != 0x208)
			continue;
		switch (head & 0xFFFC)				/* part of the chip (0, the 3D engine) and method */
		{
		case 0x208:					/* the surface: kind and size, line length, address */
			tv = p[3] == HOLE;
			if (tv)
				p[1] = (p[1] & 0xFFFFFF) | 10 << 24;		/* 1080 lines, the way netemu writes it */
			break;
		case 0x200:					/* windows of the surface and the viewport, clip: x and width, y and height */
		case 0xA00:
		case 0x8C0:
			p[1] = by_3_2(p[1]);
			p[2] = by_3_2(p[2]);
			break;
		case 0x1D88:					/* the shaders' window: its height */
			p[1] = 0x1000 | 1080;
			break;
		case 0xA20:					/* viewport: offset x y z w, scale x y z w */
			p[5] = p[6] = 0x3FC00000;				/* 1.5 instead of 1 */
			break;
		}
	}
	__asm__ volatile("lwsync" ::: "memory");				/* netemu hands the list to its drawing thread next */
}
