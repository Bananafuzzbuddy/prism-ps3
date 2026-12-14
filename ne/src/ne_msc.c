/* NE: Bulk-Only mass storage over netemu's usbd. The command layer follows S36's lr_usb.c
 * (same CBW/CSW rules, same SFF-8070i handling for the PS3's own reader, same LUN search);
 * the transport is usbd transfers instead of queue heads in the emulator's EHCI ring.
 *
 * READ(10) has a fast form (ne_tuning): the command block, every data piece (64 KB each, usbd's
 * limit) and the status read are queued without waiting in between, `depth` data pieces at a
 * time, so one READ costs one wait. Any failure in it drops to recovery (BOT reset, clear both
 * halts, re-open the bulk pipes) and ONE sequential retry. */
#include "ne.h"
#include "ne_libc.h"
#include "ne_api.h"
#include "lr.h"
#include "ne_usb.h"

ne_tune ne_tuning = { 128, 1, 1 };
ne_dev *ne_cur;
u8 *lr_dma;
u32 lr_blk_count;
int lr_lun = -1;
u32 ne_msc_cmds, ne_msc_recovers;
u8 ne_reopen = 1;

static u8 dma_buf[LR_DMA_SZ] __attribute__((aligned(128)));
static u8 cbw[32] __attribute__((aligned(16)));
static u8 csw[16] __attribute__((aligned(16)));
static u32 msc_tag = 0x50524E00;

#define T_CBW	2000
#define T_DATA	5000
#define T_CSW	5000

static void put_le32(u8 *p, u32 v)
{
	p[0] = (u8)v;
	p[1] = (u8)(v >> 8);
	p[2] = (u8)(v >> 16);
	p[3] = (u8)(v >> 24);
}

static void build_cbw(u32 lun, const u8 *cb, int cblen, u32 len)
{
	int i;

	memset(cbw, 0, sizeof(cbw));
	cbw[0] = 0x55;
	cbw[1] = 0x53;
	cbw[2] = 0x42;
	cbw[3] = 0x43;
	put_le32(cbw + 4, ++msc_tag);
	put_le32(cbw + 8, len);
	cbw[12] = len ? 0x80 : 0;
	cbw[13] = (u8)lun;
	cbw[14] = (u8)cblen;
	for (i = 0; i < cblen; i++)
		cbw[15 + i] = cb[i];
	if (ne_cur->subclass == 0x02 || ne_cur->subclass == 0x05)
	{
		/* ATAPI-style command sets (the PS3's own reader reports 05): 12-byte packets, the
		 * LUN repeated in byte 1 (S36 lr_usb.c) */
		cbw[14] = 12;
		cbw[16] = (u8)((cbw[16] & 0x1f) | (lun << 5));
	}
}

static int check_csw(int count)
{
	if (count < 13 || csw[0] != 0x55 || csw[1] != 0x53 || csw[2] != 0x42 || csw[3] != 0x53 ||
		memcmp(csw + 4, cbw + 4, 4) != 0)
	{
		lr_log("msc: bad status block (%d bytes) %02x%02x%02x%02x tag %02x%02x%02x%02x\n", count, csw[0], csw[1], csw[2],
			csw[3], csw[4], csw[5], csw[6], csw[7]);
		return LR_E_STATE;
	}
	if (csw[12] == 0)
		return 0;
	if (csw[12] == 1)
		return 1;
	return LR_E_STATE;	/* phase error */
}

static int clear_halt(u8 ep)
{
	return ne_ctrl(ne_cur, 0x02, 1, 0, ep, NULL, 0, NULL);
}

/* BOT reset recovery (BOT 1.0 5.3.4), then fresh bulk pipes so usbd's own idea of the data
 * toggle and any request still queued are dropped as well. */
int ne_msc_recover(void)
{
	ne_dev *d = ne_cur;
	int r, a, b;

	ne_msc_recovers++;
	if (!d || !d->alive)
		return LR_E_NODEV;
	r = ne_ctrl(d, 0x21, 0xFF, 0, d->iface, NULL, 0, NULL);
	lr_mdelay(10);
	a = clear_halt(d->ep_in);
	b = clear_halt(d->ep_out);
	if (ne_reopen)
	{
		ne_usbd_close_pipe(d->pipe_in);
		ne_usbd_close_pipe(d->pipe_out);
		d->pipe_in = ne_usbd_open_pipe(d->dev, d->ed_in);
		d->pipe_out = ne_usbd_open_pipe(d->dev, d->ed_out);
	}
	lr_log("msc: recovery %u: reset %d, halts %d %d, pipes %d %d\n", ne_msc_recovers, r, a, b, d->pipe_in, d->pipe_out);
	lr_log_flush();		/* rare, and a bench log must show it (M07, 11-29: it never reached the file) */
	if (d->pipe_in < 0 || d->pipe_out < 0)
	{
		d->alive = 0;
		return LR_E_STATE;
	}
	return r ? r : (a ? a : b);
}

/* One command, sequential. Data-in of exactly len bytes into buf (or none).
 * 0 = good status, 1 = the device failed the command, < 0 = transport. */
static int msc_cmd(u32 lun, const u8 *cb, int cblen, u8 *buf, u32 len)
{
	int r, count = 0, stalled = 0, tries;
	u32 done = 0;

	if (!ne_cur || !ne_cur->alive)
		return LR_E_NODEV;
	ne_msc_cmds++;
	build_cbw(lun, cb, cblen, len);
	r = ne_bulk(ne_cur, 0, cbw, 31, T_CBW, NULL);
	if (r)
		return r;

	while (done < len && !stalled)
	{
		u32 n = len - done;

		if (n > NE_BULK_MAX)
			n = NE_BULK_MAX;
		r = ne_bulk(ne_cur, 1, buf + done, (int)n, T_DATA, &count);
		if (r == LR_E_XACT)
		{
			/* the device had less, or nothing, to send: its status follows (BOT 6.7.2) */
			if (clear_halt(ne_cur->ep_in))
				return LR_E_XACT;
			stalled = 1;
			break;
		}
		if (r)
			return r;
		done += (u32)count;
		if ((u32)count < n)
			break;	/* short packet: the device ended the data stage */
	}

	memset(csw, 0, sizeof(csw));
	for (tries = 0;; tries++)
	{
		r = ne_bulk(ne_cur, 1, csw, 13, T_CSW, &count);
		if (r == LR_E_XACT && tries == 0)
		{
			if (clear_halt(ne_cur->ep_in))
				return LR_E_XACT;
			continue;
		}
		if (r)
			return r;
		break;
	}

	r = check_csw(count);
	if (r == 0 && (stalled || done < len))
		return 1;
	return r;
}

/* READ(10), queued. Returns as msc_cmd. */
static int read_fast(u32 lba, u32 n, u8 *dst)
{
	ne_xfer *xo = NULL, *xd[16], *xc = NULL;
	u32 len = n * 512, pieces = (len + NE_BULK_MAX - 1) / NE_BULK_MAX, sub = 0, fin = 0;
	u32 depth = ne_tuning.depth ? ne_tuning.depth : 1;
	u8 cb[10];
	int r = 0, count, bad = 0;

	if (pieces > 16)
		return LR_E_STATE;
	/* usbd bounces every transfer > 4 KB through ONE pool of three 64 KB buffers, shared with every other usbd
	 * client (rawdata area, 0x7B738; lr-f7 11-30). A fourth large piece in flight fails (0x8001100B) and costs a
	 * recovery. Two leaves one for everybody else. */
	if (depth > 2)
		depth = 2;
	memset(cb, 0, sizeof(cb));
	cb[0] = 0x28;
	cb[2] = (u8)(lba >> 24);
	cb[3] = (u8)(lba >> 16);
	cb[4] = (u8)(lba >> 8);
	cb[5] = (u8)lba;
	cb[7] = (u8)(n >> 8);
	cb[8] = (u8)n;
	ne_msc_cmds++;
	build_cbw((u32)lr_lun, cb, 10, len);
	memset(csw, 0, sizeof(csw));

	r = ne_bulk_start(ne_cur, 0, cbw, 31, &xo);
	if (r)
		return r;

	/* data pieces, at most `depth` in flight; the status read queued behind the last one */
	while (fin < pieces)
	{
		while (sub < pieces && sub - fin < depth)
		{
			u32 off = sub * NE_BULK_MAX, m = len - off;

			if (m > NE_BULK_MAX)
				m = NE_BULK_MAX;
			r = ne_bulk_start(ne_cur, 1, dst + off, (int)m, &xd[sub]);
			if (r)
			{
				bad = 1;
				break;
			}
			sub++;
			if (sub == pieces && ne_tuning.queue_csw)
			{
				r = ne_bulk_start(ne_cur, 1, csw, 13, &xc);
				if (r)
				{
					bad = 1;
					break;
				}
			}
		}
		if (bad)
			break;
		if (fin == 0)
		{
			r = ne_bulk_finish(xo, 31, T_CBW, NULL);
			xo = NULL;
			if (r)
			{
				bad = 1;
				break;
			}
		}
		{
			u32 m = len - fin * NE_BULK_MAX;

			if (m > NE_BULK_MAX)
				m = NE_BULK_MAX;
			r = ne_bulk_finish(xd[fin], (int)m, T_DATA, &count);
			xd[fin] = NULL;
			fin++;
			if (r)
			{
				bad = 1;
				break;
			}
		}
	}

	if (!bad)
	{
		if (!xc)
		{
			r = ne_bulk_start(ne_cur, 1, csw, 13, &xc);
			if (r)
				bad = 1;
		}
		if (!bad)
		{
			r = ne_bulk_finish(xc, -1, T_CSW, &count);
			xc = NULL;
			if (r)
				bad = 1;
			else
				return check_csw(count);
		}
	}

	/* Something failed with transfers possibly still queued: give each a short time to end
	 * (a slot that never ends stays taken), then recover. */
	if (xo)
		ne_bulk_finish(xo, -1, 50, NULL);
	while (fin < sub)
	{
		if (xd[fin])
			ne_bulk_finish(xd[fin], -1, 50, NULL);
		fin++;
	}
	if (xc)
		ne_bulk_finish(xc, -1, 50, NULL);
	lr_log("msc: queued READ lba %x n %u failed %d (result %x); recovering\n", lba, n, r, ne_xs.last_result);
	return r < 0 ? r : LR_E_XACT;
}

static int scsi_sense(u32 lun)
{
	u8 cb[10], *d = lr_dma + LR_OFF_META;
	int r;

	memset(cb, 0, sizeof(cb));
	cb[0] = 0x03;
	cb[4] = 18;
	r = msc_cmd(lun, cb, 6, d, 18);
	if (r < 0)
		return r;
	if (r)
		return 0x7fffff;
	return ((d[2] & 15) << 16) | (d[12] << 8) | d[13];
}

static int read_seq(u32 lba, u32 n, u8 *dst)
{
	u8 cb[10];

	memset(cb, 0, sizeof(cb));
	cb[0] = 0x28;
	cb[2] = (u8)(lba >> 24);
	cb[3] = (u8)(lba >> 16);
	cb[4] = (u8)(lba >> 8);
	cb[5] = (u8)lba;
	cb[7] = (u8)(n >> 8);
	cb[8] = (u8)n;
	return msc_cmd((u32)lr_lun, cb, 10, dst, n * 512);
}

/* n blocks at lba into dst, split into commands of ne_tuning.cmd_blocks. */
int lr_blk_read_to(u32 lba, u32 n, u8 *dst)
{
	u32 per = ne_tuning.cmd_blocks;

	if (per < 8)
		per = 8;
	if (per > 2048)
		per = 2048;
	if (lr_lun < 0 || !ne_cur || !n || lba >= lr_blk_count || n > lr_blk_count - lba)
		return LR_E_STATE;

	while (n)
	{
		u32 k = n > per ? per : n;
		int r = read_fast(lba, k, dst);

		if (r < 0)
		{
			ne_msc_recover();
			r = read_seq(lba, k, dst);
		}
		if (r > 0)
		{
			lr_log("msc: READ lba %x n %u failed, sense %06x\n", lba, k, scsi_sense((u32)lr_lun));
			return LR_E_STATE;
		}
		if (r < 0)
			return r;
		lba += k;
		n -= k;
		dst += (u64)k * 512;
	}
	return 0;
}

int lr_blk_read(u32 lba, u32 n, u32 off)
{
	if (off + (u64)n * 512 > LR_DMA_SZ)
		return LR_E_STATE;
	return lr_blk_read_to(lba, n, lr_dma + off);
}

static void inquiry(u32 lun)
{
	u8 cb[10], *d = lr_dma + LR_OFF_META;
	char vend[9], prod[17];
	int r, i;

	memset(cb, 0, sizeof(cb));
	cb[0] = 0x12;
	cb[4] = 36;
	r = msc_cmd(lun, cb, 6, d, 36);
	if (r)
	{
		lr_log("msc: lun %d INQUIRY %d\n", (int)lun, r);
		return;
	}
	for (i = 0; i < 8; i++)
		vend[i] = (d[8 + i] >= 32 && d[8 + i] < 127) ? (char)d[8 + i] : '?';
	vend[8] = 0;
	for (i = 0; i < 16; i++)
		prod[i] = (d[16 + i] >= 32 && d[16 + i] < 127) ? (char)d[16 + i] : '?';
	prod[16] = 0;
	lr_log("msc: lun %d type %02x rmb %02x [%s] [%s]\n", (int)lun, d[0], d[1], vend, prod);
}

void ne_msc_forget(void)
{
	lr_lun = -1;
	lr_blk_count = 0;
	ne_cur = NULL;
}

/* Wait until a storage device is attached (up to wait_ms), then while more keep arriving (each
 * arrival restarts settle_ms). Returns how many are attached. */
int ne_devs_wait(u32 wait_ms, u32 settle_ms)
{
	u64 end = lr_tb() + (u64)wait_ms * LR_TB_PER_MS;
	u32 seen;
	int n = 0, k;

	while (!ne_first_dev())
	{
		if ((s64)(lr_tb() - end) > 0)
		{
			lr_log("msc: no storage device attached after %u ms\n", wait_ms);
			return 0;
		}
		lr_mdelay(50);
	}
	seen = ne_dev_events;
	end = lr_tb() + (u64)settle_ms * LR_TB_PER_MS;
	while ((s64)(lr_tb() - end) < 0)
	{
		lr_mdelay(50);
		if (ne_dev_events != seen)
		{
			seen = ne_dev_events;
			end = lr_tb() + (u64)settle_ms * LR_TB_PER_MS;
		}
	}
	for (k = 0; k < NE_DEV_MAX; k++)
		if (ne_devs[k].used && ne_devs[k].alive)
			n++;
	return n;
}

/* The k-th attached device, in the order usbd attached them. */
ne_dev *ne_dev_nth(int k)
{
	ne_dev *pick = NULL;
	u32 after = 0;
	int i, j;

	for (j = 0; j <= k; j++)
	{
		pick = NULL;
		for (i = 0; i < NE_DEV_MAX; i++)
			if (ne_devs[i].used && ne_devs[i].alive && ne_devs[i].seq > after && (!pick || ne_devs[i].seq < pick->seq))
				pick = &ne_devs[i];
		if (!pick)
			return NULL;
		after = pick->seq;
	}
	return pick;
}

/* Make dev the current device (configured once) and lun the current LUN, if a 512-byte medium is
 * ready in it within rounds x 100 ms. LR_E_NOMEDIUM: no such LUN, or it stayed empty. */
int ne_msc_select(ne_dev *dev, int lun, int rounds)
{
	u8 *d = lr_dma ? lr_dma : (lr_dma = dma_buf);
	int r, round, last = -1, count, empty;

	d = lr_dma + LR_OFF_META;
	ne_msc_forget();
	if (!dev || !dev->alive)
		return LR_E_NODEV;
	ne_cur = dev;
	if (!dev->configured)
	{
		lr_log("msc: device %x vid %04x pid %04x usb %x subclass %02x ep %02x/%02x mps %u/%u pipes %d %d %d\n", dev->dev,
			dev->vid, dev->pid, dev->bcd_usb, dev->subclass, dev->ep_in, dev->ep_out, dev->mps_in, dev->mps_out,
			dev->pipe_ctrl, dev->pipe_in, dev->pipe_out);
		r = ne_ctrl(dev, 0x00, 9, dev->cfg, 0, NULL, 0, NULL);
		lr_log("msc: SET_CONFIGURATION %d -> %d\n", dev->cfg, r);
		if (r)
			return r;
		dev->configured = 1;
		d[0] = 0;
		r = ne_ctrl(dev, 0xA1, 0xFE, 0, dev->iface, d, 1, &count);
		dev->maxlun = (r == 0 && count == 1 && d[0] < 8) ? d[0] : 0;
		lr_log("msc: GET_MAX_LUN -> %d, max lun %d\n", r, dev->maxlun);
	}
	if (lun > dev->maxlun)
		return LR_E_NOMEDIUM;

	inquiry((u32)lun);
	for (round = 0, empty = 0; round < rounds; round++)
	{
		u8 cb[10];

		memset(cb, 0, sizeof(cb));
		r = msc_cmd((u32)lun, cb, 6, NULL, 0);
		if (r < 0)
			return r;
		if (r > 0)
		{
			int sn = scsi_sense((u32)lun);

			if (sn < 0)
				return sn;
			if (sn != last)
			{
				last = sn;
				lr_log("msc: dev %x lun %d not ready, sense %06x (round %d)\n", dev->dev, lun, sn, round);
			}
			/* 11-30 console: the E01's GL819 reader answered 02/3A (no medium) for each empty slot, and 20 rounds of
			 * 100 ms cost 2 s per slot. Three in a row = empty. A unit attention (06/xx) is retried at once. */
			if ((sn & 0xffff00) == 0x023a00 && ++empty >= 3)
				return LR_E_NOMEDIUM;
			if ((sn >> 16) != 6)
				lr_mdelay(100);
			continue;
		}
		memset(cb, 0, sizeof(cb));
		cb[0] = 0x25;
		r = msc_cmd((u32)lun, cb, 10, d, 8);
		if (r < 0)
			return r;
		if (r > 0)
		{
			lr_mdelay(100);
			continue;
		}
		{
			u32 lb = ((u32)d[0] << 24) | ((u32)d[1] << 16) | ((u32)d[2] << 8) | d[3];
			u32 bs = ((u32)d[4] << 24) | ((u32)d[5] << 16) | ((u32)d[6] << 8) | d[7];

			lr_log("msc: dev %x lun %d ready, %u blocks of %u (round %d)\n", dev->dev, lun, lb + 1, bs, round);
			if (bs != 512 || lb == 0xffffffff || lb < 64)
			{
				lr_log("msc: dev %x lun %d unsupported geometry (READ CAPACITY(16) and 4K sectors are not done)\n", dev->dev, lun);
				return LR_E_NOMEDIUM;
			}
			lr_lun = lun;
			lr_blk_count = lb + 1;
			return 0;
		}
	}
	return LR_E_NOMEDIUM;
}
