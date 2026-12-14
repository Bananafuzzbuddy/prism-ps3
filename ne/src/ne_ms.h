/* ne_ms.h: a virtual USB boot mouse on NE's PS2 USB port (12-08, ne22, PS2_USB_KEYBOARD.md "Mouse").
 * One interface 3/1/2 (HID boot mouse), interrupt IN 0x81: 3-byte boot reports, 4 with the wheel in report protocol.
 * Fed from the real mouse NE claims through netemu's usbd (ne_usbd.c) on usbd's delivery thread (ne_ms_push).
 *
 * No report is ever dropped for a full queue, and a mouse never lags: the producer only ADDS its motion to running
 * totals, the OHCI pass takes what it has not taken yet (clamped to -127..127 per report). Button changes go through
 * a small ring that records the totals at the change, so a click between two guest polls is never lost and lands
 * where the pointer was when it happened. Producer writes tot_* and the ring head; the consumer writes taken_* and
 * the tail (single producer, single consumer, no lock). */
#ifndef PRISM_NE_MS_H
#define PRISM_NE_MS_H

#include <stdint.h>
#include "ne_ohci.h"

#define NE_MS_EP	0x81
#define NE_MS_RING	16		/* button changes waiting for the guest; a power of two */

typedef struct
{
	uint8_t b;
	int32_t x, y, w;		/* the motion totals when the buttons became b */
} ne_ms_evt;

typedef struct
{
	ne_usbdev dev;			/* FIRST member: ne_ohci holds &m->dev */
	uint16_t vid, pid;
	uint8_t cfg, proto, idle, pad;
	/* producer (usbd's delivery thread) */
	volatile int32_t tot_x, tot_y, tot_w;
	uint8_t last_b;
	ne_ms_evt ring[NE_MS_RING];
	volatile uint32_t head, tail;
	/* consumer (the OHCI pass) */
	int32_t taken_x, taken_y, taken_w;
	uint8_t cur_b;
	uint8_t cur[4];			/* the last report the guest got (GET_REPORT) */
	uint32_t ctl, ctl_stall, pushed, clicks, dropped_full, served, naks, odd;
} ne_ms;

void ne_ms_init(ne_ms *m);
void ne_ms_ids(ne_ms *m, uint16_t vid, uint16_t pid);	/* before the device is attached to a port */
/* one boot report from the real mouse: buttons, dx, dy (and wheel when n >= 4) */
void ne_ms_push(ne_ms *m, const uint8_t *rep, int n);

#endif
