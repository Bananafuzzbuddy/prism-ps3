/* netemu_pad part A (MODULE_SPEC A3): the default pad table (0x30B8E4: 20 pairs source u16, target u16, then ffff ffff)
 * has no source 0x14 (button 13). Copy it, add 0x0014 -> 0x0062 (PS button), and point the default row's table pointer
 * (low word at 0x939698) at the copy. One 32-bit store; no code patch, no hook, no thread, no wait. The table bytes
 * are read from netemu's own memory at run time: nothing from the stock image is shipped. */
#include "ne.h"
#include "lr.h"
#include "ne_padps.h"

#define PS_ROW_END	0x939690ULL	/* default row: ffff ffff, then u64 pointer at 0x939694 */
#define PS_ROW_HI	0x939694ULL
#define PS_ROW_LO	0x939698ULL
#define PS_TAB		0x30B8E4ULL
#define PS_PAIRS	20
#define PS_SRC		0x0014u
#define PS_DST		0x0062u

#define PSD __attribute__((section(".data")))	/* .bss is full (ne_pm.c); .data has room and is below 4 GB */
static u16 ps_tab[2 * (PS_PAIRS + 2)] PSD __attribute__((aligned(8)));	/* 22 pairs-or-end = 88 bytes */
static int ps_on PSD;

static inline u32 rd32(u64 a) { return *(volatile u32 *)(uintptr_t)a; }
static inline u16 rd16(u64 a) { return *(volatile u16 *)(uintptr_t)a; }

#ifdef __powerpc__
#define SYNC() __asm__ volatile("sync" ::: "memory")
#else
#define SYNC() ((void)0)
#endif

int ne_padps_init(void)
{
	int i;
	u32 cur;

	if (ps_on)
	{
		lr_log("padps: already on\n");
		return 0;
	}
	cur = rd32(PS_ROW_LO);
	if (rd32(PS_ROW_END) != 0xFFFFFFFFu || rd32(PS_ROW_HI) != 0 || cur != (u32)PS_TAB)
		goto mismatch;
	for (i = 0; i < PS_PAIRS; i++)
	{
		u16 s = rd16(PS_TAB + 4 * i), t = rd16(PS_TAB + 4 * i + 2);

		if ((s == 0xFFFF && t == 0xFFFF) || s == PS_SRC || t == PS_DST)
			goto mismatch;
	}
	if (rd16(PS_TAB + 4 * PS_PAIRS) != 0xFFFF || rd16(PS_TAB + 4 * PS_PAIRS + 2) != 0xFFFF)
		goto mismatch;

	for (i = 0; i < 2 * PS_PAIRS; i++)
		ps_tab[i] = rd16(PS_TAB + 2 * i);
	ps_tab[2 * PS_PAIRS] = PS_SRC;
	ps_tab[2 * PS_PAIRS + 1] = PS_DST;
	ps_tab[2 * PS_PAIRS + 2] = 0xFFFF;
	ps_tab[2 * PS_PAIRS + 3] = 0xFFFF;
	if ((u64)(uintptr_t)ps_tab >> 32)
		goto mismatch;

	SYNC();
	*(volatile u32 *)(uintptr_t)PS_ROW_LO = (u32)(uintptr_t)ps_tab;
	SYNC();
	if (rd32(PS_ROW_LO) != (u32)(uintptr_t)ps_tab || rd32(PS_ROW_HI) != 0)
	{
		lr_log("padps: readback failed\n");
		return -1;
	}
	ps_on = 1;
	lr_log("padps: on\n");
	return 0;
mismatch:
	lr_log("padps: stock mismatch\n");
	return -1;
}
