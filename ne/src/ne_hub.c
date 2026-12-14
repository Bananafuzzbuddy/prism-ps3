/* ne38: the guest's USB hub (ne_hub.h). Descriptors after QEMU's dev-hub (GPL-2.0+, as ne_ohci.c's source), 4 ports,
 * self-powered, ports always powered, a reset completes at once (as QEMU). */
#include <string.h>
#include "ne_hub.h"

#define PS_CONNECTION	0x0001
#define PS_ENABLE	0x0002
#define PS_SUSPEND	0x0004
#define PS_RESET	0x0010
#define PS_POWER	0x0100
#define PS_LOW_SPEED	0x0200

#define F_CONNECTION	0
#define F_ENABLE	1
#define F_SUSPEND	2
#define F_OVER_CURRENT	3
#define F_RESET		4
#define F_POWER		8
#define F_C_CONNECTION	16
#define F_C_ENABLE	17
#define F_C_SUSPEND	18
#define F_C_OVER_CURRENT 19
#define F_C_RESET	20

static const uint8_t dev_desc[18] = {
	0x12, 0x01, 0x10, 0x01, 0x09, 0x00, 0x00, 0x08,	/* USB 1.1, class hub, ep0 8 bytes */
	0x09, 0x04, 0xAA, 0x55, 0x01, 0x01,		/* 0409:55AA (QEMU's hub), bcdDevice 1.01 */
	0x00, 0x00, 0x00, 0x01				/* no strings, 1 configuration */
};

static const uint8_t cfg_desc[25] = {
	0x09, 0x02, 0x19, 0x00, 0x01, 0x01, 0x00, 0xE0, 0x00,	/* 1 interface, self-powered, 0 mA */
	0x09, 0x04, 0x00, 0x00, 0x01, 0x09, 0x00, 0x00, 0x00,	/* interface 0, 1 endpoint, class hub */
	0x07, 0x05, 0x81, 0x03, 0x01, 0x00, 0x0C		/* EP 0x81 interrupt, 1 byte, 12 ms */
};

static const uint8_t hub_desc[9] = {
	0x09, 0x29, NE_HUB_PORTS, 0x0A, 0x00,		/* no power switching, individual over-current */
	0x01, 0x00, 0x00, 0xFF				/* power-on 2 ms, 0 mA, all removable, PortPwrCtrlMask */
};

static int copy(uint8_t *buf, int len, const uint8_t *src, int n)
{
	if (n > len)
		n = len;
	memcpy(buf, src, (unsigned)n);
	return n;
}

static void port_reset(ne_hub *h, int p)
{
	ne_usbdev *d = h->down[p];

	h->resets++;
	if (!d || !(h->st[p] & PS_CONNECTION))
		return;
	if (d->reset)
		d->reset(d);
	d->addr = 0;
	h->st[p] = (uint16_t)((h->st[p] & ~(PS_RESET | PS_SUSPEND)) | PS_ENABLE);
	h->ch[p] |= 0x0010;					/* C_PORT_RESET */
}

static int hub_control(ne_usbdev *dv, const uint8_t s[8], uint8_t *buf, int len)
{
	ne_hub *h = (ne_hub *)dv;
	int bm = s[0], rq = s[1], val = s[2] | s[3] << 8, idx = s[4] | s[5] << 8, p = idx - 1;

	h->reqs++;
	switch (bm << 8 | rq)
	{
	case 0x8006:	/* GET_DESCRIPTOR */
		if ((val >> 8) == 1)
			return copy(buf, len, dev_desc, sizeof(dev_desc));
		if ((val >> 8) == 2)
			return copy(buf, len, cfg_desc, sizeof(cfg_desc));
		if ((val >> 8) == 0x29)
			return copy(buf, len, hub_desc, sizeof(hub_desc));
		break;
	case 0xA006:	/* GET_DESCRIPTOR (hub class) */
		return copy(buf, len, hub_desc, sizeof(hub_desc));
	case 0x0005:	/* SET_ADDRESS: at the status stage (ne_ohci.c) */
		dv->addr = (uint8_t)val;
		return 0;
	case 0x0009:	/* SET_CONFIGURATION */
		h->conf = (uint8_t)val;
		return 0;
	case 0x8008:	/* GET_CONFIGURATION */
		if (len)
			buf[0] = h->conf;
		return len ? 1 : 0;
	case 0x8000:	/* GET_STATUS device: self-powered */
		{
			const uint8_t st[2] = { 1, 0 };

			return copy(buf, len, st, 2);
		}
	case 0x8100:	/* GET_STATUS interface / endpoint */
	case 0x8200:
	case 0xA000:	/* GET_HUB_STATUS: all fine */
		{
			const uint8_t z[4] = { 0, 0, 0, 0 };

			return copy(buf, len, z, (bm == 0xA0) ? 4 : 2);
		}
	case 0x010B:	/* SET_INTERFACE 0 */
	case 0x0001:	/* CLEAR_FEATURE (device) */
	case 0x0003:	/* SET_FEATURE (device) */
	case 0x0201:	/* CLEAR_FEATURE (endpoint halt) */
	case 0x2001:	/* CLEAR_HUB_FEATURE */
	case 0x2003:	/* SET_HUB_FEATURE */
		return 0;
	case 0xA300:	/* GET_PORT_STATUS */
		if (p >= 0 && p < NE_HUB_PORTS)
		{
			uint8_t st[4];

			st[0] = (uint8_t)h->st[p];
			st[1] = (uint8_t)(h->st[p] >> 8);
			st[2] = (uint8_t)h->ch[p];
			st[3] = (uint8_t)(h->ch[p] >> 8);
			return copy(buf, len, st, 4);
		}
		break;
	case 0x2303:	/* SET_PORT_FEATURE */
		if (p < 0 || p >= NE_HUB_PORTS)
			break;
		switch (val)
		{
		case F_SUSPEND:
			h->st[p] |= PS_SUSPEND;
			return 0;
		case F_RESET:
			port_reset(h, p);
			return 0;
		case F_POWER:
			h->st[p] |= PS_POWER;
			return 0;
		case F_ENABLE:
			if (h->st[p] & PS_CONNECTION)
				h->st[p] |= PS_ENABLE;
			return 0;
		default:
			return 0;
		}
	case 0x2301:	/* CLEAR_PORT_FEATURE */
		if (p < 0 || p >= NE_HUB_PORTS)
			break;
		switch (val)
		{
		case F_ENABLE:
			h->st[p] &= (uint16_t)~PS_ENABLE;
			return 0;
		case F_SUSPEND:
			h->st[p] &= (uint16_t)~PS_SUSPEND;
			return 0;
		case F_POWER:
			return 0;	/* ports stay powered (no power switching) */
		case F_C_CONNECTION:
		case F_C_ENABLE:
		case F_C_SUSPEND:
		case F_C_OVER_CURRENT:
		case F_C_RESET:
			h->ch[p] &= (uint16_t)~(1u << (val - 16));
			return 0;
		default:
			return 0;
		}
	default:
		break;
	}
	h->stalls++;
	return NE_USB_STALL;
}

/* EP 0x81: the status-change bitmap (bit 0 the hub, bit n port n), or NAK while nothing changed */
static int hub_data(ne_usbdev *dv, int ep, uint8_t *buf, int len, int iso)
{
	ne_hub *h = (ne_hub *)dv;
	int p, map = 0;

	if (ep != 0x81 || iso || len < 1)
		return NE_USB_STALL;
	h->polls++;
	for (p = 0; p < NE_HUB_PORTS; p++)
		if (h->ch[p])
			map |= 1 << (p + 1);
	if (!map)
		return NE_USB_NAK;
	h->reports++;
	buf[0] = (uint8_t)map;
	return 1;
}

static void hub_reset(ne_usbdev *dv)
{
	ne_hub *h = (ne_hub *)dv;
	int p;

	dv->addr = 0;
	h->conf = 0;
	for (p = 0; p < NE_HUB_PORTS; p++)
	{
		h->st[p] = (uint16_t)(h->st[p] & (PS_CONNECTION | PS_LOW_SPEED)) | PS_POWER;
		h->ch[p] = (h->st[p] & PS_CONNECTION) ? 0x0001 : 0;	/* the driver finds what is plugged in */
	}
}

static ne_usbdev *hub_child(ne_usbdev *dv, uint8_t addr)
{
	ne_hub *h = (ne_hub *)dv;
	int p;

	for (p = 0; p < NE_HUB_PORTS; p++)
		if ((h->st[p] & PS_ENABLE) && !(h->st[p] & PS_SUSPEND) && h->down[p] && h->down[p]->addr == addr)
			return h->down[p];
	return 0;
}

void ne_hub_init(ne_hub *h)
{
	int p;

	memset(h, 0, sizeof(*h));
	h->dev.control = hub_control;
	h->dev.data = hub_data;
	h->dev.reset = hub_reset;
	h->dev.child = hub_child;
	for (p = 0; p < NE_HUB_PORTS; p++)
		h->st[p] = PS_POWER;
}

void ne_hub_attach(ne_hub *h, int p, ne_usbdev *d)
{
	if (p < 0 || p >= NE_HUB_PORTS)
		return;
	if (d)
	{
		h->down[p] = d;
		h->st[p] = (uint16_t)((h->st[p] & ~(PS_ENABLE | PS_SUSPEND | PS_LOW_SPEED)) | PS_CONNECTION | PS_POWER |
				      (d->low_speed ? PS_LOW_SPEED : 0));
		h->ch[p] |= 0x0001;
	}
	else
	{
		if (h->st[p] & PS_ENABLE)
			h->ch[p] |= 0x0002;
		h->down[p] = 0;
		h->st[p] = (uint16_t)((h->st[p] & ~(PS_CONNECTION | PS_ENABLE | PS_SUSPEND | PS_LOW_SPEED)) | PS_POWER);
		h->ch[p] |= 0x0001;
	}
}
