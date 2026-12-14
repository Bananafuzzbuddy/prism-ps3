/* ne_hs: see ne_hs.h */
#include "ne_pm.h"
#include "ne_hs.h"

#ifdef NE_HOST
#include <string.h>
#else
#include "ne_libc.h"
#endif

static int hs_control(ne_usbdev *d, const uint8_t s[8], uint8_t *buf, int len)
{
	ne_hs *h = (ne_hs *)d;
	int r;

	h->ctl++;
	if (s[0] == 0x00 && s[1] == 0x05)
	{
		/* SET_ADDRESS: behind lr-34's usbd wrapper the address was usbd's business; on a port it is ours.
		 * ne_ohci calls an OUT request at its status stage, so the new address counts from the next transfer. */
		d->addr = (uint8_t)(s[2] & 0x7f);
		return 0;
	}
	r = hs_dev_control(&h->hd, s, buf);
	if (r < 0)
	{
		h->ctl_stall++;
		return NE_USB_STALL;
	}
	return r > len ? len : r;
}

static int hs_data(ne_usbdev *d, int ep, uint8_t *buf, int len, int iso)
{
	ne_hs *h = (ne_hs *)d;

	if (iso && ep == HS_EP_MIC)
	{
		uint32_t n, i;
		int g;

		if (h->hd.mic_alt != 1)
			return 0;
		/* a USB mic paces itself: one millisecond of audio per packet at the set rate */
		h->acc += h->hd.mic_rate;
		n = h->acc / 1000;
		h->acc %= 1000;
		if (n * 2 > (uint32_t)len)
			n = (uint32_t)len / 2;
		if (n > sizeof(h->tmp) / sizeof(h->tmp[0]))
			n = sizeof(h->tmp) / sizeof(h->tmp[0]);
		ne_mic_pull(h->mic, h->tmp, n, h->hd.mic_rate);
		g = (int)(((s64)hs_dev_mic_gain_q12(&h->hd) * ne_pm_q12[NE_PM_MIC]) >> 12);	/* ne34: the menu's Mic level */
		for (i = 0; i < n; i++)
		{
			int32_t v = ((int32_t)h->tmp[i] * g) >> 12;

			if (v > 32767)
				v = 32767;
			else if (v < -32768)
				v = -32768;
			buf[2 * i] = (uint8_t)v;
			buf[2 * i + 1] = (uint8_t)((uint32_t)v >> 8);
		}
		h->iso_in++;
		h->in_bytes += n * 2;
		return (int)(n * 2);
	}
	if (iso && ep == HS_EP_SPK)
	{
		h->iso_out++;
		h->out_bytes += (uint32_t)len;
		if (h->spk_sink && (h->hd.spk_alt == 1 || h->hd.spk_alt == 2))	/* alt 1 stereo, alt 2 mono (hs_dev.c) */
			h->spk_sink(buf, len, h->hd.spk_alt == 1 ? 2 : 1, h->hd.spk_rate, hs_dev_spk_gain_q12(&h->hd));
		return len;
	}
	return NE_USB_STALL;
}

static void hs_reset(ne_usbdev *d)
{
	ne_hs *h = (ne_hs *)d;

	d->addr = 0;
	h->acc = 0;
	hs_dev_reset(&h->hd);
}

void ne_hs_init(ne_hs *h, ne_mic *mic)
{
	memset(h, 0, sizeof(*h));
	h->dev.control = hs_control;
	h->dev.data = hs_data;
	h->dev.reset = hs_reset;
	h->mic = mic;
	hs_dev_reset(&h->hd);
}
