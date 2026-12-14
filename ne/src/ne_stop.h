/* ne_stop.h: netemu's IOP device-register stop (slot 0xb241c0 -> 0x11f18c at boot; lr/re_notes/netemu_dev9_route sect.
 * 2a) has ONE owner. The DEV9 adapter (ne_dev9.c) and the PS2 USB port (ne_usbh.c) each add a handler; everything no
 * handler serves chains to netemu's own handler, as before. Handlers run in netemu's external-interrupt context
 * (ne_dev9.c's header): no IOP RAM, no sleep, no log, no usbd. (PLAN_USB_hs1.md Task 6, 12-04) */
#ifndef PRISM_NE_STOP_H
#define PRISM_NE_STOP_H

#include "ne.h"

#define NE_STOP_HANDLERS	4

/* addr = IOP address, code 1 = read / 2 = write, w = bytes (1, 2 or 4), wdata = the value a write carries.
 * Serve it: return 1 and, for a read, set *rdata. Not ours: return 0. */
typedef int (*ne_stop_fn)(u32 addr, int code, int w, u32 wdata, u32 *rdata);

int ne_stop_add(ne_stop_fn f);		/* the first call swaps the slot. -> 0; -3 slot not netemu's; -4 table full */
u64 ne_stop(u64 ls, u64 code);		/* the slot's target (netemu calls it through its descriptor) */

#endif
