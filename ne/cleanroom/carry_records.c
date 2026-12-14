#define REC_TEXT	0x931798ULL
#define REC_DATA_RO	0x9317B0ULL
#define REC_DATA_RW	0x9317C8ULL
#define MAP_ENTRY2	0x931048ULL
#define RA_DATA_RW_EA	0x800000ULL
#define RA_DATA_RW_END	0x3200000ULL


/* ---- inside ne_net_init, right after the open call and its log line: */
	t8 = *(volatile u64 *)(REC_TEXT + 8);
	ro8 = *(volatile u64 *)(REC_DATA_RO + 8);
	rw8 = *(volatile u64 *)(REC_DATA_RW + 8);
	me8 = *(volatile u64 *)(MAP_ENTRY2 + 8);
	lr_log("net: records text %lx/%x ro %lx/%x rw %lx/%x, map2 ea %lx res %x\n",
		(unsigned long)t8, *(volatile u32 *)(REC_TEXT + 16), (unsigned long)ro8, *(volatile u32 *)(REC_DATA_RO + 16),
		(unsigned long)rw8, *(volatile u32 *)(REC_DATA_RW + 16), (unsigned long)me8, *(volatile u32 *)(MAP_ENTRY2 + 36));
	lr_log("net: records +0 %lx %lx %lx, G+472 %x\n", (unsigned long)*(volatile u64 *)REC_TEXT,
		(unsigned long)*(volatile u64 *)REC_DATA_RO, (unsigned long)*(volatile u64 *)REC_DATA_RW,
		*(volatile u32 *)(0x933F80ULL + 472));
	/* ne5 console (11-30): those records sit in whole 4 KB pages that read zero BEFORE our first open_iso, beside other
	 * recycled boot pages, while G (0x933f80) and usbd's state read live: boot-only data, reused. They say nothing about
	 * the mapping. lpar = ea rests on the mapper (RPN = EA) and on netemu's own DMA wrapper 0x160fc, which hands lv1
	 * the RA it gave the mapper (lr-f7). The block only has to lie inside ra_data_rw. */
	(void)t8;
	(void)ro8;
	(void)rw8;
