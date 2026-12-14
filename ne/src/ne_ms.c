/* ne_ms: see ne_ms.h. Descriptors and requests: USB HID 1.11 appendix B.2 (the boot mouse) and 7.2 (class requests),
 * with the usual wheel byte added in report protocol; USB 2.0 chapter 9 (standard requests). */
#include "ne_ms.h"

#ifdef NE_HOST
#include <string.h>
#define MS_SYNC()	__sync_synchronize()
#else
#include "ne_libc.h"
#define MS_SYNC()	__asm__ volatile("sync" ::: "memory")
#endif

static const uint8_t dev_desc[18] = {
	18, 1, 0x10, 0x01, 0, 0, 0, 8,
	0, 0, 0, 0,				/* VID / PID: the real mouse's (ne_ms_ids) */
	0x00, 0x01, 1, 2, 0, 1
};

static const uint8_t report_desc[] = {
	0x05, 0x01, 0x09, 0x02, 0xA1, 0x01,		/* Generic Desktop, Mouse, Collection (Application) */
	0x09, 0x01, 0xA1, 0x00,				/* Pointer, Collection (Physical) */
	0x05, 0x09, 0x19, 0x01, 0x29, 0x03, 0x15, 0x00, 0x25, 0x01, 0x95, 0x03, 0x75, 0x01, 0x81, 0x02,	/* 3 buttons */
	0x95, 0x01, 0x75, 0x05, 0x81, 0x01,		/* padding */
	0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x38, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x03, 0x81, 0x06,
							/* X, Y, wheel: relative, -127..127 */
	0xC0, 0xC0
};
typedef char ms_report_len_check[sizeof(report_desc) == 52 ? 1 : -1];

#define CFG_LEN	(9 + 9 + 9 + 7)
static const uint8_t cfg_desc[CFG_LEN] = {
	9, 2, CFG_LEN, 0, 1, 1, 0, 0xA0, 50,		/* 1 interface, config 1, bus powered + remote wakeup, 100 mA */
	9, 4, 0, 0, 1, 3, 1, 2, 0,			/* interface 0: 1 endpoint, HID boot mouse */
	9, 0x21, 0x11, 0x01, 0, 1, 0x22, sizeof(report_desc), 0,	/* HID 1.11, 1 report descriptor */
	7, 5, NE_MS_EP, 3, 4, 0, 10			/* interrupt IN 0x81, 4 bytes, 10 ms */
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

static int ms_control(ne_usbdev *d, const uint8_t s[8], uint8_t *buf, int len)
{
	ne_ms *m = (ne_ms *)d;
	uint8_t rt = s[0], rq = s[1], vlo = s[2], vhi = s[3];
	static const uint8_t zero2[2] = { 0, 0 };

	m->ctl++;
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
			t[8] = (uint8_t)m->vid;
			t[9] = (uint8_t)(m->vid >> 8);
			t[10] = (uint8_t)m->pid;
			t[11] = (uint8_t)(m->pid >> 8);
			return put(buf, len, t, sizeof(t));
		}
		if (vhi == 2)
			return put(buf, len, cfg_desc, CFG_LEN);
		if (vhi == 3)
			return vlo == 0 ? put(buf, len, str0, sizeof(str0)) : vlo == 1 ? put_str(buf, len, "Prism")
			     : vlo == 2 ? put_str(buf, len, "Prism Mouse") : NE_USB_STALL;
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
		m->cfg = vlo;
		return 0;
	case 0x8008:	/* GET_CONFIGURATION */
		return put(buf, len, &m->cfg, 1);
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
	case 0x210A:	/* SET_IDLE */
		m->idle = vhi;
		return 0;
	case 0x210B:	/* SET_PROTOCOL: 0 boot (3 bytes), 1 report (4, with the wheel) */
		m->proto = vlo;
		return 0;
	case 0x2109:	/* SET_REPORT: a mouse has no output report; accept and ignore */
		return 0;
	case 0xA101:	/* GET_REPORT (input) */
		return put(buf, len, m->cur, m->proto ? 4 : 3);
	case 0xA102:	/* GET_IDLE */
		return put(buf, len, &m->idle, 1);
	case 0xA103:	/* GET_PROTOCOL */
		return put(buf, len, &m->proto, 1);
	}
	m->ctl_stall++;
	return NE_USB_STALL;
}

static int clamp127(int32_t v)
{
	return v > 127 ? 127 : v < -127 ? -127 : (int)v;
}

static int ms_data(ne_usbdev *d, int ep, uint8_t *buf, int len, int iso)
{
	ne_ms *m = (ne_ms *)d;
	int32_t tx, ty, tw;
	int dx, dy, dw, n;
	uint8_t b = m->cur_b;
	uint32_t t = m->tail;
	int pop = 0;

	if (iso || ep != NE_MS_EP)
		return NE_USB_STALL;
	n = m->proto ? 4 : 3;
	if (!m->cfg || len < 3)
	{
		m->naks++;
		return NE_USB_NAK;
	}
	if (n > len)
		n = len;
	if (t != m->head)
	{
		MS_SYNC();			/* the ring entry before its head */
		tx = m->ring[t & (NE_MS_RING - 1)].x;
		ty = m->ring[t & (NE_MS_RING - 1)].y;
		tw = m->ring[t & (NE_MS_RING - 1)].w;
		dx = clamp127(tx - m->taken_x);
		dy = clamp127(ty - m->taken_y);
		dw = clamp127(tw - m->taken_w);
		/* the change lands with this report only once the motion before it fits in one report */
		if (m->taken_x + dx == tx && m->taken_y + dy == ty && m->taken_w + dw == tw)
		{
			b = m->ring[t & (NE_MS_RING - 1)].b;
			pop = 1;
		}
	}
	else
	{
		tx = m->tot_x;
		ty = m->tot_y;
		tw = m->tot_w;
		dx = clamp127(tx - m->taken_x);
		dy = clamp127(ty - m->taken_y);
		dw = clamp127(tw - m->taken_w);
		if (!dx && !dy && !dw)
		{
			m->naks++;
			return NE_USB_NAK;	/* nothing new: a boot mouse with idle 0 sends only changes */
		}
	}
	m->taken_x += dx;
	m->taken_y += dy;
	m->taken_w += dw;
	m->cur_b = b;
	m->cur[0] = b;
	m->cur[1] = (uint8_t)(int8_t)dx;
	m->cur[2] = (uint8_t)(int8_t)dy;
	m->cur[3] = (uint8_t)(int8_t)dw;
	memcpy(buf, m->cur, (size_t)n);
	if (pop)
	{
		MS_SYNC();
		m->tail = t + 1;
	}
	m->served++;
	return n;
}

static void ms_reset(ne_usbdev *d)
{
	ne_ms *m = (ne_ms *)d;

	d->addr = 0;
	m->cfg = 0;
	m->proto = 1;				/* HID 7.2.6: report protocol after a reset */
	m->idle = 0;				/* HID: mice default to idle 0 (send on change only) */
}

void ne_ms_init(ne_ms *m)
{
	memset(m, 0, sizeof(*m));
	m->dev.control = ms_control;
	m->dev.data = ms_data;
	m->dev.reset = ms_reset;
	ms_reset(&m->dev);
}

void ne_ms_ids(ne_ms *m, uint16_t vid, uint16_t pid)
{
	m->vid = vid;
	m->pid = pid;
}

void ne_ms_push(ne_ms *m, const uint8_t *rep, int n)
{
	uint8_t b;
	uint32_t h;

	if (n < 3)
	{
		m->odd++;
		return;
	}
	b = rep[0] & 0x07;
	m->tot_x += (int8_t)rep[1];
	m->tot_y += (int8_t)rep[2];
	if (n >= 4)
		m->tot_w += (int8_t)rep[3];
	m->pushed++;
	if (b == m->last_b)
		return;
	h = m->head;
	if (h - m->tail >= NE_MS_RING)
	{
		m->dropped_full++;		/* the guest is not polling: the change is retried with the next report */
		return;
	}
	m->ring[h & (NE_MS_RING - 1)].b = b;
	m->ring[h & (NE_MS_RING - 1)].x = m->tot_x;
	m->ring[h & (NE_MS_RING - 1)].y = m->tot_y;
	m->ring[h & (NE_MS_RING - 1)].w = m->tot_w;
	m->last_b = b;
	MS_SYNC();
	m->head = h + 1;
	m->clicks++;
}
