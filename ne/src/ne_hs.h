/* ne_hs.h: the virtual Logitech USB Headset 046D:0A01 on NE's PS2 USB port. The device itself (descriptors, control
 * answers, rates, feature units) is lr-34's hs_dev.c (a byte copy of lr/opl/prism_hs/hs_dev.c, sha1 23bbad20; the
 * bridge Pico's bytes, accepted by SOCOM II on a real PS2 and on the E01). This file adds what a USB port needs:
 * SET_ADDRESS, the iso data path (mic IN = ne_mic, speaker OUT counted and dropped in stage 1) and bus reset. Pure. */
#ifndef PRISM_NE_HS_H
#define PRISM_NE_HS_H

#include <stdint.h>
#include "ne_ohci.h"
#include "ne_mic.h"
#include "hs_dev.h"

#define NE_HS_VID	0x046D
#define NE_HS_PID	0x0A01

typedef struct
{
	ne_usbdev dev;			/* FIRST member: ne_ohci holds &h->dev */
	hs_dev_t hd;			/* lr-34's device state: config, spk_alt, mic_alt, spk_rate, mic_rate, FUs */
	ne_mic *mic;
	uint32_t acc;			/* mic pacing: rate accumulated per 1 ms packet */
	uint32_t ctl, ctl_stall, iso_in, iso_out, in_bytes, out_bytes;
	int16_t tmp[128];		/* one packet's mono samples */
	/* ne25: where the game's speaker packets go (ne_tb_spk_push with hs=usb), or NULL: counted and dropped */
	void (*spk_sink)(const uint8_t *buf, int len, int nch, unsigned rate, int gain_q12);
} ne_hs;

void ne_hs_init(ne_hs *h, ne_mic *mic);

#endif
