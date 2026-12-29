/* PlayStation Prism NE module (/dev_hdd0/tmp/prism_ne.bin): PS2 games from a USB stick or
 * external drive while ps2_netemu runs. Loaded by the NE loader (ldr.c) at the first disc open.
 *
 * Driven by /dev_hdd0/tmp/prism_ne.cfg, text lines key=value (no file = do nothing at all):
 *   mode=off|probe|iso   probe: bring the device up, read the file system, time reads, LOG,
 *                               and let the mounted HDD title play as normal.
 *                        iso:   the same, then serve the file iso= as the disc instead of the
 *                               mounted title (the "carrier"); any failure leaves the carrier.
 *   iso=/PS2ISO/x.iso    the game on the device (FAT32 / exFAT, MBR / GPT, split .0/.1 too)
 *   carrier=TEXT         act only when Cobra's mounted path contains TEXT
 *   lun=N  wait=MS  test=MB  cmd=BLOCKS  depth=N  qcsw=0|1  poll=US  reopen=0|1
 * Log: /dev_hdd0/tmp/prism_ne.log (made by bench/ne_bench.py: 32 KB log + a 256-byte tail). */
#include "ne_pm.h"
#include "ne.h"
#include "ne_libc.h"
#include "ne_api.h"
#include "lr.h"
#include "ne_usb.h"
#include "ne_net.h"
#include "ne_limg.h"
#include "ne_dev9.h"
#include "ne_cht.h"
#include "ne_cheat.h"
#include "ne_usl.h"
#include "ne_lat.h"
#include "ne_fix.h"
#include "ne_usbh.h"
#include "ne_padps.h"
#include "ne_ns.h"
#include "ne_tcp.h"
#include "ne_hcprobe.h"
#include "ne_uhs.h"
#include "ne_dnsr.h"

#define CFG_FILE	"/tmp/prism_ne.cfg"
#define COBRA_CFG	"/tmp/cfg.bin"
#define MAX_RECOVER	3

extern u8 ne_reopen;

static struct
{
	int mode;		/* 0 off, 1 probe, 2 iso, 3 net (ne18: adapter + patches, no USB) */
	char iso[256];
	char carrier[256];	/* ne18: 64 -> 256, Prism writes the full mounted path */
	int lun;
	u32 wait_ms, test_mb;
	int udp, rx;
	u32 ip, rx_ms;
	u16 port;
	int diag, smap;
	int cht, scan;		/* ne16: cht=0 skips the patch file; scan=1 looks for strings in EE memory (diag) */
	char id[16];		/* the serial that picks the .cht section, when the disc's own is not readable */
	char peek[64];		/* EE addresses whose words the live line shows (diag), e.g. 1322414,36b1e8 */
	int cheats;		/* ne65cht: 1 = run the user's cheats (ne_cheat.c) */
	int video;		/* ne77vo: the picture size for the TV, 0 as before (ne_vout.c) */
} cfg = { 0, "", "", -1, 8000, 16, 0, 0, 0xC0A80002u, 3000, NE_UDP_PORT, 0, 0, 1, 0, "", "", 0 };   /* ip: a placeholder (192.168.0.2); cfg ip= sets the real one */

static int cfg_padps = 1;	/* netemu_pad: the PS-button fix is ON by default since ne58pad; padps=0 turns it off */
static char cobra_iso[0x700], cobra_mnt[0x100];	/* Cobra's /tmp/cfg.bin: the mounted path (at 1), the mount mark (0x702) */
static int carrier_bad;	/* ne18: carrier= longer than the field: never matches (dropping it would match every title) */
static int setup_done, usb_on, limg_done, dead, busy;
static int is_cd, is_raw;
static u64 usb_size;
static u32 saved_blocks;
static int ns_want;		/* ne66ns: cfg asks for net mode (ns= nsfile= nsip=, mode=iso) */
static u64 dead_tb;		/* ne66ns: when the network image went dead */

/* ne66ns: the USB speed test's 0x20000-byte buffer is also the ps3netsrv client's state (ne_tcp.h NS). Net mode and USB mode are exclusive:
 * the client runs only when ne_ns_active, and time_read() is reached only from the USB branch of setup() and refuses to run when it is. */
u8 ne_shared[NS_SCRATCH_SZ] __attribute__((aligned(128)));

/* the image source: the USB file, or the server's */
static int file_read(u64 off, u8 *dst, u32 len)
{
	return ne_ns_active ? ne_ns_read(off, dst, len) : lr_file_read(off, dst, len);
}

static struct
{
	u64 reads, bytes, tb, recov;
	u32 errs, max_us, logged;
} st;

/* ------------------------------------------------------------------ config */

static int to_int(const char *s)
{
	int v = 0, neg = 0;

	if (*s == '-')
	{
		neg = 1;
		s++;
	}
	while (*s >= '0' && *s <= '9')
		v = v * 10 + (*s++ - '0');
	return neg ? -v : v;
}

static u32 to_ip(const char *s)
{
	u32 ip = 0, part = 0;
	int dots = 0;

	for (; *s; s++)
	{
		if (*s == '.')
		{
			ip = (ip << 8) | (part & 255);
			part = 0;
			dots++;
		}
		else if (*s >= '0' && *s <= '9')
			part = part * 10 + (u32)(*s - '0');
		else
			break;
	}
	return dots == 3 ? (ip << 8) | (part & 255) : 0;
}

/* 11-30 console: usbd is brought up by netemu's BL2LNK thread at its own start, racing MECHA, whose first open_iso
 * runs this init; RegisterLdd (0x80df0) returns 0x80111002 until usbd's init has finished (lr-f7). Retry, sleeping. */
#define USBD_E_NOT_INIT	0x80111002u
#define USBD_WAIT_MS	3000
static u64 t_init;

static u32 ms_since(u64 t)
{
	return (u32)((lr_tb() - t) / LR_TB_PER_MS);
}

/* 11-30 diag (lr-f7): who zeroes netemu's 0x900000..0x9FFFFF page? G+472 (u64 0x934158), ra_text's record +0
 * (u64 0x931798, file value 0x300840) and the boot map count (u32 0x930f04), at three points; and a bitmap of the
 * 4 KB pages of seg 2's file image (0x821000..0xB20A00) that read all-zero at 16 sample points (tools/ne_diag.py
 * compares it with the file). Read-only. */
static void diag_words(const char *when, u64 g472, u64 rec0, u32 mapn)
{
	lr_log("diag: [%s] +%u ms G+472 %lx rec+0 %lx mapcount %x\n", when, ms_since(t_init), (unsigned long)g472,
		(unsigned long)rec0, mapn);
}

static void diag_now(const char *when)
{
	diag_words(when, *(volatile u64 *)0x934158ULL, *(volatile u64 *)0x931798ULL, *(volatile u32 *)0x930F04ULL);
}

static void diag_scan(void)
{
	static const char hx[] = "0123456789abcdef";
	char line[80];
	u64 a, page = 0x821000ULL, bits = 0;
	int i, n = 0, row = 0;

	for (; page < 0xB20A00ULL; page += 0x1000)
	{
		u64 or = 0;

		for (i = 0; i < 16; i++)
		{
			a = page + 0x100ULL * (u64)i;
			if (a + 8 <= 0xB20A00ULL)
				or |= *(volatile u64 *)a;
		}
		bits = (bits << 1) | (or == 0);
		if (++n == 64)
		{
			for (i = 0; i < 16; i++)
				line[i] = hx[(bits >> (60 - 4 * i)) & 15];
			line[16] = 0;
			lr_log("diag: zero pages %02d %s\n", row++, line);
			bits = 0;
			n = 0;
		}
	}
	if (n)
	{
		bits <<= 64 - n;
		for (i = 0; i < 16; i++)
			line[i] = hx[(bits >> (60 - 4 * i)) & 15];
		line[16] = 0;
		lr_log("diag: zero pages %02d %s (%d pages)\n", row, line, n);
	}
}

static void cfg_line(char *k, char *v)
{
	if (ne_usl_cfg(k, v))
		return;
	if (ne_usbh_cfg(k, v))		/* 12-04: hs = off | tone | pico (PS2_USB_DESIGN.md) */
		return;
	if (!strcmp(k, "mode"))
		cfg.mode = !strcmp(v, "iso") ? 2 : !strcmp(v, "probe") ? 1 : !strcmp(v, "net") ? 3 : 0;
	else if (!strcmp(k, "iso") && strlen(v) < sizeof(cfg.iso))
		strcpy(cfg.iso, v);
	else if (!strcmp(k, "carrier"))
	{
		carrier_bad = strlen(v) >= sizeof(cfg.carrier);
		if (!carrier_bad)
			strcpy(cfg.carrier, v);
	}
	else if (!strcmp(k, "lun"))
		cfg.lun = to_int(v);
	else if (!strcmp(k, "wait"))
		cfg.wait_ms = (u32)to_int(v);
	else if (!strcmp(k, "test"))
		cfg.test_mb = (u32)to_int(v);
	else if (!strcmp(k, "cmd"))
		ne_tuning.cmd_blocks = (u32)to_int(v);
	else if (!strcmp(k, "depth"))
		ne_tuning.depth = (u32)to_int(v);
	else if (!strcmp(k, "qcsw"))
		ne_tuning.queue_csw = (u8)to_int(v);
	else if (!strcmp(k, "poll"))
		ne_poll_us = (u32)to_int(v);
	else if (!strcmp(k, "reopen"))
		ne_reopen = (u8)to_int(v);
	else if (!strcmp(k, "udp"))
		cfg.udp = to_int(v);
	else if (!strcmp(k, "rx"))
		cfg.rx = to_int(v);
	else if (!strcmp(k, "rx_ms"))
		cfg.rx_ms = (u32)to_int(v);
	else if (!strcmp(k, "port"))
		cfg.port = (u16)to_int(v);
	else if (!strcmp(k, "ip") && to_ip(v))
		cfg.ip = to_ip(v);
	else if (!strcmp(k, "diag"))
		cfg.diag = to_int(v);
	else if (!strcmp(k, "smap"))
		cfg.smap = to_int(v);
	else if (!strcmp(k, "wifiprobe"))
		ne_net_wifiprobe = to_int(v);	/* ne49: read-only eurus command probe (ne_net.c) */
	else if (!strcmp(k, "cht"))
		cfg.cht = to_int(v);
	else if (!strcmp(k, "cheats"))
		cfg.cheats = to_int(v);
	else if (!strcmp(k, "lat"))
		NE_LAT->want = (u32)to_int(v);
	else if (!strcmp(k, "fix"))
		NE_FIX->want = (u32)to_int(v);
	else if (!strcmp(k, "video"))
		cfg.video = to_int(v);
	else if (!strcmp(k, "scan"))
		cfg.scan = to_int(v);
	else if (!strcmp(k, "usbhs"))
		ne_uhs_mode = (u32)to_int(v);
	else if (!strcmp(k, "hcprobe"))
		ne_hcprobe_on = (u32)to_int(v);
	else if (!strcmp(k, "padps"))
		cfg_padps = to_int(v);
	else if (!strcmp(k, "id") && strlen(v) < sizeof(cfg.id))
		strcpy(cfg.id, v);
	else if (!strcmp(k, "peek") && strlen(v) < sizeof(cfg.peek))
		strcpy(cfg.peek, v);
	else if (ne_dnsr_cfg(k, v))
		;
	else if (ne_ns_cfg(k, v))
		;
	else if (!strcmp(k, "dma"))
		ne_dev9_dma = to_int(v);
}

static int read_cfg(void)
{
	static char t[1024];
	char *p, *e;
	int fd = ne_ufs_open(CFG_FILE), n;

	if (fd < 0)
		return 0;
	memset(t, 0, sizeof(t));
	n = ne_ufs_read(fd, 0, t, sizeof(t) - 1);
	ne_ufs_close(fd);
	if (n <= 0)
		return 0;
	t[n] = 0;
	for (p = t; *p;)
	{
		char *eq;

		for (e = p; *e && *e != '\n' && *e != '\r'; e++)
			;
		if (*e)
			*e++ = 0;
		eq = p;
		while (*eq && *eq != '=')
			eq++;
		if (*p != '#' && *eq == '=')
		{
			*eq = 0;
			cfg_line(p, eq + 1);
		}
		p = e;
		while (*p == '\n' || *p == '\r')
			p++;
	}
	return 1;
}

static int has(const char *s, const char *sub)
{
	size_t n = strlen(sub);

	if (!n)
		return 1;
	for (; *s; s++)
		if (!strncmp(s, sub, n))
			return 1;
	return 0;
}

/* ------------------------------------------------------------------ the device */

static int disc_type(void)
{
	u8 pvd[0xB0];

	if (file_read(0x8000, pvd, sizeof(pvd)))
		return LR_E_STATE;
	if (pvd[0] == 1 && memcmp(pvd + 1, "CD001", 5) == 0)
	{
		/* Cobra's rule (S36 lr_card.c): root directory size 0x800 = CD */
		is_cd = (*(u32 *)(pvd + 0xAA) == 0x800);
		is_raw = 0;
	}
	else
	{
		is_cd = 1;
		is_raw = 1;
	}
	return 0;
}

static u32 le32(const u8 *p)
{
	return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24);
}

/* The disc's serial from SYSTEM.CNF's BOOT2 line ("cdrom0:\SLUS_212.43;1" -> "SLUS_212.43"), read from the image on
 * the stick: it picks the .cht section (ne16). 2048-byte images only; "" when it cannot be read. */
static void disc_serial(char *out, int n)
{
	static u8 b[0x1000];
	u32 lba, size, i, flba = 0, fsize = 0;
	char *p, *q;

	out[0] = 0;
	if (is_raw || file_read(0x8000, b, 0x800))
		return;
	lba = le32(b + 156 + 2);
	size = le32(b + 156 + 10);
	if (size > sizeof(b))
		size = sizeof(b);
	if (file_read((u64)lba * 0x800, b, size))
		return;
	for (i = 0; i + 33 < size;)
	{
		u32 len = b[i];

		if (!len)
		{
			i = (i / 0x800 + 1) * 0x800;
			continue;
		}
		if (b[i + 32] >= 10 && i + 43 <= size && !memcmp(b + i + 33, "SYSTEM.CNF", 10))
		{
			flba = le32(b + i + 2);
			fsize = le32(b + i + 10);
			break;
		}
		i += len;
	}
	if (!flba || !fsize)
		return;
	if (fsize > 0x7FF)
		fsize = 0x7FF;
	if (file_read((u64)flba * 0x800, b, 0x800))
		return;
	b[fsize] = 0;
	for (p = (char *)b; *p && strncmp(p, "BOOT2", 5); p++)
		;
	if (!*p)
		return;
	for (q = p; *q && *q != '\n' && *q != '\r'; q++)
		if (*q == '\\' || *q == ':')
			p = q + 1;
	for (q = p; *q && *q != ';' && *q != '\n' && *q != '\r' && *q != ' ' && q - p < n - 1; q++)
		;
	memcpy(out, p, q - p);
	out[q - p] = 0;
}

/* the volume on the current device / LUN: mount it and, when a file is named, open it */
static int try_here(int first)
{
	u64 size = 0;
	int r = lr_fs_mount();

	if (r)
		return r;
	if (!cfg.iso[0])
		return 0;
	r = lr_fs_open(cfg.iso, &size);
	if (r)
		return r;
	if (!first && size != usb_size)
	{
		lr_log("ne: %s is %lx bytes now, was %lx\n", cfg.iso, (unsigned long)size, (unsigned long)usb_size);
		return LR_E_STATE;
	}
	usb_size = size;
	return 0;
}

/* The device that held the file last time (/dev_hdd0/tmp/prism_ne.hint, pre-made by ne_bench.py stage; no file = no
 * hint): {"NEH1", vid, pid, lun}. A recovery bring-up prefers the device it was serving from. */
#define HINT_FILE	"/tmp/prism_ne.hint"
#define HINT_MAGIC	0x4E454831u
#define HINT_GRACE_MS	2000	/* ne17: the hint's device only, until this long after the FIRST device reaches us */
#define SETTLE_MS	500	/* ne17: then sticks only (no reader), until this long after the first device */
static struct
{
	u32 magic;
	u16 vid, pid;
	u8 lun, pad[7];
} hint;

static void hint_io(int write)
{
	int fd = ne_ufs_open(HINT_FILE);

	if (fd < 0)
		return;
	if (write)
		ne_ufs_write(fd, 0, &hint, sizeof(hint));
	else if (ne_ufs_read(fd, 0, &hint, sizeof(hint)) != (int)sizeof(hint) || hint.magic != HINT_MAGIC)
		hint.magic = 0;
	ne_ufs_close(fd);
}

/* 0 = the hint's device, 1 = a plain stick (SCSI subclass, not Sony's internal reader), 2 = the rest */
static int dev_prio(const ne_dev *d)
{
	if (hint.magic == HINT_MAGIC && d->vid == hint.vid && d->pid == hint.pid)
		return 0;
	return (d->subclass == 0x06 && d->vid != 0x054c) ? 1 : 2;
}

static void time_read(const char *what, u32 mb);

/* ne68uhs (usbhs step 2): the file is open on stick d / LUN l through the 1.1 path. usbhs=1: the DMA stage only.
 * usbhs=2: move the stick to our EHCI0 and check it there (same capacity, the volume mounts, the file has the same size).
 * Anything else: EHCI0 given back, and the stick is picked up again on OHCI0 (it re-attaches there). 0 = serving. */
static int uhs_switch(ne_dev *d, int l)
{
	u16 vid = d->vid, pid = d->pid;
	u32 blocks = lr_blk_count;
	u64 end;
	int r, k;

	if (ne_uhs_mode == 1)
	{
		ne_uhs_stage_a();
		return 0;
	}
	if (ne_uhs_mode < 2)
		return 0;
	r = ne_uhs_take(d);
	if (r == 0)
	{
		r = ne_msc_select(ne_uhs_dev, l, 20);
		if (r == 0 && lr_blk_count != blocks)
		{
			lr_log("uhs: %u blocks on EHCI0, %u on OHCI0: not the same stick\n", lr_blk_count, blocks);
			r = LR_E_STATE;
		}
		if (r == 0)
		{
			lr_fs_forget();
			r = try_here(0);
		}
		if (r == 0)
		{
			lr_log("ne: +%u ms: serving from EHCI0 (USB 2.0)\n", ms_since(t_init));
			time_read("uhs", 4);
			ne_uhs_log();
			return 0;
		}
		lr_log("uhs: the stick did not serve on EHCI0 (%d)\n", r);
		ne_uhs_log();
		ne_uhs_release("fall back to 1.1");
	}
	ne_msc_forget();
	lr_fs_forget();
	end = lr_tb() + 8000 * LR_TB_PER_MS;	/* inside netemu's disc window (about 27 s from the first open) */
	for (;;)
	{
		for (k = 0; k < NE_DEV_MAX; k++)
			if (ne_devs[k].used && ne_devs[k].alive && ne_devs[k].vid == vid && ne_devs[k].pid == pid)
				break;
		if (k < NE_DEV_MAX || (s64)(lr_tb() - end) > 0)
			break;
		lr_mdelay(50);
	}
	if (k == NE_DEV_MAX)
	{
		lr_log("uhs: the stick did not come back on OHCI0\n");
		return LR_E_NODEV;
	}
	r = ne_msc_select(&ne_devs[k], l, 20);
	if (r == 0)
		r = try_here(0);
	lr_log("ne: +%u ms: serving from OHCI0 (USB 1.1) again: %d\n", ms_since(t_init), r);
	return r;
}

static int try_device(ne_dev *d, int first)
{
	int lun, r = LR_E_NOMEDIUM, l0 = 0;

	if (hint.magic == HINT_MAGIC && d->vid == hint.vid && d->pid == hint.pid && hint.lun < 8)
		l0 = hint.lun;		/* the hinted LUN first, then the rest */
	for (lun = 0; lun < 8; lun++)
	{
		int l = lun == 0 ? l0 : (lun <= l0 ? lun - 1 : lun);

		if (cfg.lun >= 0 && l != cfg.lun)
			continue;
		r = ne_msc_select(d, l, first ? 20 : 10);
		if (r == LR_E_NOMEDIUM)
		{
			if (d->configured && l > d->maxlun && lun > l0)
				break;
			continue;
		}
		if (r)
		{
			lr_log("ne: device %x lun %d: %d, next device\n", d->dev, l, r);
			return r;
		}
		r = try_here(first);
		if (r == 0)
		{
			lr_log("ne: +%u ms: using device %x lun %d\n", ms_since(t_init), d->dev, l);
			ne_hcprobe_log();
			hint.magic = HINT_MAGIC;
			hint.vid = d->vid;
			hint.pid = d->pid;
			hint.lun = (u8)l;
			if (first && ne_uhs_mode && cfg.mode == 2)
				return uhs_switch(d, l);
			return 0;
		}
		lr_fs_forget();
	}
	return r == LR_E_NOMEDIUM ? LR_E_NOFILE : r;
}

/* 11-30 console (ne4): devices reach our LDD over SECONDS; a 1.5 s settle after each, 2 s per empty reader slot and an
 * attach-order search (the internal reader first) made setup ~20 s. Now each device is searched as it arrives, the
 * hint's first, plain sticks before the reader, and the search stops at the file.
 * ne17: ne5 waited for the hint's device for 5 s from the START of the wait, but on the console every device arrives
 * ~14 s in, so that had always run out and the reader (1.2 s, two cards) was searched before the hinted stick (ne16,
 * MGO). Now the windows run from the FIRST device's arrival: the hint's device only for HINT_GRACE_MS, sticks only
 * until SETTLE_MS, then any. */
static int bring_up(int first)
{
	u32 wait = first ? cfg.wait_ms : 3000, tried[NE_DEV_MAX];
	u64 t0 = lr_tb(), end = t0 + (u64)wait * LR_TB_PER_MS, t_first = 0;
	int ntried = 0, k, j, r = LR_E_NODEV, best, ucount = -2, uc, nseen = 0, hint_tried = 0;

	for (;;)
	{
		ne_dev *d = NULL, *c;
		int maxp = 2;

		for (k = nseen; (c = ne_dev_nth(k)) != NULL; k++)
		{
			if (!t_first)
				t_first = lr_tb();
			lr_log("ne: +%u ms: offered %x %04x:%04x subclass %02x\n", ms_since(t_init), c->dev, c->vid, c->pid,
				c->subclass);
		}
		nseen = k;
		if (first && t_first && hint.magic == HINT_MAGIC && !hint_tried && ms_since(t_first) < HINT_GRACE_MS)
			maxp = 0;
		else if (first && t_first && ms_since(t_first) < SETTLE_MS)
			maxp = 1;

		for (best = 99, k = 0; (c = ne_dev_nth(k)) != NULL; k++)
		{
			int p = dev_prio(c), seen = 0;

			for (j = 0; j < ntried; j++)
				seen |= tried[j] == c->seq;
			if (seen || p > maxp)
				continue;
			if (p < best)
			{
				best = p;
				d = c;
			}
		}
		if (!d)
		{
			/* ne5 console: the first device reached our probe 14 s after RegisterLdd. When does usbd itself see
			 * them (lr-f7: hub port sequencing, or the offering)? Log its own count whenever it changes. */
			uc = ne_usb_dev_count();
			if (uc != ucount)
			{
				ucount = uc;
				lr_log("usb: +%u ms: usbd has %d device(s)\n", ms_since(t_init), uc);
			}
			if ((s64)(lr_tb() - end) > 0)
				break;
			lr_mdelay(50);
			continue;
		}
		if (ntried < NE_DEV_MAX)
			tried[ntried++] = d->seq;
		if (best == 0)
			hint_tried = 1;
		lr_log("ne: +%u ms: device %x %04x:%04x subclass %02x prio %d\n", ms_since(t_init), d->dev, d->vid, d->pid,
			d->subclass, best);
		r = try_device(d, first);
		if (r == 0)
		{
			if (first)
				hint_io(1);
			return 0;
		}
	}
	lr_log("ne: +%u ms: %s after %u ms (%d device(s) tried)\n", ms_since(t_init),
		ntried ? "the file is on none of them" : "no storage device attached", wait, ntried);
	return ntried ? (r ? r : LR_E_NOFILE) : LR_E_NODEV;
}

/* Time `mb` MB of the open file (or of raw blocks from the middle of the medium when there is
 * no file) under the current tuning. Real data on purpose: S36 G1V measured blank card space
 * reading 2.7x faster than data. */
static void time_read(const char *what, u32 mb)
{
	u8 *buf = ne_shared;
	u64 t0 = lr_tb(), done = 0, want = (u64)mb << 20, off = 0;
	int r = 0;
	u32 lba = lr_blk_count / 2;

	if (ne_ns_active)
		return;		/* the scratch is the network client's */

	if (usb_size && want > usb_size)
		want = usb_size & ~(u64)0x3FFFF;
	while (done < want)
	{
		if (usb_size)
			r = lr_file_read(off, buf, NS_SCRATCH_SZ);
		else
			r = lr_blk_read_to(lba, NS_SCRATCH_SZ / 512, buf);
		if (r)
			break;
		done += NS_SCRATCH_SZ;
		off += NS_SCRATCH_SZ;
		lba += NS_SCRATCH_SZ / 512;
	}
	t0 = lr_tb() - t0;
	{
		u64 us = t0 * 1000 / LR_TB_PER_MS;
		u32 kbs = us ? (u32)(done * 1000000 / us / 1024) : 0;

		lr_log("speed: %s cmd %u depth %u qcsw %u: %lu KB in %lu ms = %u.%02u MB/s (r %d, waits %u polls %u errs %u)\n",
			what, ne_tuning.cmd_blocks, ne_tuning.depth, ne_tuning.queue_csw, (unsigned long)(done >> 10),
			(unsigned long)(us / 1000), kbs / 1024, (kbs % 1024) * 100 / 1024, r, ne_xs.waits, ne_xs.polls,
			ne_xs.errors);
	}
}

static void speed_matrix(void)
{
	static const u32 m[][3] = { { 128, 1, 0 }, { 128, 1, 1 }, { 256, 2, 1 }, { 64, 1, 1 }, { 32, 1, 1 } };
	ne_tune keep = ne_tuning;
	u32 i;

	for (i = 0; i < sizeof(m) / sizeof(m[0]); i++)
	{
		ne_tuning.cmd_blocks = m[i][0];
		ne_tuning.depth = m[i][1];
		ne_tuning.queue_csw = (u8)m[i][2];
		time_read(usb_size ? "file" : "raw", cfg.test_mb);
	}
	ne_tuning = keep;
	time_read(usb_size ? "file (cfg tuning)" : "raw (cfg tuning)", cfg.test_mb);
}

/* NO-G3a: what the LAN sends us for rx_ms (ARP / DHCP broadcasts are enough). Only with rx=1, which
 * the bench sets after a udp=1 run proved the DMA mapping by delivering our frames to the PC. */
static void rx_listen(void)
{
	static u8 f[NE_FRAME_MAX];
	u64 end;
	int r = ne_net_rx_start(), n, shown = 0;

	lr_log("net: rx start -> %d\n", r);
	if (r)
		return;
	end = lr_tb() + (u64)cfg.rx_ms * LR_TB_PER_MS;
	while ((s64)(lr_tb() - end) < 0)
	{
		n = ne_net_rx_poll(f, sizeof(f));
		if (n <= 0)
		{
			lr_mdelay(5);
			continue;
		}
		if (shown++ < 8)
			lr_log("net: rx %d bytes dst %02x%02x%02x%02x%02x%02x src %02x%02x%02x%02x%02x%02x type %02x%02x\n", n, f[0], f[1],
				f[2], f[3], f[4], f[5], f[6], f[7], f[8], f[9], f[10], f[11], f[12], f[13]);
	}
	lr_log("net: rx %u frames, %u errors in %u ms\n", ne_net.rx_frames, ne_net.rx_err, cfg.rx_ms);
}

static void setup(char *path)
{
	/* cobra_iso / cobra_mnt: file scope since ne18 (ne_mod_init reads the title too; .bss has ~600 bytes spare) */
	int fd, r, mounting = 0;
	u8 b = 0;

	/* What Cobra is about to mount, read before Cobra's own open_iso clears the "mount" mark */
	memset(cobra_iso, 0, sizeof(cobra_iso));
	memset(cobra_mnt, 0, sizeof(cobra_mnt));
	fd = ne_ufs_open(COBRA_CFG);
	if (fd >= 0)
	{
		ne_ufs_read(fd, 0, &b, 1);
		ne_ufs_read(fd, 1, cobra_iso, sizeof(cobra_iso) - 1);
		ne_ufs_read(fd, 0x702, cobra_mnt, 0xf0);
		ne_ufs_close(fd);
		mounting = has(cobra_mnt, "mount") || has(path, "--COBRA--");
	}
	lr_log("ne: open_iso path [%s]; cfg.bin %d cd %d mount %d iso [%s]\n", path, fd >= 0, b & 1, mounting, cobra_iso);
	ne_pm_load();	/* ne37: the menu's remembered headset levels */

	/* ne18: not mounting an ISO (a PS2 Classic, a stale cfg.bin): no USB wait (the old probe fallback waited for
	 * a device on every such launch), nothing served, no patches. The carrier itself was checked at init. */
	if (!mounting)
	{
		lr_log("ne: Cobra is not mounting an ISO this time; nothing taken\n");
		cfg.mode = 0;
		lr_log_flush();
		return;
	}
	/* ne77vo: only here is it certain that the cfg is for the game being started. Before the USB wait, so that the TV changes its mode once, early */
	NE_CARD_LOG->vout = cfg.video >= 1 && cfg.video <= 4 ? cfg.video : 0;
	/* ne18 mode net: an HDD game Prism started with online on. The adapter came up at init; USB is never
	 * touched; the patches come from the serial Prism wrote (id=), since the disc is Cobra's, not ours. */
	if (cfg.mode == 3)
	{
		static char nserial[16];

		strcpy(nserial, cfg.id);
		if (cfg.cht)
			ne_cht_load(nserial, cfg.peek, cfg.scan);
		if (cfg.cheats)
			ne_cheat_load(nserial);
		ne_fix_setup();
		ne_lat_setup();
		lr_log("ne: setup done (mode net), init +%u ms\n", ms_since(t_init));
		lr_log_flush();
		return;
	}

	if (ne_ns_active)
	{
		/* ne66ns: the image is on a ps3netsrv server; USB is never touched */
		r = ne_ns_open(&usb_size);
		if (r)
			ne_ns_stop();
	}
	else
	{
	hint_io(0);
	if (hint.magic == HINT_MAGIC)
		lr_log("ne: hint: last time %04x:%04x lun %u\n", hint.vid, hint.pid, hint.lun);
	r = bring_up(1);
	ne_usb_log_probes();
	ne_usb_log_table("after the wait");
	lr_log("ne: bring-up %d, %u blocks, lun %d, file %s size %lx\n", r, lr_blk_count, lr_lun, cfg.iso[0] ? cfg.iso : "-",
		(unsigned long)usb_size);
	}
	if (r == 0 && usb_size && disc_type())
		r = LR_E_STATE;
	if (r == 0 && usb_size)
		lr_log("ne: disc type cd %d raw %d\n", is_cd, is_raw);

	if (r == 0 && cfg.test_mb && !ne_ns_active)
		speed_matrix();
	if (cfg.rx && ne_net.up)
		rx_listen();
	if (r == 0 && cfg.mode == 2 && usb_size)
	{
		saved_blocks = lr_blk_count;
		usb_on = 1;
		lr_log("ne: SERVING %s from %s, %lx bytes, cd %d raw %d\n", ne_ns_active ? "the network image" : cfg.iso,
			ne_ns_active ? "ps3netsrv" : "USB", (unsigned long)usb_size, is_cd, is_raw);
	}
	else if (cfg.mode == 2)
		lr_log("ne: FAIL (%d): the carrier title plays instead\n", r);
	if (cfg.cht || cfg.cheats)
	{
		static char serial[16];

		if (cfg.id[0])
			strcpy(serial, cfg.id);
		else if (r == 0 && usb_size)
			disc_serial(serial, sizeof(serial));
		if (cfg.cht)
			ne_cht_load(serial, cfg.peek, cfg.scan);
		if (cfg.cheats)
			ne_cheat_load(serial);
	}
	ne_usl_report("at setup");
	ne_usbh_report("at setup");
	ne_fix_setup();
	ne_lat_setup();
	lr_log("ne: setup done, init +%u ms (netemu's SYS gives the disc ~26.9 s with NE's patch, 10 s stock)\n",
		ms_since(t_init));
	lr_log_flush();
}

/* ------------------------------------------------------------------ hooks */

int h_open_iso(int unk, char *path)
{
	if (cfg.mode && !setup_done)
	{
		setup_done = 1;
		setup(path);
	}
	return cobra_open_iso(unk, path);
}

int h_fstat_iso(int fd, void *stp)
{
	int r = cobra_fstat_iso(fd, stp);

	if (usb_on && r >= 0)
		*(u64 *)((u8 *)stp + NE_STAT_SIZE_OFF) = usb_size;
	return r;
}

int h_read_iso_size(int fd, u64 off, void *out, u64 size)
{
	if (usb_on)
	{
		*(u64 *)out = usb_size;
		return (int)size;
	}
	return cobra_read_iso_size(fd, off, out, size);
}

static int serve(u64 off, u8 *buf, u32 len)
{
	int r = file_read(off, buf, len), tries;

	for (tries = 0; r && tries < MAX_RECOVER; tries++)
	{
		st.errs++;
		if (st.errs <= 8 && !ne_ns_active)
			lr_log("ne: read off %lx len %x failed %d, bringing the device up again (%d)\n", (unsigned long)off, len, r,
				tries + 1);
		if (ne_ns_active)
		{
			u64 sz = 0;

			r = ne_ns_open(&sz);		/* reconnect, reopen */
			if (r == 0 && sz != usb_size)
			{
				lr_log("ne: the image is %lx bytes now, was %lx\n", (unsigned long)sz, (unsigned long)usb_size);
				r = LR_E_STATE;
				break;
			}
			if (r == 0)
			{
				st.recov++;
				r = ne_ns_read(off, buf, len);
			}
			continue;
		}
		lr_fs_forget();
		r = bring_up(0);
		if (r == 0 && lr_blk_count != saved_blocks)
		{
			lr_log("ne: a different medium came back (%u blocks, was %u)\n", lr_blk_count, saved_blocks);
			r = LR_E_STATE;
			break;
		}
		if (r == 0)
		{
			st.recov++;
			r = lr_file_read(off, buf, len);
		}
	}
	if (tries)
	{
		lr_log("ne: recovery at off %lx: %s after %d bring-up(s)\n", (unsigned long)off, r ? "FAILED" : "ok", tries);
		lr_log_flush();
	}
	return r;
}

/* ne16: netemu's JIT translator, right before netemu's own EE patcher (the loader's ne_tr_jit, site 0x17f148). SYS's
 * thread, under the JIT's lock: ne_cht_jit only reads and writes EE memory and counters. */
void h_jit(u64 pc)
{
	ne_cht_jit(pc);
}

/* ne65bt (MODULE_SPEC B4): the loader's ne_tr_padreg (body in ne_btpad.c, it has no log) leaves what it did in the slots; one line, once. State 1 (no pad
 * file) and state 0 (not run yet) log nothing. Never an address, a key or file bytes: only counts, reason names and the stores' result codes. */

static void pads_report(void)
{
	static const char *const why[] = { "?", "short", "magic", "reserved", "count", "length", "crc", "addr_mismatch", "addr_zero", "dup",
		"key_unused", "native_id", "desc_len", "fstat", "read" };
	volatile ne_slots *s = (volatile ne_slots *)NE_SLOTS;
	u32 st = s->pst, n, i;
	char line[96];
	int o;

	if (s->plog || st < 2)
		return;
	s->plog = 1;
	if (st == 2)
	{
		u32 r = s->preason;

		lr_log("pads: file refused (%s)\n", why[r < sizeof(why) / sizeof(why[0]) ? r : 0]);
		lr_log_flush();
		return;
	}
	n = s->ppads > 4 ? 4 : s->ppads;
	o = lr_fmt(line, sizeof(line), "pads: %u in the file, results", n);
	for (i = 0; i < n && o > 0 && o < 70; i++)
	{
		int k = s->pkey[i], r = s->prec[i];

		if (r == NE_PAD_NOCALL)
			o += lr_fmt(line + o, sizeof(line) - o, " %d/-", k);
		else
			o += lr_fmt(line + o, sizeof(line) - o, " %d/%d", k, r);
	}
	lr_log("%s, scrubbed %u/%u\n", line, s->pscrub & 0xFFFF, s->pscrub >> 16);
	lr_log_flush();
}

/* ne75mc: the memory cards (ne_card.c leaves its numbers in NE_CARD_LOG): a line when a card was loaded or its upper part saved, at most 60 */
static void ne_card_report(void)
{
	volatile ne_card_log *l = NE_CARD_LOG;
	u32 s;

	for (s = 0; s < 2; s++)
	{
		volatile ne_card_stat *c = &l->card[s];
		u32 n = c->loads + c->saves + c->fails;

		if (n == c->logged || l->lines >= 60)
			continue;
		c->logged = n;
		l->lines++;
		if (c->kind == 2)
			lr_log("card %u: 32 MB, upper part read in %u ms; %u saves, %u upper blocks, last %u ms, %u failed\n", s + 1, c->load_ms, c->saves,
			       c->blocks, c->save_ms, c->fails);
		else
			lr_log("card %u: %s\n", s + 1, c->kind == 3 ? "32 MB, upper part NOT readable, slot left empty" : "8 MB");
		lr_log_flush();
	}
}

/* ne77vo: the picture size for the TV (ne_vout.c): one line once the display thread has used the choice, or could not */
static void ne_video_report(void)
{
	static const char name[4][8] = { "native", "720p", "1080i", "1080p" };
	volatile ne_card_log *l = NE_CARD_LOG;

	if (l->vseen != 2)
		return;
	l->vseen = 3;
	lr_log("video: %s wanted, sent %ux%u (mode %u), the PS3 allows %x\n", name[(l->vout - 1) & 3], *(volatile u32 *)0xB28B10ULL, *(volatile u32 *)0xB28B14ULL,
	       *(volatile u32 *)0x306F38CULL, *(volatile u32 *)0xB4611CULL);		/* the mode is a number of 8 bytes at 0x306F388 */
	lr_log_flush();
}

int h_cdvd_read(int fd, u64 lba, void *bufp, u64 size)
{
	u8 *buf = bufp;
	u64 t0;
	u32 us;
	int r;

	ne_dev9_arm();
	ne_cht_report();
	pads_report();
	ne_card_report();
	ne_video_report();
	ne_cheat_report();
	ne_dev9_poll();
	if (!usb_on)
		return cobra_cdvd_read(fd, lba, bufp, size);

	if (!limg_done)
	{
		/* the image header netemu reads first (ne_limg.c, clean-room ne55rel) */
		limg_done = 1;
		ne_limg_header(buf, (u32)size, usb_size, is_cd, is_raw);
		lr_log("ne: LIMG %08x %08x %08x %08x (size %lx)\n", *(u32 *)&buf[0], *(u32 *)&buf[4], *(u32 *)&buf[8],
			*(u32 *)&buf[12], (unsigned long)size);
		if (cfg.diag)
			diag_now("first cdvd_read");
		lr_log_flush();		/* 11-30: a clean run never flushed these lines */
		return (int)size;
	}

	if (is_cd && !is_raw)
		lba = lba - 0x18;	/* a 2048-byte-sector CD image: netemu addresses it 0x18 sectors ahead */

	while (__sync_lock_test_and_set(&busy, 1))
		ne_usleep(100);

	st.reads++;
	st.bytes += size;
	if (dead && ne_ns_active && (s64)(lr_tb() - dead_tb) >= 2000 * (s64)LR_TB_PER_MS)
	{
		/* ne66ns: a network image can come back: one reconnect try per 2 s while dead */
		u64 sz = 0;

		dead_tb = lr_tb();
		if (ne_ns_open(&sz) == 0 && sz == usb_size)
		{
			dead = 0;
			lr_log("ne: the network image is back\n");
			lr_log_flush();
		}
	}
	if (dead)
	{
		memset(buf, 0, size);
		__sync_lock_release(&busy);
		return (int)size;
	}

	t0 = lr_tb();
	r = serve(lba, buf, (u32)size);
	t0 = lr_tb() - t0;
	us = (u32)(t0 * 1000 / LR_TB_PER_MS);
	st.tb += t0;
	if (us > st.max_us)
		st.max_us = us;
	if (st.logged < 12)
	{
		st.logged++;
		lr_log("ne: read %lx +%lx %u us\n", (unsigned long)lba, (unsigned long)size, us);
		if (st.logged == 12)
			lr_log_flush();
	}

	if (r)
	{
		dead = 1;
		dead_tb = lr_tb();
		memset(buf, 0, size);
		lr_log("ne: DEAD after read off %lx (%d); serving zeroes\n", (unsigned long)lba, r);
		lr_log_flush();
	}
	else if ((st.reads & 1023) == 0)
	{
		ne_dev9_log();
		u64 ms = st.tb / LR_TB_PER_MS;

		lr_log_tail("stat: reads %lu MB %lu ms-in-reads %lu max %u us errs %u recov %lu cmds %u recovers %u timeouts %u\n",
			(unsigned long)st.reads, (unsigned long)(st.bytes >> 20), (unsigned long)ms, st.max_us, st.errs,
			(unsigned long)st.recov, ne_msc_cmds, ne_msc_recovers, ne_xs.timeouts);
	}
	__sync_lock_release(&busy);
	return (int)size;
}

/* ------------------------------------------------------------------ init */

/* ne19 (12-03): Prism's direct start (lr/app_ne/src/ne_direct.h) needs the start file AS COBRA WROTE IT. netemu
 * rewrites sectors 0 and 2 of ps2bootparam.dat during a run (the slim, 12-03: after MGS the Cobra mark and every
 * setting in sector 0 were gone and sector 1 was intact, while this module's own log of the same start showed
 * netemu opening "/game/--COBRA--/..."), so Prism cannot read it after a game. It is copied here, at init, before
 * netemu's main code runs, into a file Prism made at the same size (the module creates no files). The log says
 * sizes, the write return and whether the mark was there; never a value: the file holds the Wi-Fi key and the
 * pad pairings. cobra_iso is the bounce buffer: it is free from the carrier check until setup() clears it. */
#define BOOT_SRC	"/tmp/game/ps2bootparam.dat"
#define BOOT_DST	"/tmp/prism_ne_boot.dat"
#define BOOT_SZ		0x26F4
#define BOOT_CHUNK	0x400	/* two sectors; <= sizeof(cobra_iso) */

static void boot_copy(void)
{
	int src = ne_ufs_open(BOOT_SRC), dst, rd = 0, wr = 0, mark = -1;
	s64 ns, nd;
	u32 off, n = 0;
	u64 t = lr_tb();

	if (src < 0)
	{
		lr_log("ne: boot copy: no %s\n", BOOT_SRC);
		return;
	}
	dst = ne_ufs_open(BOOT_DST);
	if (dst < 0)
	{
		ne_ufs_close(src);
		lr_log("ne: boot copy: no %s (Prism makes it)\n", BOOT_DST);
		return;
	}
	ns = ne_ufs_size(src);
	nd = ne_ufs_size(dst);
	if (ns == BOOT_SZ && nd == BOOT_SZ)
		for (off = 0; off < BOOT_SZ; off += n)
		{
			n = BOOT_SZ - off < BOOT_CHUNK ? BOOT_SZ - off : BOOT_CHUNK;
			rd = ne_ufs_read(src, off, cobra_iso, n);
			if (rd != (int)n)
				break;
			if (!off)
				mark = !memcmp(cobra_iso + 0x0C, "--COBRA--", 10);
			wr = ne_ufs_write(dst, off, cobra_iso, n);
		}
	ne_ufs_close(dst);
	ne_ufs_close(src);
	if (ns != BOOT_SZ || nd != BOOT_SZ)
		lr_log("ne: boot copy: sizes %ld / %ld, need %d: not copied\n", (long)ns, (long)nd, BOOT_SZ);
	else
		lr_log("ne: boot copy: %s, last read %d write %d, Cobra mark %d, %u ms\n", rd == (int)n ? "copied" : "READ FAILED",
			rd, wr, mark, ms_since(t));
}

int ne_mod_init(const ne_ldr_info *info)
{
	int r;
	u32 tries = 0;
	u64 t;

	t_init = lr_tb();
	ne_api_init(info);
	{
		int have_cfg = read_cfg();

		/* ne58pad: the PS-button fix runs on EVERY start where the module loads: no cfg, mode off, a cfg for another title.
		 * Only padps=0 turns it off. It writes one word of netemu's own table pointer and nothing else (ne_padps.c) */
		if (cfg_padps)
			ne_padps_init();
		pads_report();	/* ne65bt: the loader may have run the pad registration before this module was loaded */
		ne_card_report();	/* ne75mc: the cards may have been loaded before this module was */
		if (!have_cfg || !cfg.mode)
			return 0;	/* loaded, but asked for nothing: every hook goes to Cobra */
	}
	/* ne18 (Prism): a cfg is for ONE title, named by carrier= (the full path Prism mounts). Any other launch
	 * (webMAN, the XMB, a PS2 Classic) with the cfg still on the HDD: nothing at all, not even the wait caps. */
	if (cfg.carrier[0] || carrier_bad)
	{
		int fd = ne_ufs_open(COBRA_CFG);

		memset(cobra_iso, 0, sizeof(cobra_iso));
		if (fd >= 0)
		{
			ne_ufs_read(fd, 1, cobra_iso, sizeof(cobra_iso) - 1);
			ne_ufs_close(fd);
		}
		if (carrier_bad || !has(cobra_iso, cfg.carrier))
		{
			lr_log("ne: " LR_VERSION ": cfg is for [%s]%s, this launch is [%s]: doing nothing\n", cfg.carrier,
				carrier_bad ? " (carrier= too long)" : "", cobra_iso);
			lr_log_flush();
			cfg.mode = 0;
			ne_usl_off();
			ne_usbh_off();
			return 0;
		}
	}
	lr_log("ne: " LR_VERSION " loader %u tries %lu mode %d iso [%s] carrier [%s] lun %d cmd %u depth %u qcsw %u poll %u\n",
		info->ldr_version, (unsigned long)info->tries, cfg.mode, cfg.iso, cfg.carrier, cfg.lun, ne_tuning.cmd_blocks,
		ne_tuning.depth, ne_tuning.queue_csw, ne_poll_us);
	ns_want = ne_ns_cfg_check(cfg.mode == 2);	/* ne66ns: after the carrier check; one log line when keys were given and it stays off */
	NE_LAT->taken = ns_want;	/* ne78lat: its list and the network client use the same memory */
	boot_copy();	/* ne19: only Prism's own launches reach here (the carrier check above) */
	/* 11-30: the first console run powered off with an all-zero log, and this function's only flush was at its end.
	 * Flushing here, before anything touches the network or USB, makes one line on the HDD prove that the SELF,
	 * the patched sites, the loader and the module load all worked. */
	lr_log("ne: init reached, flushing before net/usb\n");
	if (cfg.diag && info->ldr_version >= 4)
		diag_words("loader entry", info->diag[0], info->diag[1], (u32)info->diag[2]);
	if (cfg.diag)
	{
		diag_now("init");
		diag_scan();
	}
	lr_log_flush();
	if (cfg.udp || cfg.smap || ns_want)
	{
		lr_log("ne: net init -> %d\n", ne_net_init(cfg.ip, cfg.port));
		/* NO-G1b (11-30 night): the PS2 side's network adapter = ne_smap on gelic, with gelic's own MAC */
		if (cfg.smap && ne_net.up)
		{
			ne_dev9_live = cfg.udp;
			int ri = ne_net_rx_start();

			lr_log("ne: rx start -> %d, adapter -> %d\n", ri, ri ? -9 : ne_dev9_install(ne_net.mac));
			lr_log("dev9: timer 13 from MECHA -> %d (1 armed, -2 not on thread 0)\n", ne_dev9_arm());
			ne_dnsr_start();
		}
		if (ns_want)
			ns_want = ne_ns_start();
		if (ns_want && ne_ns_probe_wanted())
		{
			ne_ns_probe();
			ne_ns_stop();
			ns_want = 0;		/* from here on exactly as if no ns keys were given */
		}
		lr_log_flush();
	}
	/* 12-04: the PS2's USB port (hs=tone|pico). Independent of the adapter; its live line rides the adapter's timer 13,
	 * so a run that wants it uses smap=1 udp=1 */
	if (ne_usbh_on())
	{
		lr_log("usb: install -> %d\n", ne_usbh_install());
		lr_log_flush();
	}
	if ((cfg.mode == 3 || ns_want) && !ne_usbh_wants_usb())
	{
		lr_log("ne: mode net: no USB (init +%u ms)\n", ms_since(t_init));
		lr_log_flush();
		return 0;
	}
	/* 12-04: hs=pico in mode net registers NE's LDD too, so the Pico (1209:0001) is claimed; the game stays mode net */
	lr_log("ne: RegisterLdd ...\n");
	lr_log_flush();
	t = lr_tb();
	while ((u32)(r = ne_usb_register()) == USBD_E_NOT_INIT && ms_since(t) < USBD_WAIT_MS)
	{
		lr_mdelay(10);
		tries++;
	}
	lr_log("ne: RegisterLdd -> %x after %u ms, %u retries (init +%u ms)\n", r, ms_since(t), tries, ms_since(t_init));
	ne_usb_log_table("at register");
	if (r && cfg.mode != 3 && !ns_want)
		cfg.mode = 0;
	lr_log_flush();
	return 0;
}
