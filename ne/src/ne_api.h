/* netemu functions the module calls, each through a descriptor {address, netemu toc}. */
#ifndef PRISM_NE_API_H
#define PRISM_NE_API_H

#include "ne.h"

int  ne_ufs_open(const char *path);
int  ne_ufs_close(int fd);
int  ne_ufs_read(int fd, u64 off, void *buf, u64 len);
int  ne_ufs_write(int fd, u64 off, const void *buf, u64 len);
s64  ne_ufs_size(int fd);			/* fstat's st_size, or -1 */
void ne_usleep(u32 us);

int  ne_usbd_register(const ne_ldd_ops *ops);
int  ne_usbd_register_extra(const ne_ldd_ops *ops);	/* probe is int (int dev, u64 *itf_desc) */
const u8 *ne_usbd_scan(int dev, const u8 *prev, int type);
int  ne_usbd_open_pipe(int dev, const u8 *ep);
int  ne_usbd_ctrl(int pipe, const ne_usb_req *req, void *buf, ne_usb_cb cb, void *arg);
int  ne_usbd_bulk(int pipe, void *buf, int len, ne_usb_cb cb, void *arg);
int  ne_usbd_intr(int pipe, void *buf, int len, ne_usb_cb cb, void *arg);	/* 12-08: interrupt, <= 0x1000 */
int  ne_usbd_close_pipe(int pipe);
/* 12-09: isochronous. req: 32 bytes, kept by the caller until the callback; data: the caller's buffer, packet i at
 * offset sum(len[0..i-1]). cb(status, res, arg) on usbd's delivery thread: res has the same layout, len[i] = ACTUAL
 * bytes << 4 | condition code. */
typedef struct
{
	u64 data;		/* EA of the packets' buffer */
	int32_t frame;		/* >= 0; OHCI ignores it (ASAP) */
	int32_t count;		/* 1..8 packets */
	u16 len[8];		/* bytes << 4 (request), actual << 4 | cc (result) */
} ne_iso_req;
typedef void (*ne_iso_cb)(int status, const ne_iso_req *res, void *arg);
int  ne_usbd_iso(int pipe, ne_iso_req *req, ne_iso_cb cb, void *arg);

/* Cobra's own hooks, from the loader's info block */
extern const ne_ldr_info *ne_ldr;
void ne_api_init(const ne_ldr_info *info);	/* first thing ne_mod_init does */
int  cobra_open_iso(int unk, char *path);
int  cobra_fstat_iso(int fd, void *st);
int  cobra_read_iso_size(int fd, u64 off, void *out, u64 size);
int  cobra_cdvd_read(int fd, u64 lba, void *buf, u64 size);

#endif
