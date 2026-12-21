/* ne_hcprobe: one read-only snapshot of the PS3-side USB host controllers (usbhs step 1). cfg hcprobe=1. */
#ifndef PRISM_NE_HCPROBE_H
#define PRISM_NE_HCPROBE_H

#include "ne.h"

extern u32 ne_hcprobe_on;
void ne_hcprobe_snap(int dev);	/* our LDD's attach, usbd's USB thread: reads only, no log */
void ne_hcprobe_log(void);	/* setup's thread, after the device is chosen */

#endif
