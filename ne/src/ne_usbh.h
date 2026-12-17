/* ne_usbh.h: the PS2's USB port under netemu, served by NE (PS2_USB_DESIGN.md; stage 1: one virtual Logitech headset
 * on root-hub port 1). Contexts: ne_usbh_cfg / _off / _install / _report = thread context (MECHA); the stop handler =
 * netemu's external-interrupt context; ne_usbh_pass = netemu's real-OHCI service (from h_usleep at 0x75E0C / 0x75F84,
 * inside its sc 5 ... sc 6 section: no usbd calls, no log); ne_usbh_live = any. */
#ifndef PRISM_NE_USBH_H
#define PRISM_NE_USBH_H

#include "ne.h"

#define NE_USBH_SITE_A		0x75E10ULL	/* return address of the `bl usleep` at 0x75E0C (HCD service, pass skipped) */
#define NE_USBH_SITE_B		0x75F88ULL	/* return address of the `bl usleep` at 0x75F84 (HCD service, after its pass) */
#define NE_USBH_IOP_RAM		0x400000000ULL	/* the IOP's 2 MB as netemu's PPU code sees it (re note sect. 1.4) */
#define NE_USBH_IOP_SZ		0x200000u
#define NE_USBH_PAUSE_REQ	0x11E898ULL	/* IOP pause: request (fatal if one is open: re note sect. 8 c) */
#define NE_USBH_PAUSE_OK	0x11E834ULL	/* -> 1 once the IOP is paused */
#define NE_USBH_PAUSE_END	0x11E7E8ULL	/* release */
#define NE_USBH_PAUSE_SPINS	20000u		/* ~0.5 ms of polls on the console; a timeout leaves the request open for the next pass */
#define NE_USBH_S_SLOT		0x2446550ULL	/* netemu's model state pointer S; its run flag (u32) is at S + 22376 */
#define NE_USBH_S_RUN		22376u
#define NE_USBH_SNR1		0x4005400CULL	/* SPE0 Signal Notification 1: 1 << line raises an IOP interrupt */

typedef struct
{
	u32 passes, pass_gap_max_us, frames, pause_to, bad_addr, stops_r, stops_w, irqs, netemu_run;
	u32 pico_xfers, pico_errs, pico_bytes;
	u32 pitch, under, over, rate;	/* copied from the mic state at the end of each pass (for the live line and tests) */
	u32 pico_last;			/* the last error code a Pico transfer completed with (12-04) */
	u32 kb_xfers, kb_errs, kb_last, kb_vidpid;	/* 12-08: the real keyboard's transfers (kb=on) */
	u32 ms_xfers, ms_vidpid;			/* ne22: the real mouse's (ms=on) */
	u32 tb_samples;				/* ne23: mono samples a real headset pushed (hs=usb) */
	u32 port1, plugs;
	u32 ga_pcm, ga_lsr, ga_cmp_ok, ga_cmp_bad;	/* ne39: game-audio structs read from the PCM region / the LS; checks */
	u32 _ne39_pad;			/* ne30: guest port 1's device (0 free, 1 headset, 2 mouse, 3 tone/pico), connects + disconnects */
} ne_usbh_stats;

extern ne_usbh_stats ne_usbh;

int  ne_usbh_cfg(const char *k, const char *v);	/* "hs" = off|tone|pico|usb, "kb" / "ms" = on|off -> 1; else 0 */
void ne_usbh_off(void);				/* the cfg is not for this launch: hs off */
int  ne_usbh_jup(void);		/* W7: the jup= mode */
int  ne_usbh_on(void);				/* 1 when hs is tone or pico */
int  ne_usbh_install(void);			/* -> 0 installed, 1 hs off (nothing done), <0 why not */
int  ne_usbh_wants_usb(void);			/* 1 for hs=pico: NE's LDD must be registered even in mode net */
void ne_usbh_pass(u64 lr);			/* from h_usleep: runs only for NE_USBH_SITE_A / _B */
int  ne_usbh_live(char *out, int max);		/* "usb live: ..." -> length */
void ne_usbh_report(const char *when);		/* lr_log, thread context */

#endif
