#include "ne.h"
#include "ne_entry.h"
#include "ne_api.h"
#include "ne_libc.h"

static const ne_fdesc d_open = { NE_UFS_OPEN, NE_TOC };
static const ne_fdesc d_close = { NE_UFS_CLOSE, NE_TOC };
static const ne_fdesc d_read = { NE_UFS_READ, NE_TOC };
static const ne_fdesc d_write = { NE_UFS_WRITE, NE_TOC };
static const ne_fdesc d_fstat = { NE_UFS_FSTAT, NE_TOC };
static const ne_fdesc d_usleep = { NE_USLEEP, NE_TOC };
static const ne_fdesc d_reg = { NE_USBD_REGISTER_LDD, NE_TOC };
static const ne_fdesc d_xreg = { NE_USBD_REGISTER_XLDD, NE_TOC };
static const ne_fdesc d_scan = { NE_USBD_SCAN_DESC, NE_TOC };
static const ne_fdesc d_pipe = { NE_USBD_OPEN_PIPE, NE_TOC };
static const ne_fdesc d_ctrl = { NE_USBD_CTRL_XFER, NE_TOC };
static const ne_fdesc d_bulk = { NE_USBD_BULK_XFER, NE_TOC };
static const ne_fdesc d_intr = { NE_USBD_INTR_XFER, NE_TOC };
static const ne_fdesc d_iso = { NE_USBD_ISO_XFER, NE_TOC };
static const ne_fdesc d_close_pipe = { NE_USBD_CLOSE_PIPE, NE_TOC };

int ne_usbd_close_pipe(int pipe)
{
	return ((int (*)(int))(void *)&d_close_pipe)(pipe);
}

#define CALL(d, type)	((type)(void *)&(d))

int ne_ufs_open(const char *path)
{
	return CALL(d_open, int (*)(int, const char *))(0, path);
}

int ne_ufs_close(int fd)
{
	return CALL(d_close, int (*)(int))(fd);
}

int ne_ufs_read(int fd, u64 off, void *buf, u64 len)
{
	return CALL(d_read, int (*)(int, u64, void *, u64))(fd, off, buf, len);
}

int ne_ufs_write(int fd, u64 off, const void *buf, u64 len)
{
	return CALL(d_write, int (*)(int, u64, const void *, u64))(fd, off, buf, len);
}

s64 ne_ufs_size(int fd)
{
	u8 st[NE_STAT_BUF] __attribute__((aligned(8)));

	memset(st, 0, sizeof(st));
	if (CALL(d_fstat, int (*)(int, void *))(fd, st) < 0)
		return -1;
	return (s64)*(u64 *)(st + NE_STAT_SIZE_OFF);
}

void ne_usleep(u32 us)
{
	CALL(d_usleep, int (*)(u64))((u64)us);
}

int ne_usbd_register(const ne_ldd_ops *ops)
{
	return CALL(d_reg, int (*)(const ne_ldd_ops *))(ops);
}

int ne_usbd_register_extra(const ne_ldd_ops *ops)
{
	return CALL(d_xreg, int (*)(const ne_ldd_ops *))(ops);
}

const u8 *ne_usbd_scan(int dev, const u8 *prev, int type)
{
	return CALL(d_scan, const u8 *(*)(int, const u8 *, int))(dev, prev, type);
}

int ne_usbd_open_pipe(int dev, const u8 *ep)
{
	return CALL(d_pipe, int (*)(int, const u8 *))(dev, ep);
}

int ne_usbd_ctrl(int pipe, const ne_usb_req *req, void *buf, ne_usb_cb cb, void *arg)
{
	return CALL(d_ctrl, int (*)(int, const ne_usb_req *, void *, ne_usb_cb, void *))(pipe, req, buf, cb, arg);
}

int ne_usbd_bulk(int pipe, void *buf, int len, ne_usb_cb cb, void *arg)
{
	return CALL(d_bulk, int (*)(int, void *, int, ne_usb_cb, void *))(pipe, buf, len, cb, arg);
}

int ne_usbd_intr(int pipe, void *buf, int len, ne_usb_cb cb, void *arg)
{
	return CALL(d_intr, int (*)(int, void *, int, ne_usb_cb, void *))(pipe, buf, len, cb, arg);
}

int ne_usbd_iso(int pipe, ne_iso_req *req, ne_iso_cb cb, void *arg)
{
	return CALL(d_iso, int (*)(int, ne_iso_req *, ne_iso_cb, void *))(pipe, req, cb, arg);
}

const ne_ldr_info *ne_ldr;

/* Cobra's functions with the MODULE's toc in the descriptor: Cobra's wrapper hands the r2 it was
 * entered with back to the caller (ldr.c, cobra()). Filled by ne_api_init from the loader's table. */
static ne_fdesc my_cobra[NE_HOOKS];

void ne_api_init(const ne_ldr_info *info)
{
	u64 toc;
	int k;

	__asm__ volatile("mr %0,2" : "=r"(toc));
	ne_ldr = info;
	for (k = 0; k < NE_HOOKS; k++)
	{
		my_cobra[k].addr = ((const ne_fdesc *)info->cobra[k])->addr;
		my_cobra[k].toc = toc;
	}
}

#define COBRA(k)	((void *)&my_cobra[k])

int cobra_open_iso(int unk, char *path)
{
	return ((int (*)(int, char *))COBRA(NE_H_OPEN_ISO))(unk, path);
}

int cobra_fstat_iso(int fd, void *st)
{
	return ((int (*)(int, void *))COBRA(NE_H_FSTAT_ISO))(fd, st);
}

int cobra_read_iso_size(int fd, u64 off, void *out, u64 size)
{
	return ((int (*)(int, u64, void *, u64))COBRA(NE_H_READ_ISO_SIZE))(fd, off, out, size);
}

int cobra_cdvd_read(int fd, u64 lba, void *buf, u64 size)
{
	return ((int (*)(int, u64, void *, u64))COBRA(NE_H_CDVD_READ))(fd, lba, buf, size);
}
