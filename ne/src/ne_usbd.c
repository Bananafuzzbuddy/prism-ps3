/* NE: a mass-storage driver (LDD) inside netemu's own cellUsbd, and blocking transfers on top
 * of its callbacks.
 *
 * usbd calls probe / attach / detach on its USB thread, through the descriptors in ldd_ops.
 * attach only records the device and opens its pipes; it sends nothing. Every transfer is made
 * later, from the thread netemu reads its disc on (its HDD thread), which waits for usbd's
 * delivery thread to run the completion callback, sleeping in netemu's kernel between looks.
 *
 * Unknown until a console says (DESIGN.md "Open"): which non-zero result means STALL. Any
 * non-zero result is a failed transfer here, and its raw value is logged. */
#include "ne.h"
#include "ne_libc.h"
#include "ne_api.h"
#include "lr.h"
#include "ne_usb.h"
#include "ne_uhs.h"
#include "ne_hcprobe.h"

ne_dev ne_devs[NE_DEV_MAX];
volatile u32 ne_dev_events;
ne_xstats ne_xs;
u32 ne_poll_us = 20;

/* ------------------------------------------------------------------ the driver */

static const u8 *find_iface(int dev, const u8 **cfg_out)
{
	const u8 *d = ne_usbd_scan(dev, NULL, USB_DT_DEVICE), *c, *i;
	int n;

	if (!d)
		return NULL;
	c = ne_usbd_scan(dev, d, USB_DT_CONFIG);
	if (!c)
		return NULL;
	if (cfg_out)
		*cfg_out = c;
	i = c;
	for (n = 0; n < 32; n++)
	{
		i = ne_usbd_scan(dev, i, USB_DT_INTERFACE);
		if (!i)
			return NULL;
		/* bInterfaceClass 08 mass storage, alternate setting 0, Bulk-Only (50) with
		 * SCSI (06), SFF-8070i (05) or SFF-8020i / ATAPI (02) commands */
		if (i[5] == 0x08 && i[3] == 0 && i[7] == 0x50 && (i[6] == 0x06 || i[6] == 0x05 || i[6] == 0x02))
			return i;
	}
	return NULL;
}

/* 11-30 console (ne3): RegisterLdd succeeded, yet no device reached ldd_attach in 3 s. Record every probe usbd
 * makes (it calls from its own thread, so no lr_log here; setup() prints the table on MECHA). */
#define NPROBE	32
static struct
{
	int dev, result;
	u16 vid, pid;
	u8 dclass, iclass, isub, iproto;
} probes[NPROBE];
static volatile u32 nprobes;

/* ------------------------------------------------------------------ 12-04: the Pico mic source (PS2_USB_DESIGN.md 3.4)
 * A vendor-class test device (NE_PICO_VID / _PID) with one bulk IN endpoint streaming 48 kHz mono s16 LE. Claimed only
 * when ne_pico_enable() was called (hs=pico). Two transfers stay in flight: the first ones start at the end of attach
 * (usbd's USB thread, where OpenPipe already runs: re note sect. 8 b), each completion callback (usbd's delivery thread)
 * hands its bytes to the sink and resubmits. Never from netemu's HCD service, never a wait, never lr_log. */
#define PICO_XFER	512
#define PICO_ERR_RUN	16		/* failures in a row with no bytes that retire a slot: its device is gone */
/* 12-04 console run 2 (ne20, lr/netemu/BENCH.md):
 *  - short transfers ended in an error code and ne20 dropped their bytes: bytes are now data whatever the result;
 *  - a re-plugged Pico came with no detach for the old one: the old pipe failed every request at once (~1000/s, resubmitted
 *    forever) and the new Pico was refused as "one already alive". Now a run of PICO_ERR_RUN failures retires a slot (both
 *    retired = not alive), and a newly attached Pico always takes over (gen: the old slots' callbacks then stop). */
static struct
{
	volatile int alive;
	int want, dev, pipe;
	ne_pico_sink sink;
	u8 *buf;			/* 2 x PICO_XFER bytes in the USB port's state (the module's .bss is full) */
	volatile u32 gen;		/* which attach a callback's transfer belongs to (arg = gen << 1 | slot) */
	u32 run[2];			/* failures in a row per slot */
	volatile int slots;		/* slots still resubmitting */
	int ctl;			/* the control pipe (SET_CONFIGURATION) */
	ne_usb_req req;			/* SET_CONFIGURATION, alive until its callback */
} pico;
#define pico_buf(k)	(pico.buf + (k) * PICO_XFER)

void ne_pico_enable(ne_pico_sink sink, u8 *bufs)
{
	pico.sink = sink;
	pico.buf = bufs;
	pico.want = bufs != NULL;
}

static int is_pico(const u8 *d)
{
	return pico.want && d && (u16)(d[8] | d[9] << 8) == NE_PICO_VID && (u16)(d[10] | d[11] << 8) == NE_PICO_PID;
}

static void pico_retire(void)
{
	if (--pico.slots <= 0)
		pico.alive = 0;		/* both slots stopped: the next Pico to attach is taken */
}

static void pico_cb(int result, int count, void *arg)
{
	unsigned long a = (unsigned long)arg;
	long k = (long)(a & 1);

	if (!pico.alive || (u32)(a >> 1) != pico.gen)
		return;			/* detached, or a newer Pico took over: this transfer's device is gone */
	if (pico.sink)
		pico.sink(result, pico_buf(k), count);	/* bytes are data whatever the result */
	if (result && count <= 0)
	{
		if (++pico.run[k] >= PICO_ERR_RUN)
		{
			pico_retire();	/* a pipe that only fails: no endless resubmit loop on usbd's delivery thread */
			return;
		}
	}
	else
		pico.run[k] = 0;
	if (ne_usbd_bulk(pico.pipe, pico_buf(k), PICO_XFER, (ne_usb_cb)(void *)pico_cb, arg))
	{
		if (pico.sink)
			pico.sink(-1, pico_buf(k), 0);	/* a failed resubmit: counted as an error; this slot stops */
		pico_retire();
	}
}

/* SET_CONFIGURATION done (usbd's delivery thread): start the two bulk transfers */
static void pico_cfg_cb(int result, int count, void *arg)
{
	unsigned long k;

	(void)count;
	if (!pico.alive || (u32)(unsigned long)arg != pico.gen)
		return;
	if (result)
	{
		if (pico.sink)
			pico.sink(result, pico_buf(0), 0);
		pico.alive = 0;			/* not configured: free for the next attach */
		return;
	}
	for (k = 0; k < 2; k++)
		if (ne_usbd_bulk(pico.pipe, pico_buf(k), PICO_XFER, (ne_usb_cb)(void *)pico_cb,
				 (void *)(((unsigned long)pico.gen << 1) | k)))
		{
			if (pico.sink)
				pico.sink(-1, pico_buf(k), 0);
			pico_retire();
		}
}

static int pico_attach(int dev)
{
	const u8 *d = ne_usbd_scan(dev, NULL, USB_DT_DEVICE), *c, *e = NULL;
	unsigned long k = 0;
	int n, pipe, ctl;

	if (!d || !(c = ne_usbd_scan(dev, d, USB_DT_CONFIG)))
		return -1;
	e = c;
	for (n = 0; n < 8; n++)
	{
		e = ne_usbd_scan(dev, e, USB_DT_ENDPOINT);
		if (!e || ((e[3] & 3) == 2 && (e[2] & 0x80)))
			break;
	}
	if (!e)
		return -1;
	pipe = ne_usbd_open_pipe(dev, e);
	ctl = ne_usbd_open_pipe(dev, NULL);
	if (pipe < 0 || ctl < 0)
		return -1;
	/* the newest Pico wins, even if the old one never detached (only one is used) */
	pico.alive = 0;
	pico.gen++;
	pico.dev = dev;
	pico.pipe = pipe;
	pico.ctl = ctl;
	pico.run[0] = pico.run[1] = 0;
	pico.slots = 2;
	__asm__ volatile("sync" : : : "memory");
	pico.alive = 1;
	/* 12-04 console (ne20b): netemu's usbd does not configure a device for its LDD (NE's stick path sends
	 * SET_CONFIGURATION itself, ne_msc.c), and an unconfigured Pico answered no bulk IN: every transfer failed with
	 * code 5. Configure it first, without waiting here (usbd's USB thread): the callback starts the bulk transfers. */
	pico.req.bmRequestType = 0x00;
	pico.req.bRequest = 9;
	pico.req.wValue = c[5];			/* bConfigurationValue */
	pico.req.wIndex = 0;
	pico.req.wLength = 0;
	if (ne_usbd_ctrl(pico.ctl, &pico.req, NULL, (ne_usb_cb)(void *)pico_cfg_cb, (void *)(unsigned long)pico.gen))
	{
		if (pico.sink)
			pico.sink(-1, pico_buf(0), 0);
		pico.alive = 0;
		return -1;
	}
	(void)k;
	return 0;
}

int ne_pico_alive(void)
{
	return pico.alive;
}

/* ------------------------------------------------------------------ 12-08: real USB HID boot devices (PS2_USB_KEYBOARD.md)
 * ne21: a keyboard. ne22: the same claim made general: a keyboard role (interface 3/1/1) and a mouse role (3/1/2), on
 * one device (a wireless receiver: Bananafuzzbuddy's 3554:FA09 has both) or on two. Any device netemu's own LDDs left unclaimed
 * (its usbkb takes 3/1/1 with <= 2 endpoints and its usbms 3/1/2 with <= 1, device class 0, one configuration: stock
 * probe 0x638a8, read 12-08; on the 12-08 console runs the receiver and the wired keyboard still reached NE).
 * Interrupt IN through netemu's usbd wrapper 0x85428 (TYPE 3). The state is the caller's (ne_usbh's fixed area: the
 * module's .bss is full).
 *
 * The control chain, one request at a time from the callbacks (usbd's delivery thread): SET_CONFIGURATION (netemu's
 * usbd does not configure for its LDD: the ne20c Pico lesson; its failure ends the claim), then per role GET_DESCRIPTOR
 * (HID report; ne22: Windows reads it, and the 3554:FA09 receiver sent nothing on MI_00 when NE did not), SET_IDLE 0
 * and SET_PROTOCOL boot (a stall of these three is logged and passed over), then two transfers per role in flight,
 * resubmitted from their callbacks. The guest's keyboard LEDs go out as SET_REPORT from the keyboard's own callback
 * once the chain is idle (the OHCI pass never calls usbd). */
static ne_hid *hid;

void ne_hid_enable(ne_hid *h, int kb, int ms)
{
	h->want[NE_HID_KB] = kb;
	h->want[NE_HID_MS] = ms;
	__asm__ volatile("sync" : : : "memory");
	hid = h;
}

/* for the HDD log: per role step | alive << 8 | slots << 12 | gen << 16 */
u32 ne_hid_state(int role)
{
	ne_hid_role *r;
	ne_hid_chain *c;

	if (!hid)
		return 0;
	r = &hid->r[role];
	c = r->chain >= 0 ? &hid->c[r->chain] : NULL;
	return (c ? (c->step & 0xff) : 0xff) | (u32)(r->alive & 1) << 8 | (u32)(r->slots & 0xf) << 12 |
	       (r->gen & 0xffff) << 16;
}

void ne_hid_set_leds(u8 leds)
{
	if (hid)
		hid->leds_want = leds;
}

/* the first interface of this class / subclass / protocol (alternate 0) and its interrupt IN endpoint */
static const u8 *hid_iface(int dev, int proto, const u8 **ep_out, u8 *cfgval)
{
	const u8 *d = ne_usbd_scan(dev, NULL, USB_DT_DEVICE), *c, *i, *e;
	int n, m;

	if (!d || !(c = ne_usbd_scan(dev, d, USB_DT_CONFIG)))
		return NULL;
	i = c;
	for (n = 0; n < 16; n++)
	{
		i = ne_usbd_scan(dev, i, USB_DT_INTERFACE);
		if (!i)
			return NULL;
		if (i[5] != 3 || i[6] != 1 || i[7] != proto || i[3] != 0)
			continue;
		e = i;
		for (m = 0; m < i[4]; m++)
		{
			e = ne_usbd_scan(dev, e, USB_DT_ENDPOINT);
			if (!e)
				break;
			if ((e[3] & 3) == 3 && (e[2] & 0x80))
			{
				if (ep_out)
					*ep_out = e;
				if (cfgval)
					*cfgval = c[5];
				return i;
			}
		}
	}
	return NULL;
}

/* the roles this device would fill now: bit 0 keyboard, bit 1 mouse (a role already alive is not taken twice) */
static int hid_roles(int dev)
{
	int role, mask = 0;

	if (!hid)
		return 0;
	for (role = 0; role < NE_HID_ROLES; role++)
		if (hid->want[role] && !hid->r[role].alive && hid_iface(dev, role + 1, NULL, NULL))
			mask |= 1 << role;
	return mask;
}

static void hid_retire(ne_hid_role *r)
{
	if (--r->slots <= 0)
		r->alive = 0;
}

static void hid_leds_send(ne_hid_role *r);

static void hid_cb(int result, int count, void *arg)
{
	unsigned long a = (unsigned long)arg;
	int role = (int)(a & 1), k = (int)((a >> 1) & 1);
	ne_hid_role *r = &hid->r[role];

	if (!r->alive || (u32)(a >> 2) != r->gen)
		return;
	if (result && count <= 0)
	{
		r->errs++;
		r->last = (u32)result;
		if (++r->run[k] >= PICO_ERR_RUN)
		{
			hid_retire(r);
			return;
		}
	}
	else
	{
		r->run[k] = 0;
		r->xfers++;
		if (hid->sink)
			hid->sink(role, r->buf[k], count);
	}
	if (role == NE_HID_KB)
		hid_leds_send(r);
	if (ne_usbd_intr(r->pipe, r->buf[k], r->len, (ne_usb_cb)(void *)hid_cb, arg))
	{
		r->errs++;
		hid_retire(r);
	}
}

static void hid_start(ne_hid_role *r, int role)
{
	unsigned long k;

	if (hid->on_ids)
		hid->on_ids(role, r->vid, r->pid);	/* the guest's device appears now, with the real one's ids */
	for (k = 0; k < 2; k++)
		if (ne_usbd_intr(r->pipe, r->buf[k], r->len, (ne_usb_cb)(void *)hid_cb,
				 (void *)(((unsigned long)r->gen << 2) | k << 1 | (unsigned long)role)))
		{
			r->errs++;
			hid_retire(r);
		}
}

/* chain steps: 0 SET_CONFIGURATION, then 3 per role (report descriptor, idle, protocol), then running (0x80) */
#define HID_RUNNING	0x80

static void hid_ctl_cb(int result, int count, void *arg);

static int hid_ctl_next(ne_hid_chain *c, unsigned long arg)
{
	for (;;)
	{
		u32 s = c->step, role, what;
		ne_hid_role *r;

		if (s >= 1 + 3 * NE_HID_ROLES)
			return 1;			/* done */
		role = (s - 1) / 3;
		what = (s - 1) % 3;
		r = &hid->r[role];
		if (!(c->mask & (1u << role)))
		{
			c->step = 1 + 3 * (role + 1);
			continue;
		}
		c->req.wIndex = (u16)r->iface;
		if (what == 0)
		{
			c->req.bmRequestType = 0x81;	/* standard, interface, IN */
			c->req.bRequest = 6;		/* GET_DESCRIPTOR */
			c->req.wValue = 0x2200;		/* HID report descriptor */
			c->req.wLength = sizeof(c->scratch);
		}
		else
		{
			c->req.bmRequestType = 0x21;	/* class, interface */
			c->req.bRequest = what == 1 ? 0x0A : 0x0B;	/* SET_IDLE 0 (send on change) / SET_PROTOCOL boot */
			c->req.wValue = 0;
			c->req.wLength = 0;
		}
		if (!ne_usbd_ctrl(c->ctl, &c->req, what == 0 ? c->scratch : NULL, (ne_usb_cb)(void *)hid_ctl_cb,
				  (void *)arg))
			return 0;			/* the callback goes on */
		c->fail |= 1u << s;			/* not even submitted: pass over it */
		c->step = s + 1;
	}
}

static void hid_ctl_cb(int result, int count, void *arg)
{
	unsigned long a = (unsigned long)arg;
	ne_hid_chain *c = &hid->c[a & 1];
	u32 role;

	if ((u32)(a >> 1) != c->gen)
		return;
	if (c->step == HID_RUNNING)
	{
		c->leds_busy = 0;			/* an LED report finished */
		if (result)
			c->fail |= 1u << 31;
		return;
	}
	if (result)
	{
		if (c->step == 0)
		{
			for (role = 0; role < NE_HID_ROLES; role++)
				if (c->mask & (1u << role))
					hid->r[role].alive = 0;
			c->step = 0xff;			/* the claim ends: nothing reads */
			c->fail |= 1;
			return;
		}
		c->fail |= 1u << c->step;		/* idle / protocol / report descriptor refused: go on */
	}
	else if (c->step >= 1 && (c->step - 1) % 3 == 0)
		c->rdesc_len = count;
	c->step++;
	if (!hid_ctl_next(c, a))
		return;
	c->step = HID_RUNNING;
	for (role = 0; role < NE_HID_ROLES; role++)
		if (c->mask & (1u << role))
			hid_start(&hid->r[role], (int)role);
}

/* the guest's LEDs, from the keyboard's own callback: one SET_REPORT at a time, only when the chain is idle */
static void hid_leds_send(ne_hid_role *r)
{
	ne_hid_chain *c;
	u8 want = hid->leds_want;

	if (r->chain < 0)
		return;
	c = &hid->c[r->chain];
	if (c->step != HID_RUNNING || c->leds_busy || want == hid->leds_sent)
		return;
	c->leds = want;
	c->req.bmRequestType = 0x21;
	c->req.bRequest = 0x09;			/* SET_REPORT */
	c->req.wValue = 0x0200;			/* output report, id 0 */
	c->req.wIndex = (u16)r->iface;
	c->req.wLength = 1;
	c->leds_busy = 1;
	if (ne_usbd_ctrl(c->ctl, &c->req, &c->leds, (ne_usb_cb)(void *)hid_ctl_cb,
			 (void *)((unsigned long)c->gen << 1 | (unsigned long)r->chain)))
	{
		c->leds_busy = 0;
		c->fail |= 1u << 31;
		return;
	}
	hid->leds_sent = want;
	hid->leds_reports++;
}

static int hid_attach(int dev, int mask)
{
	const u8 *d = ne_usbd_scan(dev, NULL, USB_DT_DEVICE);
	int role, ci, ctl;
	u8 cv = 1;
	ne_hid_chain *c = NULL;

	if (!d || !mask)
		return -1;
	for (ci = 0; ci < NE_HID_ROLES && !c; ci++)
	{
		/* free: never used, ended, or none of its roles still reading (a device lost without a detach) */
		int busy = hid->c[ci].used && hid->c[ci].step != 0xff;

		if (busy)
		{
			busy = 0;
			for (role = 0; role < NE_HID_ROLES; role++)
				if ((hid->c[ci].mask & (1u << role)) && hid->r[role].alive && hid->r[role].chain == ci)
					busy = 1;
		}
		if (!busy)
			c = &hid->c[ci];
	}
	if (!c)
		return -1;
	ci = (int)(c - hid->c);
	ctl = ne_usbd_open_pipe(dev, NULL);
	if (ctl < 0)
		return -1;
	for (role = 0; role < NE_HID_ROLES; role++)
	{
		const u8 *e = NULL, *i;
		ne_hid_role *r = &hid->r[role];
		int pipe, mps;

		if (!(mask & (1 << role)))
			continue;
		i = hid_iface(dev, role + 1, &e, &cv);
		pipe = i && e ? ne_usbd_open_pipe(dev, e) : -1;
		if (pipe < 0)
		{
			mask &= ~(1 << role);
			continue;
		}
		mps = e[4] | (e[5] & 7) << 8;
		r->alive = 0;
		r->gen++;
		r->dev = dev;
		r->pipe = pipe;
		r->iface = i[2];
		r->len = mps < 1 ? 8 : mps > NE_HID_XFER_MAX ? NE_HID_XFER_MAX : mps;
		r->vid = (u16)(d[8] | d[9] << 8);
		r->pid = (u16)(d[10] | d[11] << 8);
		r->run[0] = r->run[1] = 0;
		r->slots = 2;
		r->chain = ci;
	}
	if (!mask)
		return -1;
	c->used = 1;
	c->gen++;
	c->dev = dev;
	c->ctl = ctl;
	c->mask = (u32)mask;
	c->fail = 0;
	c->leds_busy = 0;
	c->step = 0;
	if (mask & (1 << NE_HID_KB))
		hid->leds_sent = 0;			/* a new keyboard starts dark */
	__asm__ volatile("sync" : : : "memory");
	for (role = 0; role < NE_HID_ROLES; role++)
		if (mask & (1 << role))
			hid->r[role].alive = 1;
	c->req.bmRequestType = 0x00;
	c->req.bRequest = 9;				/* SET_CONFIGURATION */
	c->req.wValue = cv;
	c->req.wIndex = 0;
	c->req.wLength = 0;
	if (ne_usbd_ctrl(c->ctl, &c->req, NULL, (ne_usb_cb)(void *)hid_ctl_cb,
			 (void *)((unsigned long)c->gen << 1 | (unsigned long)ci)))
	{
		for (role = 0; role < NE_HID_ROLES; role++)
			if (mask & (1 << role))
				hid->r[role].alive = 0;
		c->step = 0xff;
		return -1;
	}
	return 0;
}

static void hid_detach(int dev)
{
	int k;

	if (!hid)
		return;
	for (k = 0; k < NE_HID_ROLES; k++)
	{
		if (hid->r[k].alive && hid->r[k].dev == dev)
		{
			hid->r[k].alive = 0;
			hid->r[k].gen++;
		}
		if (hid->c[k].used && hid->c[k].dev == dev)
		{
			hid->c[k].step = 0xff;
			hid->c[k].gen++;
		}
	}
}


static int ldd_probe(int dev)
{
	const u8 *d = ne_usbd_scan(dev, NULL, USB_DT_DEVICE), *c = NULL, *i = NULL;
	int r = find_iface(dev, NULL) || is_pico(d) || ne_tb_probe(dev) || hid_roles(dev) ? 0 : -1;
	u32 k = nprobes;

	if (k < NPROBE)
	{
		probes[k].dev = dev;
		probes[k].result = r;
		probes[k].vid = d ? (u16)(d[8] | d[9] << 8) : 0;
		probes[k].pid = d ? (u16)(d[10] | d[11] << 8) : 0;
		probes[k].dclass = d ? d[4] : 0xff;
		c = d ? ne_usbd_scan(dev, d, USB_DT_CONFIG) : NULL;
		i = c ? ne_usbd_scan(dev, c, USB_DT_INTERFACE) : NULL;
		probes[k].iclass = i ? i[5] : 0xff;
		probes[k].isub = i ? i[6] : 0xff;
		probes[k].iproto = i ? i[7] : 0xff;
	}
	nprobes = k + 1;
	return r;
}

/* usbd's own tables: ctx = *(u64 *)0x2439660; ctx+124 LDD count, ctx+128 device count, ctx+144 -> 32 device
 * pointers; dev+36/+37 the id, s32 dev+56 the owning LDD (< 0 = unclaimed; only those are offered to a new LDD).
 * Read-only, every pointer range-checked first: a stray load outside netemu's mapped data is a fatal DSI. */
#define USBD_CTX_PTR	0x2439660ULL

static int ea_ok(u64 a, u64 n)
{
	/* + the BL2 area window 0x8000_0000.. (lr-f7: usbd's ctx lives there; READ only, rawdata is a DMA target) */
	return (a >= 0x800000ULL && a + n <= 0x3200000ULL) || (a >= 0x70000000ULL && a + n <= 0x90000000ULL);
}

/* usbd's own device count (ctx+128), -1 if ctx is not readable. Read-only. */
int ne_usb_dev_count(void)
{
	u64 ctx = *(volatile u64 *)USBD_CTX_PTR;

	return ea_ok(ctx, 152) ? (int)*(volatile u32 *)(ctx + 128) : -1;
}

void ne_usb_log_table(const char *when)
{
	u64 ctx = *(volatile u64 *)USBD_CTX_PTR, arr, d;
	u32 k;

	if (!ea_ok(ctx, 152))
	{
		lr_log("usb: [%s] usbd ctx %lx not readable\n", when, (unsigned long)ctx);
		return;
	}
	arr = *(volatile u64 *)(ctx + 144);
	lr_log("usb: [%s] usbd %u LDD(s), %u device(s), table %lx\n", when, *(volatile u32 *)(ctx + 124),
		*(volatile u32 *)(ctx + 128), (unsigned long)arr);
	if (!ea_ok(arr, 32 * 8))
		return;
	for (k = 0; k < 32; k++)
	{
		d = ((volatile u64 *)arr)[k];
		if (!d)
			continue;
		if (!ea_ok(d, 64))
			lr_log("usb:   dev[%u] at %lx not readable\n", k, (unsigned long)d);
		else
			lr_log("usb:   dev[%u] at %lx id %02x %02x owner %d\n", k, (unsigned long)d, *(volatile u8 *)(d + 36),
				*(volatile u8 *)(d + 37), *(volatile int *)(d + 56));
	}
}

/* W5f: usbd's pipe table. ctx+152 -> 64 pipe pointers (the submit core 0x83108 indexes it with the pipe id, id <= 63);
 * pipe+72 the transfer type, pipe+88 / +96 head / tail of the pipe's outstanding list, u32 pipe+104 its entry count
 * (enqueue 0x7ece8..0x7ed28 and 0x7ea78..0x7eab8; ClosePipe 0x835e8 walks the same list). STATIC ONLY, never measured
 * on a console: an entry may be a transfer descriptor (several per control request), so read the count as zero / not
 * zero and as a difference. Read-only. Both pointers are range-checked AND must lie within 1 MiB of ctx (console logs
 * ne4..ne58: ctx's device table at 8002d780, device objects 800369c0..8003e580: one heap); nothing is loaded through a
 * pointer that fails. Returns 0 with *obj, *type, *count set, or why not: 1 ctx, 2 the
 * table, 3 the id, 4 an empty slot, 5 the pipe object. */
static int same_win(u64 ctx, u64 a)
{
	return a + 0x100000ULL >= ctx && a < ctx + 0x100000ULL;
}

int ne_usb_pipe_depth(int pipe, u64 *obj, u32 *type, u32 *count)
{
	u64 ctx = *(volatile u64 *)USBD_CTX_PTR, tab, o;

	*obj = 0;
	*type = *count = 0;
	if (!ea_ok(ctx, 160))
		return 1;
	tab = *(volatile u64 *)(ctx + 152);
	*obj = tab;
	if (!ea_ok(tab, 64 * 8) || !same_win(ctx, tab))
		return 2;
	if (pipe < 0 || pipe > 63)
		return 3;
	o = ((volatile u64 *)tab)[pipe];
	*obj = o;
	if (!o)
		return 4;
	if ((o & 7) || !ea_ok(o, 112) || !same_win(ctx, o))
		return 5;
	*type = *(volatile u8 *)(o + 72);
	*count = *(volatile u32 *)(o + 104);
	return 0;
}

u32 ne_usb_nprobes(void)
{
	return nprobes;
}

/* ne30: from probe `from` on (0: all) */
void ne_usb_log_probes_from(u32 from)
{
	u32 k, n = nprobes;

	lr_log("usb: %u probe(s) of our driver\n", n);
	for (k = from; k < n && k < NPROBE; k++)
		lr_log("usb: probe dev %x vid %04x pid %04x class %02x if %02x/%02x/%02x -> %d\n", probes[k].dev, probes[k].vid,
			probes[k].pid, probes[k].dclass, probes[k].iclass, probes[k].isub, probes[k].iproto, probes[k].result);
}

void ne_usb_log_probes(void)
{
	ne_usb_log_probes_from(0);
}

static int ldd_attach(int dev)
{
	const u8 *cfg = NULL, *i = find_iface(dev, &cfg), *e, *ein = NULL, *eout = NULL;
	const u8 *d = ne_usbd_scan(dev, NULL, USB_DT_DEVICE);
	ne_dev *s = NULL;
	int k, n;

	if (is_pico(d))
		return pico_attach(dev);
	if (ne_tb_probe(dev))
		return ne_tb_attach(dev, 0);	/* 12-09 ne23: a UAC1 headset (hs=usb), before the HID claim */
	if (!i && (k = hid_roles(dev)) != 0)
		return hid_attach(dev, k);
	if (!i || !d)
		return -1;
	for (k = 0; k < NE_DEV_MAX; k++)
		if (!ne_devs[k].used)
		{
			s = &ne_devs[k];
			break;
		}
	if (!s)
		return -1;

	e = i;
	for (n = 0; n < i[4]; n++)
	{
		e = ne_usbd_scan(dev, e, USB_DT_ENDPOINT);
		if (!e)
			break;
		if ((e[3] & 3) != 2)
			continue;
		if (e[2] & 0x80)
		{
			if (!ein)
				ein = e;
		}
		else if (!eout)
			eout = e;
	}
	if (!ein || !eout)
		return -1;

	memset(s, 0, sizeof(*s));
	s->dev = dev;
	s->cfg = cfg[5];
	s->iface = i[2];
	s->subclass = i[6];
	s->ep_in = ein[2];
	s->ep_out = eout[2];
	s->mps_in = (u16)(ein[4] | (ein[5] << 8));
	s->mps_out = (u16)(eout[4] | (eout[5] << 8));
	s->vid = (u16)(d[8] | (d[9] << 8));
	s->pid = (u16)(d[10] | (d[11] << 8));
	s->bcd_usb = (u16)(d[2] | (d[3] << 8));
	s->ed_in = ein;
	s->ed_out = eout;
	s->pipe_ctrl = ne_usbd_open_pipe(dev, NULL);
	s->pipe_in = ne_usbd_open_pipe(dev, ein);
	s->pipe_out = ne_usbd_open_pipe(dev, eout);
	if (s->pipe_ctrl < 0 || s->pipe_in < 0 || s->pipe_out < 0)
		return -1;
	s->seq = ++ne_dev_events;
	__asm__ volatile("sync" : : : "memory");
	s->alive = 1;
	s->used = 1;
	ne_hcprobe_snap(dev);	/* usbhs step 1: cfg hcprobe=1 only; reads only */
	return 0;
}

static int ldd_detach(int dev)
{
	int k;

	if (pico.alive && pico.dev == dev)
		pico.alive = 0;
	hid_detach(dev);
	ne_tb_detach(dev);
	for (k = 0; k < NE_DEV_MAX; k++)
		if (ne_devs[k].used && ne_devs[k].dev == dev)
		{
			ne_devs[k].alive = 0;
			ne_devs[k].used = 0;
			ne_dev_events++;
		}
	return 0;
}

static const char ldd_name[] = "prismms";
static ne_ldd_ops ldd_ops;

int ne_usb_register(void)
{
	int r, x;

	ldd_ops.name = (u64)ldd_name;
	ldd_ops.probe = (u64)(void *)ldd_probe;
	ldd_ops.attach = (u64)(void *)ldd_attach;
	ldd_ops.detach = (u64)(void *)ldd_detach;
	r = ne_usbd_register(&ldd_ops);
	if (r == 0)
	{
		/* 12-09: the per-interface LDD for a USB headset whose HID interface netemu's HidUsb already holds */
		x = ne_tb_register_extra();
		lr_log("usb: RegisterLdd(extra prismau) -> %x\n", x);
		if (ne_jup_wanted())
			lr_log("usb: RegisterLdd(extra prismwl) -> %x\n", ne_jup_register_extra());
	}
	return r;
}

/* ------------------------------------------------------------------ transfers */

#define NX	32
static ne_xfer xs[NX];
static u32 x_next;

static void x_cb(int result, int count, void *arg)
{
	ne_xfer *x = arg;

	x->result = result;
	x->count = count;
	__asm__ volatile("sync" : : : "memory");
	x->done = 1;
}

/* A slot is free when it was never used, or its callback has come and its waiter let it go.
 * A slot whose wait timed out stays taken until its callback comes (if ever). */
static ne_xfer *x_get(void)
{
	u32 k;

	for (k = 0; k < NX; k++)
	{
		ne_xfer *x = &xs[(x_next + k) % NX];

		if (x->busy && x->abandoned && x->done)
		{
			x->busy = 0;
			x->abandoned = 0;
			ne_xs.reclaimed++;
		}
		if (!x->busy)
		{
			x_next = (x_next + k + 1) % NX;
			x->busy = 1;
			x->abandoned = 0;
			x->done = 0;
			x->result = 0;
			x->count = 0;
			return x;
		}
	}
	return NULL;
}

static void x_put(ne_xfer *x)
{
	x->busy = 0;
}

/* 0 = it completed (look at result / count), LR_E_TIMEOUT = it did not, and the slot is left
 * taken. The device's own detach shows up as a timeout too. */
static int x_wait(ne_xfer *x, u32 timeout_ms)
{
	u64 end = lr_tb() + (u64)timeout_ms * LR_TB_PER_MS;
	u32 polls = 0;

	while (!x->done)
	{
		if ((s64)(lr_tb() - end) > 0)
		{
			x->abandoned = 1;
			ne_xs.timeouts++;
			return LR_E_TIMEOUT;
		}
		ne_usleep(ne_poll_us);
		polls++;
	}
	__asm__ volatile("isync" : : : "memory");
	ne_xs.polls += polls;
	ne_xs.waits++;
	return 0;
}

static int x_end(ne_xfer *x, int want, int *count)
{
	int r = x->result, c = x->count;

	x_put(x);
	if (count)
		*count = c;
	if (r != 0)
	{
		ne_xs.errors++;
		ne_xs.last_result = r;
		return LR_E_XACT;
	}
	if (want >= 0 && c < want)
		return LR_E_SHORT;
	return 0;
}

int ne_ctrl(ne_dev *d, u8 rt, u8 req, u16 val, u16 idx, void *buf, u16 len, int *count)
{
	ne_xfer *x;
	int r;

	if (d == ne_uhs_dev && d)
		return ne_uhs_ctrl(rt, req, val, idx, buf, len, count);
	if (!d->alive)
		return LR_E_NODEV;
	x = x_get();
	if (!x)
		return LR_E_STATE;
	x->req.bmRequestType = rt;
	x->req.bRequest = req;
	x->req.wValue = val;
	x->req.wIndex = idx;
	x->req.wLength = len;
	r = ne_usbd_ctrl(d->pipe_ctrl, &x->req, len ? buf : NULL, (ne_usb_cb)(void *)x_cb, x);
	if (r)
	{
		x_put(x);
		ne_xs.submit_fail++;
		ne_xs.last_submit = r;
		return LR_E_SUBMIT;
	}
	r = x_wait(x, 2000);
	if (r)
		return r;
	r = x_end(x, -1, count);
	if (r)
		lr_log("usb: ctrl %02x %02x %04x %04x len %d result %x\n", rt, req, val, idx, len, ne_xs.last_result);
	return r;
}

/* Start a bulk transfer; x_wait + x_end it later (ne_bulk_finish). */
int ne_bulk_start(ne_dev *d, int in, void *buf, int len, ne_xfer **out)
{
	ne_xfer *x;
	int r;

	*out = NULL;
	if (!d->alive)
		return LR_E_NODEV;
	if (len <= 0 || len > NE_BULK_MAX)
		return LR_E_STATE;
	x = x_get();
	if (!x)
		return LR_E_STATE;
	x->len = len;
	if (d == ne_uhs_dev)
	{
		/* ne68uhs: the stick on our EHCI0 runs the transfer now; finish only collects it */
		int count = 0;

		r = ne_uhs_bulk(in, buf, len, &count);
		if (r && r != LR_E_XACT)
		{
			x_put(x);
			return r;
		}
		x->result = r ? 1 : 0;
		x->count = count;
		x->done = 1;
		ne_xs.bulk++;
		*out = x;
		return 0;
	}
	r = ne_usbd_bulk(in ? d->pipe_in : d->pipe_out, buf, len, (ne_usb_cb)(void *)x_cb, x);
	if (r)
	{
		x_put(x);
		ne_xs.submit_fail++;
		ne_xs.last_submit = r;
		return LR_E_SUBMIT;
	}
	ne_xs.bulk++;
	*out = x;
	return 0;
}

int ne_bulk_finish(ne_xfer *x, int want, u32 timeout_ms, int *count)
{
	int r = x_wait(x, timeout_ms);

	if (r)
		return r;
	return x_end(x, want, count);
}

int ne_bulk(ne_dev *d, int in, void *buf, int len, u32 timeout_ms, int *count)
{
	ne_xfer *x;
	int r = ne_bulk_start(d, in, buf, len, &x);

	if (r)
		return r;
	return ne_bulk_finish(x, in ? -1 : len, timeout_ms, count);
}

ne_dev *ne_first_dev(void)
{
	int k;

	for (k = 0; k < NE_DEV_MAX; k++)
		if (ne_devs[k].used && ne_devs[k].alive)
			return &ne_devs[k];
	return NULL;
}
