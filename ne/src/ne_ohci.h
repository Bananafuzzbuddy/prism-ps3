/* NE's PS2-side USB host controller (OHCI 1.0), as the IOP's usbd sees it at 0x1F801600 (PS2_USB_DESIGN.md).
 * A C port of PCSX2's usb-ohci.cpp (QEMU's OHCI; GPL-2.0+; ref/pcsx2_usb/SOURCE.txt), cut to what a PS2 needs: two
 * root-hub ports, synchronous devices (no USBPacket / async layer), control transfers handed to the device whole.
 * Standalone: no netemu calls, so the same file builds into the NE module and natively on the PC for its tests.
 *
 * Contexts (the module's rule): ne_ohci_read / ne_ohci_write are the register side and NEVER touch IOP RAM (they run
 * in netemu's stop handler, interrupt context). All list work happens in ne_ohci_frames(), which the module calls
 * only inside netemu's IOP pause handshake. Guest memory is little-endian; every access goes through host->rd / wr. */
#ifndef PRISM_NE_OHCI_H
#define PRISM_NE_OHCI_H

#include <stdint.h>

#define NE_OHCI_BASE	0x1F801600u
#define NE_OHCI_END	0x1F801690u	/* netemu decodes 0x1F801600..0x1F80168F */
#define NE_OHCI_IRQ	22		/* IOP interrupt line (netemu 0xb22c8) */
#define NE_OHCI_PORTS	2
#define NE_OHCI_CATCHUP	256		/* most frames one call runs; the rest are skipped and counted. ne48: 32 -> 256, above usbidle 250:
					 * an idle batch runs every frame, so iso TDs queued while idle are not lost (H42) */
#define NE_OHCI_BUSY_US	64000		/* ne45: this long after real work (a packet that wasn't a NAK, a register write) every frame runs on time */
#define NE_OHCI_RAM	0x200000u	/* IOP RAM: every list / buffer address must lie below this */
#define NE_OHCI_BUF	8192		/* one TD's data, staged (PCSX2's usb_buf) */
#define NE_OHCI_CTL	1024		/* one control transfer's data stage, per device */
#define NE_OHCI_CTLS	6		/* ne38: control state slots, one per device (2 ports + a hub's downstream) */

#define NE_USB_NAK	(-1)
#define NE_USB_STALL	(-2)

typedef struct ne_usbdev ne_usbdev;
struct ne_usbdev
{
	/* a whole control transfer: setup[8], then the data stage (len bytes in buf; IN: the device writes buf, OUT: buf
	 * already holds the host's data). -> bytes of IN data stage (0 for OUT / none), or NE_USB_STALL.
	 * SET_ADDRESS is handled here too (the device keeps addr). */
	int (*control)(ne_usbdev *d, const uint8_t setup[8], uint8_t *buf, int len);
	/* one packet on endpoint ep (bit 7 = IN); iso = 1 for an isochronous packet.
	 * -> bytes moved, NE_USB_NAK (retry next frame) or NE_USB_STALL */
	int (*data)(ne_usbdev *d, int ep, uint8_t *buf, int len, int iso);
	void (*reset)(ne_usbdev *d);	/* bus reset: address 0, unconfigured */
	uint8_t addr;			/* current function address */
	uint8_t low_speed;
	/* ne38: a hub: the enabled downstream device at function address addr, or 0. 0 for every other device */
	ne_usbdev *(*child)(ne_usbdev *d, uint8_t addr);
};

typedef struct
{
	void (*rd)(void *ctx, uint32_t iop, void *dst, uint32_t n);		/* IOP RAM bytes (guest little-endian) */
	void (*wr)(void *ctx, uint32_t iop, const void *src, uint32_t n);
	void (*irq)(void *ctx);							/* raise IOP line NE_OHCI_IRQ */
	void *ctx;
} ne_ohci_host;

typedef struct
{
	uint32_t reads, writes, frames, skipped, ctl_td, int_td, bulk_td, iso_td, iso_in_bytes, iso_out_bytes;
	uint32_t naks, stalls, irqs, bad_ed, wdh, dies, nodev;
} ne_ohci_stats;

typedef struct
{
	uint8_t setup[8];
	uint8_t stage;			/* 0 idle (wait SETUP), 1 IN data, 2 OUT data, 3 status */
	uint8_t stall;			/* the request stalled: the next data / status TD gets STALL */
	uint16_t len, pos;		/* data stage: wLength (clamped), bytes moved so far */
	uint8_t buf[NE_OHCI_CTL];
} ne_ohci_ctl;

typedef struct
{
	/* registers (PCSX2's OHCIState fields, same names) */
	uint32_t ctl, old_ctl, status, intr_status, intr, hcca;
	uint32_t ctrl_head, ctrl_cur, bulk_head, bulk_cur, per_cur, done;
	uint32_t fsmps, fi, fit, frt, pstart, lst, rhdesc_a, rhdesc_b, rhstatus;
	uint32_t port_ctrl[NE_OHCI_PORTS];
	ne_usbdev *port[NE_OHCI_PORTS];
	ne_ohci_ctl pctl[NE_OHCI_CTLS];	/* ne38: per device (ctl_dev[k]), was per root port */
	ne_usbdev *ctl_dev[NE_OHCI_CTLS];
	uint32_t fm_number;		/* frame counter (16 bits, as HcFmNumber) */
	uint64_t next_frame_us;		/* when the next frame is due; 0 = not started (set at the first ne_ohci_frames) */
	int done_count;			/* frames until the done queue is written (OHCI DI) */
	int dead;			/* unrecoverable error: no list work until a reset */
	uint8_t pkt[NE_OHCI_BUF];	/* one TD's data, staged */
	const ne_ohci_host *h;
	ne_ohci_stats st;
	/* ne45: each ne_ohci_frames call costs the guest an IOP pause. While nothing moves, the frames run idle_ms at a time
	 * (the frame number then lags by up to that; nothing is skipped). 0 / 1 = every frame, as before */
	uint32_t idle_ms;
	/* ne72: while the port is busy (the game's iso / interrupt TDs queued every frame) the frames still run batch_ms at a
	 * time, so the IOP is paused ~1/batch_ms as often (097t13 netB: ~500 pauses/s with a headset on a hub). A control /
	 * bulk list the guest kicked (enumeration) is still served at once. 0 / 1 = every frame, as before */
	uint32_t batch_ms;
	volatile uint32_t kick;		/* a register write since the last call (stop handler's side) */
	uint64_t busy_us;		/* the last time there was work */
} ne_ohci;

void     ne_ohci_init(ne_ohci *o, const ne_ohci_host *h);
int      ne_ohci_owns(uint32_t addr);
uint32_t ne_ohci_read(ne_ohci *o, uint32_t addr);		/* register side: never touches IOP RAM */
void     ne_ohci_write(ne_ohci *o, uint32_t addr, uint32_t v);	/* register side: never touches IOP RAM */
void     ne_ohci_attach(ne_ohci *o, int port, ne_usbdev *d);	/* d = NULL: disconnect */
int      ne_ohci_due(const ne_ohci *o, uint64_t now_us);		/* 0 = wait; else why: 1 full batch / start, 2 register write,
							 * 3 control / bulk list, 4 SF interrupt on, 5 done queue, 6 work lately */
uint32_t ne_ohci_frames(ne_ohci *o, uint64_t now_us);		/* run due frames (IOP RAM work): -> frames run */

#endif
