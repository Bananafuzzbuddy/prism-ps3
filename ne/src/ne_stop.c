/* ne_stop: see ne_stop.h. The request decode is ne_dev9.c's (ne16-ne19), moved here unchanged:
 * the request is the u64 at LS+0x2C090 (lo32 IOP address, hi32 size code: (hi & 3) + 1 bytes, 3 counted as 4);
 * write data = hi32 of the u64 at LS+0x2C098; a read stores its u32 at LS+0x2C098; non-zero = resume. */
#include "ne.h"
#include "ne_libc.h"
#include "lr.h"
#include "ne_stop.h"
#include "ne_dev9.h"		/* NE_STOP_SLOT_BOOT */

#define SLOT_STOP	0xB241C0ULL
#define LS_REQ		0x2C090ULL
#define LS_DATA		0x2C098ULL

typedef u64 (*f_stop)(u64 ls, u64 code);

static u64 orig_stop;			/* netemu's descriptor address from the slot */
static ne_stop_fn fns[NE_STOP_HANDLERS];
static volatile int nfns;

u64 ne_stop(u64 ls, u64 code)
{
	if (code == 1 || code == 2)
	{
		u64 rq = *(volatile u64 *)(ls + LS_REQ);
		u32 addr = (u32)rq, wdata = 0, rdata = 0;
		int w = (int)((rq >> 32) & 3) + 1, i, n = nfns;

		if (w == 3)
			w = 4;
		if (code == 2)
			wdata = (u32)(*(volatile u64 *)(ls + LS_DATA) >> 32);
		for (i = 0; i < n; i++)
			if (fns[i](addr, (int)code, w, wdata, &rdata))
			{
				if (code == 1)
					*(volatile u32 *)(ls + LS_DATA) = rdata;
				return 1;
			}
	}
	return ((f_stop)(void *)orig_stop)(ls, code);
}

int ne_stop_add(ne_stop_fn f)
{
	u64 cur = *(volatile u64 *)SLOT_STOP;

	if (nfns >= NE_STOP_HANDLERS)
		return -4;
	if (!orig_stop)
	{
		if (cur != NE_STOP_SLOT_BOOT)
		{
			lr_log("stop: slot holds %lx, not netemu's %lx; not taken\n", (unsigned long)cur,
				(unsigned long)NE_STOP_SLOT_BOOT);
			return -3;
		}
		orig_stop = cur;
	}
	fns[nfns] = f;
	__asm__ volatile("sync" ::: "memory");
	nfns = nfns + 1;
	if (cur != (u64)(void *)ne_stop)
	{
		*(volatile u64 *)SLOT_STOP = (u64)(void *)ne_stop;	/* our descriptor (module toc) */
		__asm__ volatile("sync" ::: "memory");
		lr_log("stop: slot %lx: %lx -> %lx\n", (unsigned long)SLOT_STOP, (unsigned long)orig_stop,
			(unsigned long)(u64)(void *)ne_stop);
	}
	return 0;
}
