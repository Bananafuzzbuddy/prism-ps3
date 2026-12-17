#ifndef PRISM_NE_USB_H
#define PRISM_NE_USB_H

#include "ne.h"

#define NE_DEV_MAX	4
#define NE_BULK_MAX	0x10000		/* usbd's limit for one bulk transfer (0x831ec) */

typedef struct
{
	volatile int used, alive;
	int dev;
	int pipe_ctrl, pipe_in, pipe_out;
	u8 cfg, iface, subclass, ep_in, ep_out, maxlun, configured;
	u16 mps_in, mps_out, vid, pid, bcd_usb;
	u32 seq;
	const u8 *ed_in, *ed_out;	/* endpoint descriptors, kept for a pipe re-open */
} ne_dev;

typedef struct
{
	volatile int done, result, count;
	volatile u8 busy, abandoned;
	int len;
	ne_usb_req req;
} ne_xfer;

typedef struct
{
	u32 bulk, waits, polls, timeouts, errors, submit_fail, reclaimed;
	int last_result, last_submit;
} ne_xstats;

extern ne_dev ne_devs[NE_DEV_MAX];
extern volatile u32 ne_dev_events;
extern ne_xstats ne_xs;
extern u32 ne_poll_us;

int  ne_usb_register(void);

/* 12-04: the Pico mic source (ne_usbd.c). 1209:0001 is pid.codes' TEST PID (confirmed 12-04): private, in-house testing
 * only, not unique, never on a redistributed device. A shipped build that supports a Pico needs its own PID. (
 * PLAN_USB_hs1.md Task 8) */
#define NE_PICO_VID	0x1209
#define NE_PICO_PID	0x0001
typedef void (*ne_pico_sink)(int result, const u8 *buf, int count);	/* usbd's delivery thread: count bytes, LE s16 */
void ne_pico_enable(ne_pico_sink sink, u8 *bufs);	/* bufs: 2 x 512 bytes, 64-aligned, owned by the caller */
int  ne_pico_alive(void);
/* 12-08 (ne21 keyboard, ne22 + mouse): real USB HID boot devices (ne_usbd.c, kb=on / ms=on). A keyboard role
 * (interface 3/1/1) and a mouse role (3/1/2), on one device (a wireless receiver) or two. sink: usbd's delivery thread,
 * count bytes of a boot report. on_ids: once the role is configured and reading, with its device's VID / PID (the
 * guest's device appears then). The state is the caller's: ne_usbh keeps it in its fixed area (the .bss is full). */
#define NE_HID_KB		0
#define NE_HID_MS		1
#define NE_HID_ROLES		2
#define NE_HID_XFER_MAX		64
typedef void (*ne_hid_sink)(int role, const u8 *buf, int count);
typedef void (*ne_hid_ids)(int role, u16 vid, u16 pid);
typedef struct
{
	u8 buf[2][NE_HID_XFER_MAX];		/* FIRST: 64-aligned with the struct */
	volatile int alive;
	int dev, pipe, iface, len, chain;	/* len: the endpoint's wMaxPacketSize, <= 64; chain: its control chain */
	u16 vid, pid;
	volatile u32 gen;
	u32 run[2];
	volatile int slots;
	u32 xfers, errs, last;
} ne_hid_role;
typedef struct
{
	u8 scratch[256];			/* the report descriptor (read, not parsed: some receivers wait for it) */
	ne_usb_req req;
	u8 leds;				/* the SET_REPORT data byte */
	volatile u8 leds_busy;
	u8 used;
	int dev, ctl, rdesc_len;
	volatile u32 step, gen;
	u32 mask, fail;				/* fail: bit n = chain step n refused; bit 31 an LED report */
} ne_hid_chain;
typedef struct
{
	ne_hid_role r[NE_HID_ROLES];
	ne_hid_chain c[NE_HID_ROLES];
	int want[NE_HID_ROLES];
	ne_hid_sink sink;
	ne_hid_ids on_ids;
	volatile u8 leds_want, leds_sent;
	u32 leds_reports;
} ne_hid;
void ne_hid_enable(ne_hid *h, int kb, int ms);	/* h: 64-aligned, zeroed, sink / on_ids set */
u32  ne_hid_state(int role);			/* chain step | alive << 8 | slots << 12 | gen << 16 */
void ne_hid_set_leds(u8 leds);			/* the guest's keyboard LEDs: sent from the keyboard's next callback */
/* 12-09 (ne23): a real USB Audio Class 1 headset's MIC (the Turtle Beach dongle 10F5:21B1 is the reference; any UAC1 headset
 * hs_uac.c accepts), cfg hs=usb. ne_tb.c: SET_CONFIGURATION, SET_INTERFACE (mic alt), SET_CUR 48 kHz, then NE_TB_REQS
 * isochronous reads of NE_TB_PKTS x 1 ms kept in flight through usbd's own iso entry (ne_usbd_iso). sink: usbd's delivery
 * thread, n mono 48 kHz samples (stereo averaged). The speaker stays at alt 0 (later). State is the caller's (fixed area). */
#include "hs_uac.h"
#include "ne_api.h"
#define NE_TB_REQS	3
#define NE_TB_PKTS	8
#define NE_TB_SREQS	3		/* ne33: back to 3 (ne31/32's 6 in flight: only 111 of 125 requests/s reached the speaker = gaps) */
#define NE_TB_PKT_MAX	200		/* >= the mic endpoint's wMaxPacketSize (the 21B1: 196) */
#define NE_TB_ERR_RUN	8
#define NE_TB_SPK_PKT	200		/* >= one 1 ms speaker packet: 48 frames x 2 ch x 2 bytes = 192 */
#define NE_TB_RING	2048		/* speaker ring, stereo frames at 48 kHz (42.7 ms); power of two */
#define NE_TB_TONE	72000		/* ne25: 1.5 s of 500 Hz on each speaker start (proves the OUT path) */
typedef void (*ne_tb_sink)(int status, const int16_t *mono, int n);
typedef struct
{
	u8 buf[NE_TB_REQS][NE_TB_PKTS * NE_TB_PKT_MAX];	/* FIRST: 64-aligned with the struct; packet i at i * mps */
	ne_iso_req req[NE_TB_REQS];
	int16_t mono[NE_TB_PKTS * NE_TB_PKT_MAX / 2];
	ne_usb_req ctl_req;
	u8 rate[4];
	hs_uac_t u;
	ne_tb_sink sink;
	int want;
	volatile int alive;
	int dev, ctl, pipe;
	volatile u32 gen, step;
	volatile int slots;
	u16 vid, pid, mps;
	u32 run[NE_TB_REQS];
	u32 attaches, xfers, pkts, pkt_bad, bytes, samples, errs, last, fail;
	u32 retry;		/* ne27: SET_CONFIGURATION + mic SET_INTERFACE retries after the mic alt was refused */
	u32 extra, xprobes, xaccepts, xreg;	/* 12-09 the per-interface LDD: attach mode, its probes, accepts, RegisterLdd result */
	/* ne25 (12-09): the dongle's SPEAKER: chat from the guest's virtual headset (ne_tb_spk_push) -> a 48 kHz stereo
	 * ring -> NE_TB_REQS isochronous OUT requests of NE_TB_PKTS x 1 ms on the speaker endpoint */
	u8 sbuf[NE_TB_SREQS][NE_TB_PKTS * NE_TB_SPK_PKT] __attribute__((aligned(64)));
	ne_iso_req sreq[NE_TB_SREQS];
	int16_t ring[NE_TB_RING * 2];
	volatile u32 wr, rd;			/* free-running frame counts: producer (guest pass) / consumer (delivery) */
	u8 srate[4];
	int spipe, spk_ok, spb;			/* speaker pipe, usable, bytes per 1 ms packet */
	volatile int sslots;
	u32 srun[NE_TB_SREQS];
	u32 sxfers, serrs, slast, sfail, sunder, sover, spushed, tone_left;
	u32 rs_phase, rs_rate;			/* chat upsampler: phase in 1/48000 input frames, the input rate */
	int16_t rs_prev[2];
	/* ne25: the GAME's mix (re_notes/netemu_game_audio_2026-12-09.md): the SPU2 SPE's finished 256-frame buffers, read
	 * from its local store at each speaker completion, into a second 48 kHz stereo ring with a fill servo */
	int16_t gring[NE_TB_RING * 2];
	u32 gw, gr;				/* free-running frames (both on usbd's delivery thread) */
	int ga_want, ga_state;			/* cfg ga= (default on); 0 idle, 1 running, 2 refused (identity words) */
	u32 ga_last, ga_bad, ga_structs, ga_drops, ga_reps, ga_resync, ga_under, ga_gain;
	u32 ga_frac;	/* ne29: the read position's fraction (Q16) */
	int ga_favg, ga_int, ga_adj;	/* ne29: fill average (Q8), servo integral, step - 1.0 (Q16) */
	u32 ga_tag, ga_checks, ga_scan;	/* ne28: last identity read (ga_bad = its EA word), failed checks, LS offset of 0xE0000000 */
	u32 ga_pcm, ga_lsr, ga_cmp_ok, ga_cmp_bad, ga_pcm_off;	/* ne39: structs read from the PCM region / the LS; checks */
	u32 ga_why_t0, ga_why_t1, ga_why_nf, ga_why_lost;	/* ne40/41: ga_pcm_ok calls on HW thread 0; refusals: thread 1 /
				 * no ESID 0x80 in the hardware SLB; copies that found it gone again at the EE-off re-check */
	u32 ga_hw_idx;			/* ne41: 1 + the hardware SLB index of ESID 0x80 last seen, 0 = none */
	u32 ga_slb_got, ga_slb_n, ga_tbln;	/* ne41: 1 = captured, 2 = logged; valid hardware SLB entries; the EA 0x1C30 count */
	u64 ga_slb[16][2];		/* ne41: the hardware SLB's valid entries as first seen on thread 0: ESID, index */
	u64 ga_tocb, ga_save0, ga_save1;	/* ne41: TOC-0x7f68 (table base) and EA 0x1C40/0x1C48 (the vector save areas) */
	int ga_touch_cfg;		/* ne42: cfg pcmtouch=1: let netemu's SLB-miss handler load ESID 0x80 (Bananafuzzbuddy 12-11: yes, reset risk) */
	u32 ga_touch_ok, ga_touch_t1, ga_retouch;	/* ne42: the first touch survived; ticks it waited on thread 1; re-touches after */
	u64 ga_touch_val;		/* ne42: the word the first touch read */
	u64 ga_snap[128];		/* ne41: one PCM struct, read with EE off (LS layout: 4 x 32 u64) */
	u32 scc_bad, scc_last, cb_late, cb_gap_max, ga_tear, takeovers;	/* ne30: speaker packets with cc != 0, the last such cc,
				 * completions > 12 ms apart, the widest gap (us), structs the SPU2 may have refilled while copied, attaches over a live one */
	volatile int ga_busy;	/* ne31: ga_poll runs on the USB pass and the speaker completion: one at a time */
	u32 ga_passpolls;	/* ne31: polls from the pass */
	u64 cb_prev;	/* ne30: timebase of the last speaker completion */
	/* ne44: clicks (|second difference| > NE_TB_CLICK, left channel): in the SPU2's finished buffers, split into the
	 * first 2 frames of a 64-frame block and the rest, and in what goes to the speaker (before the gain) */
	u32 clk_edge, clk_in, clk_out, clk_max;
	int clk_s[2], clk_o[2];		/* the last two frames of each */
} ne_tb;
void ne_tb_ga_touch_first(void);	/* ne42: the one logged touch (state tick, pcmtouch=1) */
void ne_tb_enable(ne_tb *t);		/* t: 64-aligned, zeroed, sink set */
void ne_tb_ga_tick(void);		/* ne31: the game-audio copy from netemu's USB thread (the pass) */
int  ne_tb_ready(void);			/* ne30: 1 = a real headset's mic streams (the guest's headset may appear) */
u32  ne_tb_state(void);			/* step | alive << 8 | slots << 12 | gen << 16 */
int  ne_tb_probe(int dev);		/* 1: a UAC1 headset NE takes */
int  ne_tb_attach(int dev, int extra);	/* extra: claimed through the per-interface LDD; usbd configured it */
const u8 *ne_tb_claim_desc(int dev);	/* the mic AudioStreaming interface (alt 0) to claim, or NULL */
int  ne_tb_wanted(void);
int  ne_tb_register_extra(void);	/* 0, or RegisterLdd(extra)'s error; no-op unless hs=usb */
/* ne25: the guest's speaker packet (16-bit LE, nch 1 or 2, at rate Hz) -> the dongle's speaker, gain Q12. Called on the
 * guest USB pass; does nothing unless the dongle's speaker streams. */
void ne_tb_spk_push(const u8 *buf, int len, int nch, unsigned rate, int gain_q12);
void ne_tb_detach(int dev);
void ne_usb_log_probes(void);
void ne_usb_log_probes_from(u32 from);	/* ne30 */
u32  ne_usb_nprobes(void);		/* ne30 */
void ne_usb_log_table(const char *when);
int  ne_usb_dev_count(void);
int  ne_usb_pipe_depth(int pipe, u64 *obj, u32 *type, u32 *count);	/* W5f: read-only; 0 or why not (1..5) */
ne_dev *ne_first_dev(void);
int  ne_ctrl(ne_dev *d, u8 rt, u8 req, u16 val, u16 idx, void *buf, u16 len, int *count);
int  ne_bulk(ne_dev *d, int in, void *buf, int len, u32 timeout_ms, int *count);
int  ne_bulk_start(ne_dev *d, int in, void *buf, int len, ne_xfer **out);
int  ne_bulk_finish(ne_xfer *x, int want, u32 timeout_ms, int *count);

/* ne_msc.c */
typedef struct
{
	u32 cmd_blocks;		/* blocks per READ(10): 128 = 64 KB (default) .. 2048 = 1 MB */
	u32 depth;		/* data transfers left running at once inside one READ: 1 .. 4 */
	u8  queue_csw;		/* 1: the status read is queued behind the data (one wait per READ) */
} ne_tune;

extern ne_tune ne_tuning;
extern ne_dev *ne_cur;
int  ne_devs_wait(u32 wait_ms, u32 settle_ms);	/* how many storage devices are attached */
ne_dev *ne_dev_nth(int k);				/* in attach order */
int  ne_msc_select(ne_dev *dev, int lun, int rounds);	/* 0 = a medium is ready there */
void ne_msc_forget(void);
int  ne_msc_recover(void);
extern u32 ne_msc_cmds, ne_msc_recovers;

#include "ne_jup.h"		/* the slim's Wi-Fi chip */

#endif
