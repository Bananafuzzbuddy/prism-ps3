/* ne_kb.h: a virtual USB boot keyboard on NE's PS2 USB port (12-08, PS2_USB_KEYBOARD.md). The guest's Sony
 * USBKB.IRX (Resident Evil Outbreak loads it from its disc) matches any HID interface 3/1/1, so the device is a plain
 * boot keyboard: one interface, one interrupt IN endpoint 0x81, 8-byte boot reports, LEDs by SET_REPORT.
 * Reports come from the real keyboard NE claims through netemu's usbd (ne_usbd.c) on usbd's delivery thread
 * (ne_kb_push); the OHCI pass takes them one per poll (data), so a press and its release are never merged. */
#ifndef PRISM_NE_KB_H
#define PRISM_NE_KB_H

#include <stdint.h>
#include "ne_ohci.h"

/* The guest sees the REAL keyboard's VID/PID (ne_kb_ids, from the device NE claimed): no made-up or test ids on a
 * device testers get (ne_usb.h: pid.codes test PIDs are never for redistribution). */
#define NE_KB_EP	0x81
#define NE_KB_RING	32		/* reports waiting for the guest; must be a power of two */

typedef struct
{
	ne_usbdev dev;			/* FIRST member: ne_ohci holds &k->dev */
	uint16_t vid, pid;
	uint8_t cfg, proto, idle, leds;
	uint8_t last[8];		/* the last report pushed (duplicates are dropped: a boot keyboard repeats them) */
	uint8_t ring[NE_KB_RING][8];
	volatile uint32_t head, tail;	/* head: written by ne_kb_push only; tail: by the OHCI pass only */
	uint8_t cur[8];			/* the last report the guest got (GET_REPORT) */
	uint32_t ctl, ctl_stall, pushed, dropped_full, served, naks, set_report, odd;
} ne_kb;

void ne_kb_init(ne_kb *k);
void ne_kb_ids(ne_kb *k, uint16_t vid, uint16_t pid);	/* before the device is attached to a port */
/* one report from the real keyboard: n bytes (8 = boot; 9 with a leading report id 1 is accepted too) */
void ne_kb_push(ne_kb *k, const uint8_t *rep, int n);

#endif
