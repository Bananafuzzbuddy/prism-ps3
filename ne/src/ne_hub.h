/* ne38: a USB 1.1 hub on the PS2 side (guest), so three devices fit on the PS2's two ports: on a real PS2 a hub in one
 * port is how a keyboard, a mouse and a headset are used together. Standalone like ne_ohci.c (no netemu calls).
 * The hub's own requests (standard + hub class) and its status-change interrupt endpoint 0x81; the OHCI reaches the
 * downstream devices through dev.child (ne_ohci.c find_dev). Ports are 0-based here, 1-based on the wire. */
#ifndef PRISM_NE_HUB_H
#define PRISM_NE_HUB_H

#include "ne_ohci.h"

#define NE_HUB_PORTS	4

typedef struct
{
	ne_usbdev dev;			/* FIRST: the OHCI's view of the hub */
	ne_usbdev *down[NE_HUB_PORTS];
	uint16_t st[NE_HUB_PORTS];	/* wPortStatus */
	uint16_t ch[NE_HUB_PORTS];	/* wPortChange */
	uint8_t conf;
	uint32_t reqs, stalls, resets, polls, reports;
} ne_hub;

void ne_hub_init(ne_hub *h);
/* plug d into downstream port p (0..3), or unplug (d = 0): a connect / disconnect the guest's hub driver sees */
void ne_hub_attach(ne_hub *h, int p, ne_usbdev *d);

#endif
