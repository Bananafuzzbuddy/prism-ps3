/* ne34 (12-10): headset levels in netemu's PS-button menu, as the E01's gxemu mv1 (opl/DESIGN.md "mv1").
 * re_notes/netemu_ps_menu_2026-12-09.md: the loader's ne_tr_pmkey (site 0x275a88, before the key dispatcher 0x2795b8)
 * and ne_tr_pmlabel (the footer drawer's 7 `bl 0x27e538`) call h_pmk / h_pml. On the top page (listener vtable
 * 0x949178, whose L1 / R1 / Left / Right slots are nops): L1 / R1 pick Mic / Chat / Game, Left / Right step 0..10
 * (8 = 1.0, 9 = 1.5x, 10 = 2x). The footer's battery label (ids 15 Charge Level, 16 Charging, 17 Charging Failed,
 * 19 Charge Complete) becomes "Mic 8" etc., drawn live through 0x27e4a8 (text cache keyed by the string).
 * The emulator main loop's thread; the levels are read by the USB paths (ne_pm_q12). */
#include "ne.h"
#include "ne_entry.h"
#include "ne_pm.h"
#include "ne_api.h"
#include "lr.h"

/* ne37: the levels are remembered in /dev_hdd0/tmp/prism_ne.lvl (16 bytes, pre-made: netemu's file API opens existing
 * files only; ne_bench.py stage makes it): "PMLV", mic, chat, game, selected. Read at setup, written when the menu
 * closes after a change (the footer label not drawn for PM_CLOSED dispatcher calls, ~0.5 s). */
#define PM_FILE		"/tmp/prism_ne.lvl"
#define PM_MAGIC	0x504D4C56u
#define PM_CLOSED	30

static const u16 pm_tab[11] = { 0, 512, 1024, 1536, 2048, 2560, 3072, 3584, 4096, 6144, 8192 };
static const char *const pm_name[NE_PM_N] = { "Mic", "Chat", "Game" };

volatile int ne_pm_q12[NE_PM_N] = { 4096, 4096, 4096 };
static int pm_lvl[NE_PM_N] = { 8, 8, 8 };
#define PMD __attribute__((section(".data")))	/* ne37: .bss was full, .data has room */
static int pm_sel PMD, pm_dirty PMD;
u32 ne_pm_saves PMD, ne_pm_loaded PMD;
static char pm_buf[16] PMD;
u32 ne_pm_keys PMD, ne_pm_labels PMD;	/* counters for the log */
u32 ne_pm_calls PMD, ne_pm_last_press PMD, ne_pm_last_rep PMD, ne_pm_or_press PMD;	/* ne35 diag */
u64 ne_pm_last_vt PMD, ne_pm_last_l PMD;
static u32 pm_label_call = 0x80000000u;	/* ne_pm_calls when the footer label was last drawn */

static void pm_text(void)
{
	const char *s = pm_name[pm_sel];
	int i = 0, v = pm_lvl[pm_sel];

	while (*s)
		pm_buf[i++] = *s++;
	pm_buf[i++] = ' ';
	if (v >= 10)
		pm_buf[i++] = '1', v -= 10, pm_buf[i++] = '0' + v;
	else
		pm_buf[i++] = '0' + v;
	pm_buf[i] = 0;
}

void h_pmk(u64 listener, u64 mgr, u64 press, u64 repeat)
{
	u32 p = (u32)press, k = p | (u32)repeat;
	int d = 0;

	(void)mgr;
	ne_pm_calls++;
	if (pm_dirty && ne_pm_calls - pm_label_call > PM_CLOSED)
		ne_pm_save();
	ne_pm_last_l = listener;
	ne_pm_last_press = p;
	ne_pm_last_rep = (u32)repeat;
	ne_pm_or_press |= p;
	if (listener)
		ne_pm_last_vt = *(volatile u64 *)listener;
	/* ne36: in game the open menu's listener is vtable 0x949a78, not the notes' 0x949178 (ne35 log): act only while our
	 * footer label is on screen (drawn within the last 4 dispatcher calls, one per frame), whatever the page class */
	if (ne_pm_calls - pm_label_call > 4)
		return;
	if (p & 0x800)			/* R1 */
		pm_sel = (pm_sel + 1) % NE_PM_N;
	else if (p & 0x400)		/* L1 */
		pm_sel = (pm_sel + NE_PM_N - 1) % NE_PM_N;
	else if (k & 0x20)		/* Right */
		d = 1;
	else if (k & 0x80)		/* Left */
		d = -1;
	else
		return;
	ne_pm_keys++;
	if (d)
	{
		int v = pm_lvl[pm_sel] + d;

		if (v < 0) v = 0;
		if (v > 10) v = 10;
		pm_lvl[pm_sel] = v;
		ne_pm_q12[pm_sel] = pm_tab[v];
	}
	pm_dirty = 1;
}

typedef u64 (*f_str)(u64, u64);
static const ne_fdesc d_draw_str = { NE_PM_DRAW_STR, NE_TOC };

u64 h_pml(u64 tm, u64 id)
{
	if (id != 15 && id != 16 && id != 17 && id != 19)
		return ~0ULL;
	ne_pm_labels++;
	pm_label_call = ne_pm_calls;
	pm_text();
	return ((f_str)(void *)&d_draw_str)(tm, (u64)(unsigned long)pm_buf);
}

void ne_pm_levels(int *lvl)
{
	int i;

	for (i = 0; i < NE_PM_N; i++)
		lvl[i] = pm_lvl[i];
}

void ne_pm_load(void)
{
	u8 b[16];
	int fd = ne_ufs_open(PM_FILE), i;

	if (fd < 0)
		return;
	if (ne_ufs_read(fd, 0, b, sizeof(b)) == (int)sizeof(b) &&
	    ((u32)b[0] << 24 | (u32)b[1] << 16 | (u32)b[2] << 8 | b[3]) == PM_MAGIC)
	{
		for (i = 0; i < NE_PM_N; i++)
		{
			pm_lvl[i] = b[4 + i] > 10 ? 8 : b[4 + i];
			ne_pm_q12[i] = pm_tab[pm_lvl[i]];
		}
		pm_sel = b[7] < NE_PM_N ? b[7] : 0;
		ne_pm_loaded = 1;
	}
	ne_ufs_close(fd);
	lr_log("ps menu: levels %s: mic %d chat %d game %d\n", ne_pm_loaded ? "remembered" : "default (no saved levels)",
	       pm_lvl[0], pm_lvl[1], pm_lvl[2]);
}

void ne_pm_save(void)
{
	u8 b[16] = { 'P', 'M', 'L', 'V' };
	int fd, i;

	pm_dirty = 0;
	for (i = 0; i < NE_PM_N; i++)
		b[4 + i] = (u8)pm_lvl[i];
	b[7] = (u8)pm_sel;
	fd = ne_ufs_open(PM_FILE);
	if (fd < 0)
		return;
	ne_ufs_write(fd, 0, b, sizeof(b));
	ne_ufs_close(fd);
	ne_pm_saves++;
}
