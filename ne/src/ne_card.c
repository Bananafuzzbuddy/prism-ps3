/* ne_card (ne75mc, 2026-12-24): a true 32 MB PS2 memory card. One card, one file system, 0x10000 pages; not four 8 MB banks.
 *
 * netemu holds a card in an 8.25 MB buffer and has no more main memory to give. So the first 8.25 MB of a 32 MB card stay
 * there, in netemu's own hands, and the other 24.75 MB live in video memory that nothing else uses (+0xB400000 for slot 0,
 * +0xCCC0000 for slot 1; looked at on the slim 12-24 with ne74vp, 2 million looks, all empty). Design, addresses and what was
 * read where: lr/netemu_card32/RESEARCH_emu_capacity_32mb_claude32mb_2026-12-23.md.
 *
 * tools/ne_patch.py sends five places of netemu's card code here and changes five compares (CARD_*). All of them or none:
 * without this file the first erase above 8.25 MB would wipe netemu's own record of the card.
 *
 * Rules this file keeps:
 *   - A 32 MB card is a file with the 512-byte mark behind its 34,603,008 card bytes (lr/netemu_card32/mk32mb.py). The game
 *     cannot reach the mark. Nothing inside the card decides, a game can write there. Everything else stays an 8 MB card.
 *   - The answer is kept in netemu's own record of the card (+0x120, erase blocks; netemu's loader sets it back to 0x400).
 *     netemu's range checks, its size answer to the game and this file all go by that one number.
 *   - netemu's card thread can load the cards before the NE loader sets the module up (first open_iso): no .data and no .bss
 *     here, code and constants only.
 *   - Video memory is mapped on hardware thread 0 alone; on thread 1 a touch ends in netemu's panic 0x1200. netemu's threads and
 *     its card interrupt run on thread 0 (counted on the slim, 4.8 million accesses). Loading and saving check it all the same.
 *   - Reading video memory costs 0.75 us per load, whatever its size (measured): 8 bytes at a time, and only what is needed.
 *   - The game may write to the card at any moment, from an interrupt. A block's mark in netemu's map of changed blocks goes
 *     away before the block is copied, never after, and with interrupts off: eight blocks share a byte. */
#include "lr.h"
#include "ne_entry.h"

#define LOW		0x840000ULL	/* card bytes in netemu's buffer; netemu's record of the card follows them */
#define FULL		0x2100000ULL	/* card bytes in all; in the file the mark follows them */
#define CARD(s)		(0xB5C510ULL + (s) * 0x840140ULL)
#define BLOCKS(s)	(*(volatile u32 *)(CARD(s) + LOW + 0x120))
#define BLOCKS_32MB	0x1000u
#define UPPER(s, off)	(0xCB400000ULL + (s) * (FULL - LOW) + (off) - LOW)	/* where the card byte off (LOW and up) lives */
#define IN_RING		(*(const volatile u8 *volatile *)0x241C7A0ULL)		/* the command as the PS2 sent it, 0x100 bytes */

/* netemu's map of changed blocks (0x137534 sets it): a bit per 16 KB of card, lowest first, 0x800 bytes a slot. netemu itself only
 * looks at it for its encrypted cards, and never above LOW. Boot makes it (0x18CCC) before any thread runs. */
#define MAP(s)		((volatile u8 *)(*(volatile u64 *)0x245D020ULL + 0x2000 + (s) * 0x800))
#define BLK		0x4000u

/* netemu's third card buffer, 0x1BDC7A0..0x241C7A0: nothing uses it. A buffer per slot, because two threads can be at it at the
 * same time (netemu itself keeps a slot from being saved twice at once, flag 0x20) */
#define PIECE		0x10000u
#define BUF(s)		(0x1C00000ULL + (s) * PIECE)
#define TMP		(BUF(2))	/* one card command */

typedef s64 (*f_io)(int, u64, u64, u64);
typedef void (*f_memset)(u64, u64, u64);
typedef void (*f_mark)(u64, u64, u64);
static const ne_fdesc d_read = { NE_UFS_READ, NE_TOC };
static const ne_fdesc d_write = { NE_UFS_WRITE, NE_TOC };
static const ne_fdesc d_memset = { 0x118A3CULL, NE_TOC };
static const ne_fdesc d_mark = { 0x137534ULL, NE_TOC };

/* NE_ENTRY (ne_entry.h) for a place in the middle of netemu's code: pre fetches what netemu has in its registers, post puts the
 * answer where netemu goes on with it. 112..135(1) are theirs to use */
#define MC_ENTRY(ret, name, args, pre, post) \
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
	"	mflr	0\n" \
	"	std	0,16(1)\n" \
	"	stdu	1,-144(1)\n" \
	"	std	2,40(1)\n" \
	pre \
	"	bcl	20,31,.L." #name ".p\n" \
	".L." #name ".p:\n" \
	"	mflr	2\n" \
	"	addis	2,2,(__toc-.L." #name ".p)@ha\n" \
	"	addi	2,2,(__toc-.L." #name ".p)@l\n" \
	"	bl	._" #name "\n" \
	"	nop\n" \
	post \
	"	ld	2,40(1)\n" \
	"	addi	1,1,144\n" \
	"	ld	0,16(1)\n" \
	"	mtlr	0\n" \
	"	blr\n" \
	".popsection\n"); \
	ret _##name args; \
	ret _##name args

static u32 slot_of(u64 card)
{
	return card != CARD(0);
}

static int on_thread0(void)
{
	u64 c;

	__asm__ volatile("mfspr %0,136" : "=r"(c));
	return !((c >> 30) & 1);
}

/* a block's mark in the map; mark() may come in between from the card interrupt */
static void set_mark(u32 s, u32 b, u32 on)
{
	volatile u8 *p = MAP(s) + (b >> 3);
	u64 msr;

	__asm__ volatile("mfmsr %0" : "=r"(msr));
	__asm__ volatile("mtmsrd %0,1" : : "r"(msr & ~0x8000ULL));
	*p = (*p & ~(1u << (b & 7))) | on << (b & 7);
	__asm__ volatile("mtmsrd %0,1" : : "r"(msr));
}

/* all of it, in as many calls as netemu's file layer needs. 0 = it failed (an answer of 0 would go on for ever) */
static int transfer(const ne_fdesc *io, int fd, u64 off, u64 buf, u64 len)
{
	s64 n;

	for (; len; off += n, buf += n, len -= n)
	{
		n = ((f_io)(void *)io)(fd, off, buf, len);
		if (n <= 0)
			return 0;
	}
	return 1;
}

static u32 ms_since(u64 t0)
{
	return (lr_tb() - t0) / LR_TB_PER_MS;
}

static void copy8(u64 to, u64 from, u32 len)
{
	u32 i;

	for (i = 0; i < len; i += 8)
		*(volatile u64 *)(to + i) = *(volatile u64 *)(from + i);
}

/* is the mark of a 32 MB card there? 0: the file ends before it, or has something else there. -1: the disk does not give it, so nobody knows. netemu's file
 * layer (0x1EC084) says 0 behind the end of a file, without asking the disk, and a negative number for an error */
static int marked(int fd, u32 s)
{
	const u64 *m = (const u64 *)BUF(s);
	u64 got = 0;
	s64 n;

	do
	{
		n = ((f_io)(void *)&d_read)(fd, FULL + got, BUF(s) + got, 512 - got);
		if (n < 0)
			return -1;
		got += n;
	}
	while (n && got < 512);
	return got == 512 && m[0] == 0x505249534D2D5053ULL && m[1] == 0x322D33324D422D31ULL;		/* "PRISM-PS2-32MB-1" */
}

/* 0x12A9BC, netemu's loader reads the card file: bl 0x1ED5CC. A negative answer leaves the slot empty */
MC_ENTRY(s64, ne_mc_load, (int fd, u64 off, u64 buf, u64 len), "", "")
{
	s64 n = ((f_io)(void *)&d_read)(fd, off, buf, len);
	u32 s = slot_of(buf - off), i;
	volatile ne_card_stat *st = &NE_CARD_LOG->card[s];
	u64 t0;
	int big;

	if (off + n != LOW)
		return n;			/* an error, or not all of it yet */
	t0 = lr_tb();
	st->loads++;
	st->kind = 1;
	st->load_ms = st->saves = st->blocks = st->save_ms = st->fails = 0;
	for (i = LOW / BLK / 8; i < FULL / BLK / 8; i++)
		MAP(s)[i] = 0;
	big = marked(fd, s);
	if (!big)
		return n;			/* an 8 MB card */
	st->kind = 3;
	if (big < 0 || !on_thread0())
		return -1;
	for (off = LOW; off < FULL; off += PIECE)
	{
		if (!transfer(&d_read, fd, off, BUF(s), PIECE))
			return -1;
		copy8(UPPER(s, off), BUF(s), PIECE);
	}
	BLOCKS(s) = BLOCKS_32MB;
	st->load_ms = ms_since(t0);
	st->kind = 2;
	return n;
}

/* 0x128FC8, netemu's saver writes the card file: bl 0x1ED458. The changed blocks above LOW go first, so that a FAT never gets to
 * the disk before the data it speaks of. A negative answer makes netemu give the card up, as after any write error */
MC_ENTRY(s64, ne_mc_save, (int fd, u64 off, u64 buf, u64 len), "", "")
{
	u32 s = slot_of(buf - off), b, done = 0;
	volatile ne_card_stat *st = &NE_CARD_LOG->card[s];
	u64 t0 = lr_tb();

	if (BLOCKS(s) == BLOCKS_32MB)
		for (b = LOW / BLK; b < FULL / BLK; b++)
		{
			if (!(MAP(s)[b >> 3] >> (b & 7) & 1))
				continue;
			if (!on_thread0())
				return -1;
			set_mark(s, b, 0);
			copy8(BUF(s), UPPER(s, (u64)b * BLK), BLK);
			if (!transfer(&d_write, fd, (u64)b * BLK, BUF(s), BLK))
			{
				set_mark(s, b, 1);
				st->fails++;
				return -1;
			}
			done++;
		}
	if (done)
	{
		st->save_ms = ms_since(t0);
		st->blocks += done;
		st->saves++;
	}
	return ((f_io)(void *)&d_write)(fd, off, buf, len);
}

/* 0x1290C0, the game erases a block: bl 0x118A3C, memset(card + off, 0xFF, 0x2100). off is the start of a block that belongs to
 * the card (the changed words at 0x12A094, 0x129038 and 0x129068 see to that), so it never lies across LOW */
MC_ENTRY(void, ne_mc_erase, (u64 ptr, u64 v, u64 len, u64 card), "	mr	6,30\n", "")
{
	u64 off = ptr - card, i;

	if (off < LOW)
		((f_memset)(void *)&d_memset)(ptr, v, len);
	else
		for (i = 0; i < len; i += 8)
			*(volatile u64 *)(UPPER(slot_of(card), off) + i) = ~0ULL;
}

/* 0x12A0F4, the game writes up to 255 bytes: bl 0x137534, mark(slot, off, len). netemu's own loop then stores them at r24 */
MC_ENTRY(u64, ne_mc_write, (u64 id, u64 off, u64 len, u64 ptr, u64 card, u64 in),
	"	mr	6,24\n	mr	7,27\n	mr	8,28\n", "	mr	24,3\n")
{
	u32 s = slot_of(card), i;

	((f_mark)(void *)&d_mark)(id, off, len);
	if (off + len <= LOW)
		return ptr;
	if (off >= LOW)
		return UPPER(s, off);
	/* across LOW. No driver writes past the end of a page, but a game may: both halves here, netemu's loop goes nowhere */
	for (i = 0; i < len; i++, off++)
		*(volatile u8 *)(off < LOW ? card + off : UPPER(s, off)) = IN_RING[(in + 3 + i) & 0xFF];
	return TMP;
}

/* 0x129C24, the game reads up to 255 bytes: addi r9,r4,-1, done again at the end. netemu's own loop then takes them from r12. It
 * reads byte by byte, so what lies in video memory is fetched here, 8 bytes at a time */
MC_ENTRY(u64, ne_mc_read, (u64 ptr, u64 len, u64 card),
	"	std	4,112(1)\n	std	6,120(1)\n	std	7,128(1)\n	mr	3,12\n	mr	5,27\n",
	"	mr	12,3\n	ld	4,112(1)\n	ld	6,120(1)\n	ld	7,128(1)\n	addi	9,4,-1\n")
{
	u64 off = ptr - card, i, a, v = 0;

	if (off + len <= LOW)
		return ptr;
	for (i = 0; i < len; i++, off++)
	{
		a = off < LOW ? card + off : UPPER(slot_of(card), off);
		if (!i || !(a & 7))
			v = *(volatile u64 *)(a & ~7ULL);
		*(volatile u8 *)(TMP + i) = v >> (56 - 8 * (a & 7));
	}
	return TMP;
}
