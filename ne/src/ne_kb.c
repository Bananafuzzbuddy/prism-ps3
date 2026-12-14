/* ne_kb: see ne_kb.h. Descriptors and requests: USB HID 1.11 (Device Class Definition for HID) appendix B.1 (the
 * boot keyboard report descriptor) and 7.2 (class requests); USB 2.0 chapter 9 (standard requests). */
#include "ne_kb.h"

#ifdef NE_HOST
#include <string.h>
#define KB_SYNC()	__sync_synchronize()
#else
#include "ne_libc.h"
#define KB_SYNC()	__asm__ volatile("sync" ::: "memory")
#endif

static const uint8_t dev_desc[18] = {
	18, 1, 0x10, 0x01, 0, 0, 0, 8,
	0, 0, 0, 0,				/* VID / PID: the real keyboard's (ne_kb_ids) */
	0x00, 0x01, 1, 2, 0, 1
};

static const uint8_t report_desc[] = {
	0x05, 0x01, 0x09, 0x06, 0xA1, 0x01,		/* Generic Desktop, Keyboard, Collection (Application) */
	0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,	/* 8 modifiers */
	0x95, 0x01, 0x75, 0x08, 0x81, 0x01,		/* reserved byte */
	0x95, 0x05, 0x75, 0x01, 0x05, 0x08, 0x19, 0x01, 0x29, 0x05, 0x91, 0x02,	/* 5 LEDs */
	0x95, 0x01, 0x75, 0x03, 0x91, 0x01,		/* LED padding */
	0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x25, 0x65, 0x05, 0x07, 0x19, 0x00, 0x29, 0x65, 0x81, 0x00,	/* 6 keys */
	0xC0
};
typedef char kb_report_len_check[sizeof(report_desc) == 63 ? 1 : -1];

#define CFG_LEN	(9 + 9 + 9 + 7)
static const uint8_t cfg_desc[CFG_LEN] = {
	9, 2, CFG_LEN, 0, 1, 1, 0, 0xA0, 50,		/* 1 interface, config 1, bus powered + remote wakeup, 100 mA */
	9, 4, 0, 0, 1, 3, 1, 1, 0,			/* interface 0: 1 endpoint, HID boot keyboard */
	9, 0x21, 0x11, 0x01, 0, 1, 0x22, sizeof(report_desc), 0,	/* HID 1.11, 1 report descriptor */
	7, 5, NE_KB_EP, 3, 8, 0, 10			/* interrupt IN 0x81, 8 bytes, 10 ms */
};

static const uint8_t str0[4] = { 4, 3, 0x09, 0x04 };

static int put(uint8_t *buf, int len, const uint8_t *src, int n)
{
	if (n > len)
		n = len;
	memcpy(buf, src, (size_t)n);
	return n;
}

static int put_str(uint8_t *buf, int len, const char *s)
{
	uint8_t t[64];
	int n = 2;

	while (*s && n + 2 <= (int)sizeof(t))
	{
		t[n++] = (uint8_t)*s++;
		t[n++] = 0;
	}
	t[0] = (uint8_t)n;
	t[1] = 3;
	return put(buf, len, t, n);
}

static int kb_control(ne_usbdev *d, const uint8_t s[8], uint8_t *buf, int len)
{
	ne_kb *k = (ne_kb *)d;
	uint8_t rt = s[0], rq = s[1], vlo = s[2], vhi = s[3];
	static const uint8_t zero2[2] = { 0, 0 };

	k->ctl++;
	switch (rt << 8 | rq)
	{
	case 0x0005:	/* SET_ADDRESS: ne_ohci runs OUT requests at their status stage */
		d->addr = (uint8_t)(vlo & 0x7f);
		return 0;
	case 0x8006:	/* GET_DESCRIPTOR */
		if (vhi == 1)
		{
			uint8_t t[18];

			memcpy(t, dev_desc, sizeof(t));
			t[8] = (uint8_t)k->vid;
			t[9] = (uint8_t)(k->vid >> 8);
			t[10] = (uint8_t)k->pid;
			t[11] = (uint8_t)(k->pid >> 8);
			return put(buf, len, t, sizeof(t));
		}
		if (vhi == 2)
			return put(buf, len, cfg_desc, CFG_LEN);
		if (vhi == 3)
			return vlo == 0 ? put(buf, len, str0, sizeof(str0)) : vlo == 1 ? put_str(buf, len, "Prism")
			     : vlo == 2 ? put_str(buf, len, "Prism Keyboard") : NE_USB_STALL;
		break;
	case 0x8106:	/* GET_DESCRIPTOR, interface: HID or report */
		if (vhi == 0x21)
			return put(buf, len, cfg_desc + 18, 9);
		if (vhi == 0x22)
			return put(buf, len, report_desc, sizeof(report_desc));
		break;
	case 0x0009:	/* SET_CONFIGURATION */
		if (vlo > 1)
			break;
		k->cfg = vlo;
		return 0;
	case 0x8008:	/* GET_CONFIGURATION */
		return put(buf, len, &k->cfg, 1);
	case 0x8000:	/* GET_STATUS device / interface / endpoint */
	case 0x8100:
	case 0x8200:
		return put(buf, len, zero2, 2);
	case 0x0001:	/* CLEAR_FEATURE / SET_FEATURE (remote wakeup, endpoint halt): nothing to keep */
	case 0x0003:
	case 0x0201:
	case 0x0203:
	case 0x010B:	/* SET_INTERFACE: alternate 0 only */
		return rq == 0x0B && vlo ? NE_USB_STALL : 0;
	case 0x810A:	/* GET_INTERFACE */
		return put(buf, len, zero2, 1);
	case 0x210A:	/* SET_IDLE: duration in 4 ms units (repeats are the host driver's job here) */
		k->idle = vhi;
		return 0;
	case 0x210B:	/* SET_PROTOCOL: 0 boot, 1 report (the same 8 bytes either way) */
		k->proto = vlo;
		return 0;
	case 0x2109:	/* SET_REPORT (output): the LEDs */
		k->set_report++;
		if (len > 0)
			k->leds = buf[0];
		return 0;
	case 0xA101:	/* GET_REPORT (input) */
		return put(buf, len, k->cur, 8);
	case 0xA102:	/* GET_IDLE */
		return put(buf, len, &k->idle, 1);
	case 0xA103:	/* GET_PROTOCOL */
		return put(buf, len, &k->proto, 1);
	}
	k->ctl_stall++;
	return NE_USB_STALL;
}

static int kb_data(ne_usbdev *d, int ep, uint8_t *buf, int len, int iso)
{
	ne_kb *k = (ne_kb *)d;
	uint32_t t;

	if (iso || ep != NE_KB_EP)
		return NE_USB_STALL;
	t = k->tail;
	if (!k->cfg || t == k->head || len < 8)
	{
		k->naks++;
		return NE_USB_NAK;
	}
	KB_SYNC();				/* the ring entry before its head */
	memcpy(k->cur, k->ring[t & (NE_KB_RING - 1)], 8);
	memcpy(buf, k->cur, 8);
	KB_SYNC();
	k->tail = t + 1;
	k->served++;
	return 8;
}

static void kb_reset(ne_usbdev *d)
{
	ne_kb *k = (ne_kb *)d;

	d->addr = 0;
	k->cfg = 0;
	k->proto = 1;				/* HID 7.2.6: report protocol after a reset */
	k->idle = 125;				/* 500 ms, the HID default for keyboards */
}

void ne_kb_init(ne_kb *k)
{
	memset(k, 0, sizeof(*k));
	k->dev.control = kb_control;
	k->dev.data = kb_data;
	k->dev.reset = kb_reset;
	kb_reset(&k->dev);
}

void ne_kb_ids(ne_kb *k, uint16_t vid, uint16_t pid)
{
	k->vid = vid;
	k->pid = pid;
}

void ne_kb_push(ne_kb *k, const uint8_t *rep, int n)
{
	uint32_t h = k->head;

	if (n == 9 && rep[0] == 1)
	{
		rep++;
		n = 8;
	}
	if (n != 8)
	{
		k->odd++;
		return;
	}
	if (!memcmp(rep, k->last, 8))
		return;				/* a repeat (idle) or a key the boot report cannot show changing */
	if (h - k->tail >= NE_KB_RING)
	{
		k->dropped_full++;		/* the guest is not polling: keep the old ones, the next change is retried */
		return;
	}
	memcpy(k->ring[h & (NE_KB_RING - 1)], rep, 8);
	memcpy(k->last, rep, 8);
	KB_SYNC();
	k->head = h + 1;
	k->pushed++;
}
