/* 12-16: a PS2 image that may be in parts on a mounted FAT32 drive: "X.iso" whole, or X.iso.0, X.iso.1 ... as the copy
 * writes it (ripcore.h rc_parts) when it is over 4 GiB. Everywhere else in Prism such a game is named by its whole,
 * "X.iso" (as the card reader names it, and as netemu's module wants it in iso=: it adds the numbers itself).
 * The rules are lr_fs.c split_open's, so nothing is listed that the module would refuse: at most 16 parts, none empty,
 * none a folder, every one but the last whole 2048-byte sectors, no gap. host/usbcopy_test.sh runs this file. */
#ifndef PRISM_APP_PS2PARTS_H
#define PRISM_APP_PS2PARTS_H
#include <ppu-types.h>

#define PS2P_MAX	16	/* LR_SPLIT_MAX, RC_PARTS_MAX */

typedef struct
{
	char path[256];
	u64 size, at;		/* at: where ps2p_read goes on */
	u64 part[PS2P_MAX];
	int parts;		/* 0 = one whole file */
	int cur;		/* the part that is open, -1 none */
	s32 fd;
	u64 pos;		/* the open file's own position */
} ps2p_t;

/* 1 = name is the first part of a split game (".iso.0" / ".bin.0", any case, not hidden): the whole's name into out */
int ps2p_first(const char *name, char *out, int n);
/* 0 = there, whole or as a readable set (size = all of it, parts 0 = whole); -1 = not there; -2 = a set that cannot be
 * read as one disc. Either pointer may be NULL */
int ps2p_stat(const char *path, u64 *size, int *parts);
int ps2p_open(ps2p_t *f, const char *path);			/* as ps2p_stat; -3 = it would not open */
int ps2p_pread(ps2p_t *f, u64 off, void *buf, u64 n, u64 *got);	/* 0 = read; *got < n only at the end */
int ps2p_read(ps2p_t *f, void *buf, u64 n, u64 *got);		/* the next n bytes */
void ps2p_close(ps2p_t *f);
#endif
