/* ne17 (12-01): netemu's USB code's sleeps, counted by site and shortened on request (ne_usl.c) */
#ifndef PRISM_NE_USL_H
#define PRISM_NE_USL_H

#define NE_USL_SITES	48	/* distinct sites counted (62 are hooked; the rest share one "other" row) */
#define NE_USL_CFG	8	/* usbsite= entries */

int ne_usl_cfg(const char *k, const char *v);	/* 1 = the key was usbms / usbsite */
u64 h_usleep(u64 us, u64 lr);			/* the loader's ne_tr_usleep: -> the us netemu then sleeps */
void ne_usl_off(void);				/* ne18: drop usbms / usbsite (cfg for another title) */
void ne_usl_report(const char *when);		/* thread context: the table, biggest first */

#endif
