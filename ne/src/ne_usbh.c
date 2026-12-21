/* ne_usbh: see ne_usbh.h and PS2_USB_DESIGN.md. The PS2's USB port (IOP 0x1F801600..0x1F80168F) is answered by
 * ne_ohci through ne_stop's slot; root-hub port 1 holds the virtual Logitech headset (ne_hs + lr-34's hs_dev), whose
 * mic is ne_mic (a 1000 Hz tone, or the Pico's stream).
 *
 * Where each piece of work runs (the rule that keeps it safe; re note sect. 8):
 *  - usbh_stop: netemu's external-interrupt context. Register state only (ne_ohci_read / _write never touch IOP RAM);
 *    the interrupt is one store to SPE0 SNR1, as ne_dev9 raises line 13.
 *  - ne_usbh_pass: netemu's real-OHCI service, through the usleep hook at 0x75E0C / 0x75F84. Every IOP RAM access
 *    (lists, buffers, HCCA) happens here, between netemu's own pause calls, as its model's pass 0xb6d3c does. That
 *    handshake is not re-entrant (a second request is fatal): one pass at a time, and only while NE owns the window
 *    (then netemu's own model, its only other user, stays idle: its run flag S+22376 is set only by a guest write).
 *  - no usbd call from the pass (it runs inside netemu's sc 5 section, with the real controller's MIE off).
 * Shared register state is under one spinlock with MSR[EE] off; while the IOP is paused it issues no register stops. */
#include "ne_hub.h"
#include "ne_pm.h"
#include "ne.h"
#include "ne_libc.h"
#include "lr.h"
#include "ne_entry.h"
#include "ne_stop.h"
#include "ne_ohci.h"
#include "ne_mic.h"
#include "ne_hs.h"
#include "ne_kb.h"
#include "ne_ms.h"
#include "ne_usbh.h"
#include "ne_dev9.h"		/* NE_USBH_BASE */
#include "ne_usb.h"		/* the Pico: ne_pico_enable */
#include "ne_net.h"		/* the LAN port status */
#include "ne_wl.h"
#include "ne_uhs.h"

#define PICO_SAMPLES	256

ne_usbh_stats ne_usbh;

/* The state lives at a fixed place in the adapter's buffer window (ne_dev9.h NE_USBH_BASE): the module's .bss had
 * ~4.6 KB left, this is ~19 KB. netemu's patched boot clear zeroes it every boot, like the adapter's. */
typedef struct
{
	ne_ohci o;
	ne_hs hs;
	ne_mic mic;
	u8 pico_buf[2][512] __attribute__((aligned(64)));	/* NE's two Pico bulk transfers (ne_usbd.c) */
	int16_t pico_s[256];					/* one transfer's samples, host order */
	ne_kb kb;						/* 12-08: the guest's keyboard (kb=on), port 2 */
	ne_ms ms;						/* ne22: the guest's mouse (ms=on), port 1 when no headset */
	ne_hub hub;						/* ne38: the guest's hub on port 1 (hub=on): headset + mouse */
	ne_hid hid __attribute__((aligned(64)));		/* NE's claim of the real keyboard / mouse (ne_usbd.c) */
	ne_tb tb __attribute__((aligned(64)));			/* ne23: NE's claim of a real UAC1 headset (ne_tb.c) */
	ne_jup jup __attribute__((aligned(64)));		/* the slim's Wi-Fi chip (ne_jup.c) */
} usbh_state;
typedef char usbh_state_fits[(sizeof(usbh_state) <= NE_USBH_END - NE_USBH_BASE) ? 1 : -1];
#define U	(*(usbh_state *)NE_USBH_BASE)

static int mode;			/* 0 off, 1 tone, 2 pico */
static int hs_usb;			/* ne23: hs=usb: the mic ring is fed by a real USB headset (mode NE_MIC_PICO) */
static int kb_on;			/* 12-08: kb=on: a real USB keyboard -> the guest's USB keyboard */
static int ga_touch;		/* ne42: pcmtouch=1 (see ne_tb_ga_touch_first) */
static int ga_off;			/* ne25: ga=off: no game audio in the dongle's speaker (chat only) */
static int hub_cfg = -1;		/* ne38: hub=on / off; -1 = not given: on when hs, kb and ms are all on */
static int hub_on;			/* ne38: port 1 holds the guest's hub; headset on its port 1, mouse on its port 2 */
static int hub_hs, hub_ms;		/* ne38: what is plugged into the hub now */
#define UHD __attribute__((section(".data")))	/* ne44: .bss is full, .data has room (as ne_pm.c PMD) */
static int jup_on UHD;			/* 0, or NE_WL_*: the slim's Wi-Fi chip is used (ne_jup.c, ne_wl.c) */
static int wifi_cfg UHD;		/* wifi=auto (1): Wi-Fi when no LAN cable is in; wifi=on (2): always; off / no key: LAN only */
static u64 kb_log_us UHD;			/* ne21b: the next HDD log line of the keyboard's state */
static volatile int kb_pending;		/* 1: the real keyboard is reading; the pass attaches the guest's (then 2) */
static int ms_on;			/* ne22: ms=on: a real USB mouse -> the guest's USB mouse (port 1; not with a headset) */
static volatile int ms_pending;		/* 1: the real mouse is reading; the pass attaches the guest's (then 2) */
static u8 leds_seen;			/* ne22: the guest keyboard's LEDs last handed to ne_usbd */
static int installed;
static int usb_set;			/* ne30: the cfg named hs, kb or ms (else all on: devices appear as they are plugged in) */
static int p0;				/* ne30: guest port 1: 0 free, 1 headset (hs=usb), 2 mouse, 3 headset (tone / pico) */
static int kb_att;			/* ne30: the guest's keyboard is on port 2 */
static u32 plugs;			/* ne30: guest port connects + disconnects */
static u64 log_t0 UHD;			/* ne30: the first state line (5 s apart for a minute, then 30 s; at once on a change) */
static u64 last_line UHD;
/* ne44: the HDD log write from this thread stalls usbd (mic AND speaker, 20-130 ms) when the game reads the same disk
 * (ne43 SOCOM II: exactly 1 resync per state line, 11 of 11; RE Outbreak ~50 ms a line even 30 s apart; Half-Life from
 * USB: none). While the real headset streams, the lines stay in RAM; the file is written while the PS menu is open
 * (Quit Game goes through it), at most every 5 s, or when the headset goes. cfg logflush=1: write at each line (old). */
/* ne45: SOCOM II ticked and lagged on the TV with nothing but this port on (12-12 run D) and was clean with it off: the
 * pass paused the IOP every 1 ms frame even with the game's headset idle (netemu's own model returns before its pause when
 * no device is attached). idle_cfg = how many frames an idle port lets pile up per pause (usbidle=N; 1 = the old way) */
static u32 idle_cfg UHD = 250;	/* ne48: 250 (ne47 console run: crackles almost gone at 250; a real kb / mouse still caps it at 8) */
static u32 pz_n UHD, pz_us UHD, pz_max UHD;	/* pauses, us from request to release, the longest */
static u32 batch_cfg UHD = 4;		/* ne72: usbbatch=N, frames per pause while busy (1 = every frame, the old way) */
static u32 pz_hold UHD, pz_hold_max UHD;	/* ne72: of pz_us, granted to released (the IOP held) */
static u32 pz_wait UHD;				/* ne46: of pz_us, request to granted */
static u32 pz_why[7] UHD;			/* ne46: pauses by ne_ohci_due's reason */
static u64 pz_t0 UHD;
static int log_always UHD, log_held UHD;
static u64 fl_us UHD;			/* when the file was last written */
static u32 menu_seen UHD, fl_n UHD, fl_last UHD, fl_max UHD;	/* footer labels at the last line; writes, the last and longest (us) */
static u32 seen_probes, seen_attaches, seen_plugs, seen_ready;
static int pause_open;			/* an IOP pause request is outstanding (only the pass touches it) */
static volatile int lk;
static u64 last_pass_us;

static const ne_fdesc d_pause_req = { NE_USBH_PAUSE_REQ, NE_TOC };
static const ne_fdesc d_pause_ok = { NE_USBH_PAUSE_OK, NE_TOC };
static const ne_fdesc d_pause_end = { NE_USBH_PAUSE_END, NE_TOC };

/* ------------------------------------------------------------------ cfg */

int ne_usbh_cfg(const char *k, const char *v)
{
	if (!strcmp(k, "kb"))
	{
		usb_set = 1;
		kb_on = !strcmp(v, "on") || !strcmp(v, "1");
		return 1;
	}
	if (!strcmp(k, "ms"))
	{
		usb_set = 1;
		ms_on = !strcmp(v, "on") || !strcmp(v, "1");
		return 1;
	}
	if (!strcmp(k, "jup"))
	{
		jup_on = !strcmp(v, "9") ? 9 : !strcmp(v, "10") ? 10 : !strcmp(v, "11") ? 11 : 0;	/* bench: NE_WL_SCAN, _JOIN, _DATA */
		return 1;
	}
	if (!strcmp(k, "wifi"))
	{
		wifi_cfg = !strcmp(v, "auto") ? 1 : !strcmp(v, "on") || !strcmp(v, "1") ? 2 : 0;
		return 1;
	}
	if (!strcmp(k, "hub"))
	{
		hub_cfg = !strcmp(v, "on") || !strcmp(v, "1");
		return 1;
	}
	if (!strcmp(k, "usbidle"))
	{
		u32 n = 0;

		while (*v >= '0' && *v <= '9')
			n = n * 10 + (u32)(*v++ - '0');
		idle_cfg = n < 1 ? 1 : n > 250 ? 250 : n;	/* ne47: up to 250 (12-12 ne46 run: 60 pauses/s, small crackles left) */
		return 1;
	}
	if (!strcmp(k, "usbbatch"))
	{
		u32 n = 0;

		while (*v >= '0' && *v <= '9')
			n = n * 10 + (u32)(*v++ - '0');
		batch_cfg = n < 1 ? 1 : n > 32 ? 32 : n;
		return 1;
	}
	if (!strcmp(k, "logflush"))
	{
		log_always = !strcmp(v, "on") || !strcmp(v, "1");
		return 1;
	}
	if (!strcmp(k, "pcmtouch"))
	{
		ga_touch = !strcmp(v, "on") || !strcmp(v, "1");
		return 1;
	}
	if (!strcmp(k, "ga"))
	{
		ga_off = !strcmp(v, "off") || !strcmp(v, "0");
		return 1;
	}
	if (strcmp(k, "hs"))
		return 0;
	usb_set = 1;
	hs_usb = !strcmp(v, "usb");
	mode = !strcmp(v, "tone") ? NE_MIC_TONE : !strcmp(v, "pico") || hs_usb ? NE_MIC_PICO : 0;
	return 1;
}

void ne_usbh_off(void)
{
	mode = 0;
	hs_usb = 0;
	kb_on = 0;
	ms_on = 0;
	jup_on = 0;
	wifi_cfg = 0;
}

int ne_usbh_jup(void)
{
	return jup_on;
}

/* After net init, before the USB start: LAN or Wi-Fi for the PS2's network adapter. lv1's port status is 0 with no cable
 * in (our slim: 0 out, 0x43 in). Without a usable network name nothing is asked of the chip. */
static void wifi_pick(void)
{
	if (jup_on >= NE_WL_SCAN)
		ne_wl_cred_read();		/* the bench modes */
	if (jup_on || !wifi_cfg)
		return;
	if (wifi_cfg == 1 && ne_net.port_status)
	{
		lr_log("wl: a LAN cable is in: the PS2 network adapter stays on LAN\n");
		return;
	}
	ne_wl_cred_read();
	if (ne_wl_cred_ok())
		jup_on = NE_WL_DATA;
}

int ne_usbh_on(void)
{
	wifi_pick();
	if (!usb_set)
	{
		/* ne30 (Bananafuzzbuddy 12-10): no hs / kb / ms in the cfg: watch for all of them; each appears to the game when it is
		 * plugged in and goes when it is pulled */
		usb_set = 2;
		hs_usb = 1;
		mode = NE_MIC_PICO;
		kb_on = 1;
		ms_on = 1;
	}
	return mode != 0 || kb_on || ms_on || jup_on;
}

/* ------------------------------------------------------------------ the controller's host side */

static u64 ee_off(void)
{
	u64 msr;

	__asm__ volatile("mfmsr %0" : "=r"(msr));
	__asm__ volatile("mtmsrd %0,1" :: "r"(msr & ~0x8000ULL) : "memory");	/* EE off (L=1: EE/RI only) */
	return msr;
}

static void ee_restore(u64 msr)
{
	__asm__ volatile("mtmsrd %0,1" :: "r"(msr) : "memory");
}

static u64 lock(void)
{
	u64 msr = ee_off();

	while (__sync_lock_test_and_set(&lk, 1))
		;
	return msr;
}

static void unlock(u64 msr)
{
	__sync_lock_release(&lk);
	ee_restore(msr);
}

/* IOP RAM: only ever called from inside ne_ohci_frames, i.e. inside the pass, inside the pause */
static void h_rd(void *ctx, uint32_t a, void *d, uint32_t n)
{
	const volatile u8 *s = (const volatile u8 *)(NE_USBH_IOP_RAM + a);
	u8 *o = (u8 *)d;
	uint32_t i;

	(void)ctx;
	if (a >= NE_USBH_IOP_SZ || n > NE_USBH_IOP_SZ - a)
	{
		ne_usbh.bad_addr++;
		for (i = 0; i < n; i++)
			o[i] = 0;
		return;
	}
	for (i = 0; i < n; i++)
		o[i] = s[i];
}

static void h_wr(void *ctx, uint32_t a, const void *src, uint32_t n)
{
	volatile u8 *d = (volatile u8 *)(NE_USBH_IOP_RAM + a);
	const u8 *s = (const u8 *)src;
	uint32_t i;

	(void)ctx;
	if (a >= NE_USBH_IOP_SZ || n > NE_USBH_IOP_SZ - a)
	{
		ne_usbh.bad_addr++;
		return;
	}
	for (i = 0; i < n; i++)
		d[i] = s[i];
}

static void h_irq(void *ctx)
{
	(void)ctx;
	ne_usbh.irqs++;
	*(volatile u32 *)NE_USBH_SNR1 = 1u << NE_OHCI_IRQ;
}

static const ne_ohci_host host = { h_rd, h_wr, h_irq, 0 };

/* ------------------------------------------------------------------ the register side (interrupt context) */

static int usbh_stop(u32 addr, int code, int w, u32 wdata, u32 *rdata)
{
	u32 a4 = addr & ~3u, sh = (addr & 3u) * 8;
	u64 msr;

	if (!ne_ohci_owns(addr))
		return 0;
	msr = lock();
	if (code == 1)
	{
		u32 v = ne_ohci_read(&U.o, a4);

		*rdata = w == 4 ? v : (v >> sh) & (w == 1 ? 0xffu : 0xffffu);
		ne_usbh.stops_r++;
	}
	else
	{
		ne_ohci_write(&U.o, a4, w == 4 ? wdata : wdata << sh);	/* the OHCI is 32-bit; usbd writes words */
		ne_usbh.stops_w++;
	}
	unlock(msr);
	return 1;
}

/* ------------------------------------------------------------------ the Pico's bytes (usbd's delivery thread) */

#define pico_s	U.pico_s			/* one producer thread; keeps the delivery thread's stack small */

static void pico_sink(int result, const u8 *buf, int count)
{
	int n, i;

	if (result)
	{
		ne_usbh.pico_errs++;
		ne_usbh.pico_last = (u32)result;	/* netemu's own code (UNKNOWN until a console shows it) */
	}
	if (count <= 0)
		return;
	ne_usbh.pico_xfers++;			/* bytes are data whatever the result (12-04 console run 2) */
	ne_usbh.pico_bytes += (u32)count;
	n = count / 2;
	if (n > PICO_SAMPLES)
		n = PICO_SAMPLES;
	for (i = 0; i < n; i++)
		pico_s[i] = (int16_t)(buf[2 * i] | buf[2 * i + 1] << 8);
	ne_mic_push48k(&U.mic, pico_s, (uint32_t)n);
}

/* ne23: the real headset's mic, mono 48 kHz (usbd's delivery thread) */
static void tb_sink(int status, const int16_t *mono, int n)
{
	(void)status;
	ne_usbh.tb_samples += (u32)n;
	ne_mic_push48k(&U.mic, mono, (uint32_t)n);
}

int ne_usbh_wants_usb(void)
{
	return mode == NE_MIC_PICO || kb_on || ms_on || jup_on;
}

/* 12-08 / ne22: the real keyboard and mouse (usbd's delivery thread): no lr_log, no waits */
static void hid_sink(int role, const u8 *buf, int count)
{
	if (count <= 0)
		return;
	if (role == NE_HID_KB)
	{
		ne_usbh.kb_xfers++;
		ne_kb_push(&U.kb, buf, count);
	}
	else
	{
		ne_usbh.ms_xfers++;
		ne_ms_push(&U.ms, buf, count);
	}
}

static void hid_ids(int role, u16 vid, u16 pid)
{
	if (role == NE_HID_KB)
	{
		ne_usbh.kb_vidpid = (u32)vid << 16 | pid;
		ne_kb_ids(&U.kb, vid, pid);
		__asm__ volatile("sync" ::: "memory");
		if (!kb_pending)
			kb_pending = 1;
		return;
	}
	ne_usbh.ms_vidpid = (u32)vid << 16 | pid;
	ne_ms_ids(&U.ms, vid, pid);
	__asm__ volatile("sync" ::: "memory");
	if (!ms_pending)
		ms_pending = 1;
}

/* ------------------------------------------------------------------ install (thread context) */

int ne_usbh_install(void)
{
	int r;

	if (!mode && !kb_on && !ms_on && !jup_on)
		return 1;
	if (installed)
		return 0;
	ne_ohci_init(&U.o, &host);
	if (mode)
	{
		ne_mic_init(&U.mic, (ne_mic_src)mode);
		ne_hs_init(&U.hs, &U.mic);
		if (hs_usb)
			U.hs.spk_sink = ne_tb_spk_push;	/* ne25: the game's chat -> the dongle's speaker */
		else
		{
			ne_ohci_attach(&U.o, 0, &U.hs.dev);	/* tone / pico: there from the start */
			p0 = 3;
		}
	}
	if (kb_on)
		ne_kb_init(&U.kb);	/* on port 2 once a real keyboard is reading (kb_pending) */
	/* ne38 (Bananafuzzbuddy 12-10): headset + keyboard + mouse at once = a hub, as on a real PS2 */
	hub_on = hub_cfg == 1 || (hub_cfg < 0 && hs_usb && ms_on);
	if (hub_on && !(hs_usb || ms_on))
		hub_on = 0;
	if (hub_on)
	{
		ne_hub_init(&U.hub);
		ne_ohci_attach(&U.o, 0, &U.hub.dev);	/* there from the start, as a hub left in the port */
		p0 = 4;
		lr_log("usb: hub on port 1 (headset on its port 1, mouse on its port 2); keyboard on port 2\n");
	}
	if (ms_on && mode && !hs_usb && !hub_on)
	{
		lr_log("usb: ms=on needs port 1, which the headset holds: no mouse this launch\n");
		ms_on = 0;
	}
	if (ms_on)
		ne_ms_init(&U.ms);	/* on port 1 once a real mouse is reading (ms_pending) */
	__asm__ volatile("sync" ::: "memory");
	r = ne_stop_add(usbh_stop);
	if (r)
	{
		lr_log("usb: hs=%s NOT installed: stop handler %d\n", mode == NE_MIC_TONE ? "tone" : "pico", r);
		return r;
	}
	installed = 1;
	if (mode == NE_MIC_PICO && !hs_usb)
		ne_pico_enable(pico_sink, &U.pico_buf[0][0]);	/* NE's LDD claims the Pico (1209:0001) when usbd offers it */
	if (hs_usb)
	{
		memset(&U.tb, 0, sizeof(U.tb));
		U.tb.sink = tb_sink;
		U.tb.ga_want = !ga_off;
		U.tb.ga_touch_cfg = ga_touch;
		ne_tb_enable(&U.tb);	/* NE's LDD claims a UAC1 headset (the Turtle Beach) when usbd offers it */
	}
	if (kb_on || ms_on)
	{
		memset(&U.hid, 0, sizeof(U.hid));
		U.hid.sink = hid_sink;
		U.hid.on_ids = hid_ids;
		ne_hid_enable(&U.hid, kb_on, ms_on);	/* NE's LDD claims a boot keyboard / mouse nobody else took */
	}
	if (jup_on)
	{
		memset(&U.jup, 0, sizeof(U.jup));
		U.jup.mode = jup_on;
		ne_jup_enable(&U.jup);	/* ne51: NE's "prismwl" LDD takes the Jupiter's WLAN control interface */
		lr_log("usb: jup=%d: the Wi-Fi chip is started (9 scan, 10 + join, 11 + the PS2's traffic)\n", jup_on);
	}
	lr_log("usb: %s\n", usb_set == 2 ? "no hs/kb/ms in the cfg: all on, each device appears when plugged in"
		: "hs/kb/ms from the cfg");
	lr_log("usb: hs=%s kb=%s ms=%s installed: PS2 USB port 0x%x..0x%x is NE's%s%s%s, %u bytes of state\n",
		mode == NE_MIC_TONE ? "tone" : hs_usb ? "usb" : mode == NE_MIC_PICO ? "pico" : "off", kb_on ? "on" : "off",
		ms_on ? "on" : "off", NE_OHCI_BASE, NE_OHCI_END - 1, mode ? ", Logitech 046D:0A01 on port 1" : "",
		ms_on ? ", mouse on port 1 once one is read" : "", kb_on ? ", keyboard on port 2 once one is read" : "",
		(u32)sizeof(U));
	return 0;
}

/* ------------------------------------------------------------------ the frame pass (netemu's HCD service) */

void ne_usbh_pass(u64 lr)
{
	u64 now, S, msr, t_grant;
	u32 k;

	if (!installed || (lr != NE_USBH_SITE_A && lr != NE_USBH_SITE_B))
		return;
	now = lr_tb() * 10 / 798;		/* timebase 79.8 MHz -> us */
	if (jup_on && !pause_open)
		ne_jup_poll();			/* ne51: timeouts + the "jup:" lines, from this thread, outside the IOP pause */
	/* 12-08 ne21b: kb=on writes its state to the HDD log every 5 s (the 12-08 console runs got no UDP at all), from
	 * this thread (netemu's USB thread, about to sleep), never inside the IOP pause or the lock */
	if ((kb_on || ms_on || hs_usb || jup_on) && !pause_open && (now >= kb_log_us || (now >= last_line + 1000000 &&
	    (ne_usb_nprobes() != seen_probes || U.tb.attaches != seen_attaches || plugs != seen_plugs ||
	     (u32)ne_tb_ready() != seen_ready)) || (log_held && ne_pm_labels != menu_seen && now >= fl_us + 5000000)))
	{
		static int probes_logged;
		int menu = ne_pm_labels != menu_seen;	/* ne44: the PS menu was drawn since the last line */
		/* a game over Wi-Fi: these lines every 8th time (4 min) and on a change, or they fill the 32 KB log in 20 min */
		static u32 wl_lines;
		int brief = ne_wl_up() && !menu && ne_usb_nprobes() == seen_probes && U.tb.attaches == seen_attaches &&
			    plugs == seen_plugs && (u32)ne_tb_ready() == seen_ready && (wl_lines++ & 7);
#define LOGB(...)	do { if (!brief) lr_log(__VA_ARGS__); } while (0)

		last_line = now;

		if (!kb_log_us)
			kb_log_us = log_t0 = now;
		kb_log_us = now + (now - log_t0 < 60000000 ? 5000000 : 30000000);
		if (!probes_logged)
		{
			probes_logged = 1;
			ne_usb_log_probes();
			ne_usb_log_table("kb first look");
		}
		else if (ne_usb_nprobes() != seen_probes)
			ne_usb_log_probes_from(seen_probes);
		seen_probes = ne_usb_nprobes();
		seen_attaches = U.tb.attaches;
		seen_plugs = plugs;
		seen_ready = (u32)ne_tb_ready();
		{
			int lv[NE_PM_N];

			ne_pm_levels(lv);
			LOGB("ps menu: mic %d chat %d game %d | keys %u labels %u | calls %u saves %u l %lx vt %lx press %x rep %x or %x\n",
			       lv[0], lv[1], lv[2], ne_pm_keys, ne_pm_labels, ne_pm_calls, ne_pm_saves, (unsigned long)ne_pm_last_l,
			       (unsigned long)ne_pm_last_vt, ne_pm_last_press, ne_pm_last_rep, ne_pm_or_press);
		}
		LOGB("usb ports: +%u ms | port1 %s port2 %s | plugs %u | hs ready %u attaches %u takeovers %u | kb %d ms %d\n",
		       (u32)((now - log_t0) / 1000), p0 == 1 ? "headset" : p0 == 2 ? "mouse" : p0 == 3 ? "headset(tone/pico)" :
		       p0 == 4 ? (hub_hs && hub_ms ? "hub(headset+mouse)" : hub_hs ? "hub(headset)" : hub_ms ? "hub(mouse)" : "hub") : "free",
		       kb_att ? "keyboard" : "free", plugs, seen_ready, U.tb.attaches, U.tb.takeovers, kb_pending, ms_pending);
		if (ne_uhs_mode >= 2 && !brief)
			ne_uhs_log();		/* USB 2.0 health over the whole game */
		ne_usbh.kb_errs = U.hid.r[NE_HID_KB].errs;
		ne_usbh.kb_last = U.hid.r[NE_HID_KB].last;
		if (kb_on && (kb_pending || now - log_t0 < 1000))
			LOGB("usb kb: state %x attached %d vidpid %08x xfers %u errs %u last %x | guest ctl %u/%u cfg %u "
			       "proto %u leds %x sent %x/%u chain %x/%x | q %u served %u nak %u odd %u full %u | frames %u "
			       "pause_to %u irq %u\n",
			       ne_hid_state(NE_HID_KB), kb_pending, ne_usbh.kb_vidpid, ne_usbh.kb_xfers, ne_usbh.kb_errs,
			       ne_usbh.kb_last, U.kb.ctl, U.kb.ctl_stall, U.kb.cfg, U.kb.proto, U.kb.leds, U.hid.leds_sent,
			       U.hid.leds_reports, U.hid.c[0].fail, U.hid.c[1].fail, U.kb.pushed, U.kb.served, U.kb.naks,
			       U.kb.odd, U.kb.dropped_full, ne_usbh.frames, ne_usbh.pause_to, ne_usbh.irqs);
		if (ms_on && (ms_pending || now - log_t0 < 1000))
			LOGB("usb ms: state %x attached %d vidpid %08x xfers %u errs %u last %x len %u | guest ctl %u/%u "
			       "cfg %u proto %u | pushed %u clicks %u served %u nak %u odd %u full %u last %02x %02x %02x %02x\n",
			       ne_hid_state(NE_HID_MS), ms_pending, ne_usbh.ms_vidpid, ne_usbh.ms_xfers,
			       U.hid.r[NE_HID_MS].errs, U.hid.r[NE_HID_MS].last, U.hid.r[NE_HID_MS].len, U.ms.ctl,
			       U.ms.ctl_stall, U.ms.cfg, U.ms.proto, U.ms.pushed, U.ms.clicks, U.ms.served, U.ms.naks,
			       U.ms.odd, U.ms.dropped_full, U.hid.r[NE_HID_MS].buf[0][0], U.hid.r[NE_HID_MS].buf[0][1],
			       U.hid.r[NE_HID_MS].buf[0][2], U.hid.r[NE_HID_MS].buf[0][3]);
		if (hs_usb && U.tb.attaches)
			LOGB("usb hs: state %x vidpid %04x%04x attaches %u mic itf %u alt %u ep %02x mps %u ch %u fu %u "
			       "| xfers %u pkts %u bad %u bytes %u samples %u errs %u last %x fail %x | ring under %u over %u "
			       "pitch %u rate %u | xldd reg %x probes %u accepts %u extra %u retry %u\n",
			       ne_tb_state(), U.tb.vid, U.tb.pid, U.tb.attaches, U.tb.u.mic.itf, U.tb.u.mic.alt, U.tb.u.mic.ep,
			       U.tb.mps, U.tb.u.mic.nch, U.tb.u.mic_fu, U.tb.xfers, U.tb.pkts, U.tb.pkt_bad, U.tb.bytes,
			       U.tb.samples, U.tb.errs, U.tb.last, U.tb.fail, U.mic.under, U.mic.over, U.mic.pitch_hz, U.mic.rate,
			       U.tb.xreg, U.tb.xprobes, U.tb.xaccepts, U.tb.extra, U.tb.retry);
		if (hs_usb && U.tb.attaches)
			LOGB("usb spk: ok %d itf %u alt %u ep %02x "
			       "mps %u ch %u fc %u/%u xfers %u errs %u last %x fail %x under %u over %u pushed %u | guest spk "
			       "alt %u rate %u iso %u bytes %u \n",
			       U.tb.spk_ok, U.tb.u.spk.itf,
			       U.tb.u.spk.alt, U.tb.u.spk.ep, U.tb.u.spk.mps, U.tb.u.spk.nch, U.tb.u.spk.freq_ctl,
			       U.tb.u.spk.one_rate, U.tb.sxfers, U.tb.serrs, U.tb.slast, U.tb.sfail, U.tb.sunder, U.tb.sover,
			       U.tb.spushed, U.hs.hd.spk_alt, U.hs.hd.spk_rate, U.hs.iso_out, U.hs.out_bytes);
		if (hs_usb && U.tb.attaches)
			LOGB("usb ga: want %d state %d structs %u resync %u under %u fill %u adj %d tear %u | spk cc %u last %x "
			       "late %u gapmax %u | drops %u passpolls %u passgap %u | pcm %u ls %u cmp %u/%u off %u\n",
			       U.tb.ga_want, U.tb.ga_state, U.tb.ga_structs, U.tb.ga_resync, U.tb.ga_under, U.tb.gw - U.tb.gr,
			       U.tb.ga_adj, U.tb.ga_tear, U.tb.scc_bad, U.tb.scc_last, U.tb.cb_late, U.tb.cb_gap_max,
			       U.tb.ga_drops, U.tb.ga_passpolls, ne_usbh.pass_gap_max_us, U.tb.ga_pcm, U.tb.ga_lsr,
			       U.tb.ga_cmp_ok, U.tb.ga_cmp_bad, U.tb.ga_pcm_off);
		if (hs_usb && U.tb.attaches)
			LOGB("usb ga why: t0 %u t1 %u no-hw80 %u lost %u | hw idx %u | touch %u t1 %u re %u\n", U.tb.ga_why_t0,
			       U.tb.ga_why_t1, U.tb.ga_why_nf, U.tb.ga_why_lost, U.tb.ga_hw_idx, U.tb.ga_touch_ok,
			       U.tb.ga_touch_t1, U.tb.ga_retouch);
		if (U.tb.ga_slb_got == 1)
		{
			int k;

			/* ne41: once: the hardware SLB's valid entries (ESID@index) and the table base as netemu holds it */
			lr_log("usb ga base: toc %lx ea1c30 n %u save %lx %lx | hw slb n %u\n", (unsigned long)U.tb.ga_tocb,
			       U.tb.ga_tbln, (unsigned long)U.tb.ga_save0, (unsigned long)U.tb.ga_save1, U.tb.ga_slb_n);
			for (k = 0; k < (int)U.tb.ga_slb_n; k += 4)
				lr_log("usb ga hw slb %d: %lx@%lu %lx@%lu %lx@%lu %lx@%lu\n", k,
				       (unsigned long)U.tb.ga_slb[k][0], (unsigned long)U.tb.ga_slb[k][1],
				       (unsigned long)U.tb.ga_slb[k + 1][0], (unsigned long)U.tb.ga_slb[k + 1][1],
				       (unsigned long)U.tb.ga_slb[k + 2][0], (unsigned long)U.tb.ga_slb[k + 2][1],
				       (unsigned long)U.tb.ga_slb[k + 3][0], (unsigned long)U.tb.ga_slb[k + 3][1]);
			U.tb.ga_slb_got = 2;
		}
		if (hs_usb && U.tb.ga_touch_cfg && !U.tb.ga_touch_ok && U.tb.ga_state == 1 && !U.tb.ga_hw_idx)
			ne_tb_ga_touch_first();
		if (hs_usb && U.tb.attaches)
			LOGB("usb clk: src edge %u in %u max %u | out %u | log writes %u last %u max %u us held %d menu %d\n",
			       U.tb.clk_edge, U.tb.clk_in, U.tb.clk_max, U.tb.clk_out, fl_n, fl_last, fl_max, log_held, menu);
		if (jup_on)
			LOGB("usb jup: state %x attaches %u xldd reg %x probes %u accepts %u\n", ne_jup_state(), U.jup.attaches,
			       U.jup.xreg, U.jup.xprobes, U.jup.xaccepts);
		LOGB("usb pause: n %u frames %u timeouts %u | us total %u max %u | idle %u | guest td ctl %u int %u iso %u\n", pz_n,
		       ne_usbh.frames, ne_usbh.pause_to, pz_us, pz_max, U.o.idle_ms, U.o.st.ctl_td, U.o.st.int_td, U.o.st.iso_td);
		LOGB("usb pause why: wait us %u | batch %u write %u list %u sf %u done %u work %u | naks %u irq %u | hold us %u max %u batch %u\n", pz_wait,
		       pz_why[1], pz_why[2], pz_why[3], pz_why[4], pz_why[5], pz_why[6], U.o.st.naks, ne_usbh.irqs,
		       pz_hold, pz_hold_max, U.o.batch_ms);
		menu_seen = ne_pm_labels;
		log_held = hs_usb && !log_always && ne_tb_ready();
		if (!log_held || menu)
		{
			u64 t0 = lr_tb();

			lr_log_flush();
			fl_last = (u32)((lr_tb() - t0) * 10 / 798);
			if (fl_last > fl_max)
				fl_max = fl_last;
			fl_n++;
			fl_us = now;
		}
	}
	if (last_pass_us && now - last_pass_us > ne_usbh.pass_gap_max_us)
		ne_usbh.pass_gap_max_us = (u32)(now - last_pass_us);
	last_pass_us = now;
	ne_usbh.passes++;
	/* ne32: no ga_poll from here (ne31 did: polled ~1000/s it met structs still being filled, skipped them, and lost
	 * ~6 % of the game's audio; with the speaker stalled it overfilled the ring: Bananafuzzbuddy heard it freeze) */
	if (hs_usb)
		ne_tb_ga_tick();	/* ne43: back, on the PCM route only (ne_tb.c: hw idx, thread 0, fill cap) */
	S = *(volatile u64 *)NE_USBH_S_SLOT;	/* netemu's own model: read here, where netemu reads it */
	if (S)
		ne_usbh.netemu_run = *(volatile u32 *)(S + NE_USBH_S_RUN);
	/* a real keyboard / mouse shown to the game: at most 8 ms, so a key press isn't held back longer */
	U.o.idle_ms = (kb_att || hub_ms || p0 == 2) && idle_cfg > 8 ? 8 : idle_cfg;
	U.o.batch_ms = batch_cfg;
	if (!pause_open)
	{
		int why = ne_ohci_due(&U.o, now);

		if (!why)
			return;
		pz_why[why]++;
	}
	/* the handshake is not re-entrant: 0x11E898 with a request already open is fatal (re note sect. 8 c), and 0x11E7E8
	 * is fatal unless the IOP reached "paused". A request that timed out stays open; the next pass only polls it. */
	if (!pause_open)
	{
		pz_t0 = lr_tb();
		((void (*)(void))(void *)&d_pause_req)();
		pause_open = 1;
		pz_n++;
	}
	for (k = 0; k < NE_USBH_PAUSE_SPINS; k++)
		if (((int (*)(void))(void *)&d_pause_ok)())
			break;
	if (k == NE_USBH_PAUSE_SPINS)
	{
		ne_usbh.pause_to++;
		return;
	}
	t_grant = lr_tb();
	pz_wait += (u32)((t_grant - pz_t0) * 10 / 798);
	msr = lock();
	/* ne30: each guest device follows its real one: a connect when it is plugged in and reading, a disconnect when it
	 * goes. Port 2 is the keyboard's; port 1 is the headset's or the mouse's, whichever came first. */
	if (kb_on)
	{
		int want = kb_pending && U.hid.r[NE_HID_KB].alive;

		if (want && !kb_att)
		{
			ne_ohci_attach(&U.o, 1, &U.kb.dev);	/* the guest's usbd enumerates it like a plugged-in keyboard */
			kb_att = 1;
			kb_pending = 2;
			plugs++;
		}
		else if (!want && kb_att)
		{
			ne_ohci_attach(&U.o, 1, NULL);
			kb_att = 0;
			/* kb_pending stays set: the next keyboard attaches once it is alive (zeroing it here could eat its ids) */
			plugs++;
		}
	}
	if (hub_on)
	{
		int whs = hs_usb && ne_tb_ready();
		int wms = ms_on && ms_pending && U.hid.r[NE_HID_MS].alive;

		if (whs != hub_hs)
		{
			ne_hub_attach(&U.hub, 0, whs ? &U.hs.dev : 0);
			hub_hs = whs;
			plugs++;
		}
		if (wms != hub_ms)
		{
			ne_hub_attach(&U.hub, 1, wms ? &U.ms.dev : 0);
			hub_ms = wms;
			if (wms)
				ms_pending = 2;
			plugs++;
		}
	}
	else
	{
		int whs = hs_usb && ne_tb_ready();
		int wms = ms_on && ms_pending && U.hid.r[NE_HID_MS].alive;

		if ((p0 == 1 && !whs) || (p0 == 2 && !wms))
		{
			ne_ohci_attach(&U.o, 0, NULL);
			p0 = 0;
			plugs++;
		}
		if (!p0 && whs)
		{
			ne_ohci_attach(&U.o, 0, &U.hs.dev);
			p0 = 1;
			plugs++;
		}
		else if (!p0 && wms)
		{
			ne_ohci_attach(&U.o, 0, &U.ms.dev);
			p0 = 2;
			ms_pending = 2;
			plugs++;
		}
	}
	ne_usbh.ga_pcm = U.tb.ga_pcm;
	ne_usbh.ga_lsr = U.tb.ga_lsr;
	ne_usbh.ga_cmp_ok = U.tb.ga_cmp_ok;
	ne_usbh.ga_cmp_bad = U.tb.ga_cmp_bad;
	ne_usbh.port1 = (u32)p0;
	ne_usbh.plugs = plugs;
	ne_usbh.frames += ne_ohci_frames(&U.o, now);
	unlock(msr);
	((void (*)(void))(void *)&d_pause_end)();
	pause_open = 0;
	{
		u32 us = (u32)((lr_tb() - pz_t0) * 10 / 798);

		u32 held = (u32)((lr_tb() - t_grant) * 10 / 798);

		pz_hold += held;
		if (held > pz_hold_max)
			pz_hold_max = held;
		pz_us += us;
		if (us > pz_max)
			pz_max = us;
	}
	ne_usbh.pitch = U.mic.pitch_hz;
	ne_usbh.under = U.mic.under;
	ne_usbh.over = U.mic.over;
	ne_usbh.rate = U.hs.hd.mic_rate;
	if (kb_on && U.kb.leds != leds_seen)
	{
		leds_seen = U.kb.leds;
		ne_hid_set_leds(leds_seen);	/* a store only: ne_usbd sends it from the keyboard's next callback */
	}
}

/* ------------------------------------------------------------------ reporting */

int ne_usbh_live(char *out, int max)
{
	/* 12-08 kb=on without a headset: the keyboard's own line (the headset line is already ~230 bytes) */
	if (!mode && (kb_on || ms_on))
		return lr_fmt(out, max,
			"usb live: kb %08x xfers %u errs %u last %x q %u served %u nak %u ctl %u/%u cfg %u proto %u leds %x odd %u "
			"full %u | ms %08x xfers %u q %u served %u ctl %u | frames %u passes %u pause_to %u irq %u bad %u\n",
			ne_usbh.kb_vidpid, ne_usbh.kb_xfers, ne_usbh.kb_errs, ne_usbh.kb_last, U.kb.pushed, U.kb.served, U.kb.naks,
			U.kb.ctl, U.kb.ctl_stall, U.kb.cfg, U.kb.proto, U.kb.leds, U.kb.odd, U.kb.dropped_full,
			ne_usbh.ms_vidpid, ne_usbh.ms_xfers, U.ms.pushed, U.ms.served, U.ms.ctl, ne_usbh.frames,
			ne_usbh.passes, ne_usbh.pause_to, ne_usbh.irqs, ne_usbh.bad_addr);
	return lr_fmt(out, max,
		"usb live: st r/w %u/%u frames %u gap %u passes %u ctl %u iso %u/%u in %u rate %u pitch %u under %u over %u "
		"pause_to %u pico %u/%u/%u last %x irq %u bad %u netemu %u\n",
		ne_usbh.stops_r, ne_usbh.stops_w, ne_usbh.frames, ne_usbh.pass_gap_max_us, ne_usbh.passes, U.o.st.ctl_td,
		U.hs.iso_in, U.hs.iso_out, U.hs.in_bytes, ne_usbh.rate, ne_usbh.pitch, ne_usbh.under, ne_usbh.over,
		ne_usbh.pause_to, ne_usbh.pico_xfers, ne_usbh.pico_errs, ne_usbh.pico_bytes, ne_usbh.pico_last, ne_usbh.irqs,
		ne_usbh.bad_addr,
		ne_usbh.netemu_run);
}

void ne_usbh_report(const char *when)
{
	char line[320];

	if (!installed)
		return;
	if (ne_usbh_live(line, (int)sizeof(line)) > 0)
		lr_log("usb %s: %s", when, line + 4);
}
