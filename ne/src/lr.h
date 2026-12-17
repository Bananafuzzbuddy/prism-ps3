/* NE (netemu) build of the S36 "lr" interface: only what the forked lr_fs.c and the NE module
 * use. The gxemu/hwemu lr.h (lr/tree/ps2emu_stage2/prism/lr.h) is not included anywhere here. */
#ifndef PRISM_LR_H
#define PRISM_LR_H

#include "ne.h"

#define LR_VERSION	"2026-12-16-ne64dns"

/* error codes (0 = ok), the same numbers as S36 */
#define LR_E_STALL	(-2)
#define LR_E_TIMEOUT	(-3)
#define LR_E_XACT	(-4)
#define LR_E_STATE	(-5)
#define LR_E_SHORT	(-6)
#define LR_E_NOMEDIUM	(-7)
#define LR_E_NOFILE	(-8)
#define LR_E_NODEV	(-9)	/* NE: no storage device attached */
#define LR_E_SUBMIT	(-10)	/* NE: usbd refused the transfer */

/* ---- timebase (79.8 MHz on every PS3) */
#define LR_TB_PER_MS	79800ULL
u64  lr_tb(void);
void lr_mdelay(u32 ms);		/* sleeps in netemu's kernel (usleep), never spins */

/* ---- log */
#define LR_LOG_SZ	0x8000
#define LR_LOG_FILE	"/tmp/prism_ne.log"	/* must exist and be >= LR_LOG_SZ + LR_TAIL_SZ: written in place */
#define LR_TAIL_OFF	LR_LOG_SZ
#define LR_TAIL_SZ	0x100
int  lr_fmt(char *out, int size, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
int  lr_vfmt(char *out, int size, const char *fmt, va_list ap);
void lr_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void lr_log_flush(void);
void lr_log_tail(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* ---- block device (ne_msc.c). lr_dma is a plain buffer here: usbd copies through its own. */
#define LR_OFF_META	0x0000
#define LR_META_SZ	0x2000
#define LR_OFF_DATA	0x2000
#define LR_DATA_SZ	0x10000		/* 64 KB window for small and unaligned reads */
#define LR_DMA_SZ	(LR_OFF_DATA + LR_DATA_SZ)
#define LR_DIRECT_MIN	0x4000		/* reads of at least this many whole sectors skip the window */
extern u8 *lr_dma;
extern u32 lr_blk_count;
extern int lr_lun;
int  lr_blk_read(u32 lba, u32 n, u32 off);	/* n blocks into lr_dma + off */
int  lr_blk_read_to(u32 lba, u32 n, u8 *dst);	/* n blocks anywhere, any n */

/* ---- lr_fs.c */
#define LR_FS_VOLS	4
#define LR_SPLIT_MAX	16
#define LR_GAME_DIR	"/PS2ISO"
#define LR_GAME_DIR2	"/PS2PRISM"
#define LR_CAT_MAX	256
extern u8 lr_cat_more;
int  lr_fs_mount(void);
int  lr_fs_open(const char *path, u64 *size);
int  lr_file_read(u64 off, u8 *dst, u32 len);
void lr_fs_forget(void);
int  lr_fs_list(void);
const char *lr_fs_cat_name(u32 i);
void lr_fs_cat_rec(u32 i, u8 *out);
int  lr_fs_cat_open(u32 i, u64 *size, int quiet);
void lr_fs_cat_id(u32 i, const char *id, int kind);
u32  lr_le32(const u8 *p);

#endif
