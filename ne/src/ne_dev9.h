#ifndef PRISM_NE_DEV9_H
#define PRISM_NE_DEV9_H
#include "ne.h"

/* [NE_XBUF_BASE, NE_XBUF_END): the adapter's state + FIFOs + queues, above the module's data window, below the end of
 * ra_data_rw. netemu's boot clear is patched to zero it every boot (tools/ne_patch.py CLEAR_END). */
#define NE_XBUF_BASE		0x31D0000ULL
#define NE_XBUF_END		0x3200000ULL
/* ne16: the .cht file and its pair table (ne_cht.c) take XBUF's unused tail; the adapter's state (65008 bytes on ne15)
 * must end below it, and install checks only the adapter's part for zero (the table is written after install). */
#define NE_CHT_BASE		0x31F0000ULL
#define NE_CHT_END		NE_HCP_BASE
/* ne67hcp (usbhs step 1): the host-controller snapshot (ne_hcprobe.c), between the .cht area's end (0x31FB001) and
 * 0x31FB100 (where ne65cht's cheat state starts in that line). Zeroed by the boot clear like all of XBUF. */
#define NE_HCP_BASE		0x31FB040ULL
#define NE_HCP_END		0x31FB100ULL
/* ne73cht (12-20): ne65cht's user-cheat state (ne_cheat.c), from the HCP snapshot's end to the Wi-Fi buffers */
#define NE_CHEAT_BASE		NE_HCP_END
#define NE_CHEAT_END		NE_WL_BASE
/* W7 (12-15): the Wi-Fi driver's buffers (ne_wl.c) take the patch table's unused tail (it uses 45 KB) */
#define NE_WL_BASE		0x31FB800ULL
#define NE_WL_END		NE_XBUF_END
/* 12-04: the PS2 USB port's state (ne_usbh.c: OHCI + headset + mic ring, ~19 KB) takes XBUF's middle 64 KB; the module's
 * own .bss had ~4.6 KB left before NE_DATA_END. The adapter's state must end below it (asserted in ne_dev9.c). */
#define NE_USBH_BASE		0x31E0000ULL
/* L2 (dns=, ne_dnsr.c): its state (the server, the question map, the counts) in the 528 bytes between the adapter's state
 * (65008 bytes, 12-21) and the USB port's: the module's .bss is full. Zeroed by the boot clear like all of XBUF. */
#define NE_DNSR_BASE		0x31DFE00ULL
#define NE_DNSR_END		NE_USBH_BASE
#define NE_USBH_END		NE_UHS_BASE
/* ne68uhs (usbhs step 2): our EHCI0 controller page (QHs, qTDs, small buffer, state), page-aligned, mapped for UHC0's
 * device. The USB-port state above is 60096 bytes (12-18) and ends at 0x31EEAC0; its own assert keeps it below. */
#define NE_UHS_BASE		0x31EF000ULL
#define NE_UHS_END		NE_CHT_BASE
#define NE_STOP_SLOT_BOOT	0x720DB8ULL	/* what boot 0x1ec84 puts in slot 0xb241c0: {0x11f18c, toc 0x751280} */

typedef struct
{
	u32 reads, writes, first_addr, irqs, tx, tx_err, tx_drop, rx, rx_drop, rx_other, ticks, dma, dma_big, stop_thr1;
	u32 last_rd, ph[3], ch8_chcr, ch8_bcr, dir_guess, irq_again;
} ne_dev9_stats;

extern ne_dev9_stats ne_dev9;
extern int ne_dev9_dma;
extern int ne_dev9_live;		/* = cfg udp: a counters datagram every second from timer 13 */		/* cfg dma=1: ch8 through SB_SIO2's tail (a console experiment) */

int  ne_dev9_install(const u8 mac[6]);
/* 12-04: the stop handler is static (d9_stop); the slot belongs to ne_stop.c */
void ne_dev9_poll(void);
int  ne_dev9_on(void);		/* ne66ns: the adapter is installed (its poll also drains the NIC) */
u64  ne_dev9_timer(u64 a, u64 b);
int  ne_dev9_arm(void);
u64  ne_dev9_mbox(u64 ls, u64 value);
void ne_dev9_log(void);
/* W7: the adapter on Wi-Fi (ne_wl.c). tx: the PS2's next frame copied out, 0 = none. rx: one received frame */
u32  ne_dev9_wl_tx(u8 *to, u32 max);
void ne_dev9_wl_rx(const u8 *f, u32 n);

#endif
