/* L2 (Prism 1.00, lr/netemu_dnsr/SPEC_L2_dns_redirect.md): cfg dns=a.b.c.d sends the PS2's DNS questions (IPv4 / UDP to
 * port 53) to that server and gives its answers back the address the PS2 asked. Empty or bad = off: no frame changes. */
#ifndef PRISM_NE_DNSR_H
#define PRISM_NE_DNSR_H
#include "ne.h"
#include "ne_dev9.h"

#define ne_dnsr_ip	(*(volatile u32 *)NE_DNSR_BASE)	/* 0 = off (the default; the boot clear zeroes it) */

int  ne_dnsr_cfg(const char *k, const char *v);	/* a cfg line: 1 = ours */
void ne_dnsr_start(void);			/* one log line: on, or a bad value (off) */
/* both run under ne_dev9's smap lock (the map has one writer at a time); they never drop or consume a frame */
void ne_dnsr_tx(u8 *f, u32 n);			/* a frame the PS2 sends (the queued copy) */
void ne_dnsr_rx(u8 *f, u32 n);			/* a frame for the PS2, just before smap_rx */
void ne_dnsr_log(void);
#endif
