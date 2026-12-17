/* netemu_pad part A: PS button for pads without their own row in netemu's pad-table list (GPL-3.0, own code). */
#ifndef PRISM_NE_PADPS_H
#define PRISM_NE_PADPS_H

/* cfg key padps=1 calls this once from module init. 0 = on (or already on), -1 = stock mismatch / readback failed. */
int ne_padps_init(void);

#endif
