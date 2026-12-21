/* ne66ns: PS2 images streamed from a ps3netsrv server (NS_SPEC.md). cfg keys ns=<ip>[:port] nsfile=</PS2ISO/X.ISO> nsip=<our ip>. */
#ifndef PRISM_NE_NS_H
#define PRISM_NE_NS_H

#include "ne.h"

int  ne_ns_cfg(const char *k, const char *v);	/* a cfg line: 1 = one of ours (stored in the shared scratch) */
int  ne_ns_cfg_check(int mode_iso);		/* after the cfg: 1 = net mode wanted and well formed; else 0, with one log line if any key was given */
int  ne_ns_start(void);				/* after the NIC is up: starts RX if needed, arms the demux; 1 = running */
void ne_ns_stop(void);
int  ne_ns_probe_wanted(void);			/* cfg nsprobe=1 */
void ne_ns_probe(void);				/* connect, open, sector 16: one log line (caller then ne_ns_stop) */
int  ne_ns_open(u64 *size);			/* (re)connect from scratch and open nsfile; the size */
int  ne_ns_read(u64 off, u8 *dst, u32 len);	/* same contract as lr_file_read: zero past the end, 0 = ok */

#endif
