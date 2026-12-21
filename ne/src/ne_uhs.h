#ifndef PRISM_NE_UHS_H
#define PRISM_NE_UHS_H
/* ne68uhs (usbhs step 2, STEP2_DESIGN.md): our own polled EHCI0 host for the game stick, cfg usbhs (default 0).
 *   usbhs=1  stage A: the DMA hypercalls on UHC0's device only (allocate, map, unmap, free); no controller register written
 *   usbhs=2  the takeover: after the 1.1 path has opened the ISO, the stick moves to EHCI0; everything else goes back to
 *            OHCI0 (PORT_OWNER). Any failure gives EHCI0 back (halted, CONFIGFLAG 0) and the 1.1 path carries on. */
#include "ne.h"
#include "ne_usb.h"

extern u32 ne_uhs_mode;			/* the cfg key */
extern ne_dev *ne_uhs_dev;		/* the stick on EHCI0 while ours, else NULL */

int  ne_uhs_stage_a(void);		/* usbhs=1: 0 = every hypercall answered 0 */
int  ne_uhs_take(const ne_dev *stick);	/* usbhs=2: 0 = the stick is ne_uhs_dev, alive; else given back */
void ne_uhs_release(const char *why);	/* RS 0, halted, CONFIGFLAG 0, DMA unmapped + freed; safe to call twice */
void ne_uhs_tick(void);			/* netemu's USB threads (h_usleep): register-only port watcher */
void ne_uhs_log(void);			/* the summary line (thread context) */

/* the transfers, as ne_usbd's: 0, LR_E_XACT (stall or bus error), LR_E_TIMEOUT, LR_E_NODEV */
int  ne_uhs_ctrl(u8 rt, u8 req, u16 val, u16 idx, void *buf, u16 len, int *count);
int  ne_uhs_bulk(int in, void *buf, int len, int *count);
#endif
