/* ne_mic: see ne_mic.h */
#include "ne_mic.h"

#ifdef NE_HOST
#include <string.h>
#else
#include "ne_libc.h"
#endif

#define MASK	(NE_MIC_RING - 1)

/* sin(2 pi k / 256) * 32767, rounded */
static const int16_t sine[256] = {
	0, 804, 1608, 2410, 3212, 4011, 4808, 5602, 6393, 7179, 7962, 8739, 9512, 10278, 11039, 11793,
	12539, 13279, 14010, 14732, 15446, 16151, 16846, 17530, 18204, 18868, 19519, 20159, 20787, 21403, 22005, 22594,
	23170, 23731, 24279, 24811, 25329, 25832, 26319, 26790, 27245, 27683, 28105, 28510, 28898, 29268, 29621, 29956,
	30273, 30571, 30852, 31113, 31356, 31580, 31785, 31971, 32137, 32285, 32412, 32521, 32609, 32678, 32728, 32757,
	32767, 32757, 32728, 32678, 32609, 32521, 32412, 32285, 32137, 31971, 31785, 31580, 31356, 31113, 30852, 30571,
	30273, 29956, 29621, 29268, 28898, 28510, 28105, 27683, 27245, 26790, 26319, 25832, 25329, 24811, 24279, 23731,
	23170, 22594, 22005, 21403, 20787, 20159, 19519, 18868, 18204, 17530, 16846, 16151, 15446, 14732, 14010, 13279,
	12539, 11793, 11039, 10278, 9512, 8739, 7962, 7179, 6393, 5602, 4808, 4011, 3212, 2410, 1608, 804,
	0, -804, -1608, -2410, -3212, -4011, -4808, -5602, -6393, -7179, -7962, -8739, -9512, -10278, -11039, -11793,
	-12539, -13279, -14010, -14732, -15446, -16151, -16846, -17530, -18204, -18868, -19519, -20159, -20787, -21403,
	-22005, -22594,
	-23170, -23731, -24279, -24811, -25329, -25832, -26319, -26790, -27245, -27683, -28105, -28510, -28898, -29268,
	-29621, -29956,
	-30273, -30571, -30852, -31113, -31356, -31580, -31785, -31971, -32137, -32285, -32412, -32521, -32609, -32678,
	-32728, -32757,
	-32767, -32757, -32728, -32678, -32609, -32521, -32412, -32285, -32137, -31971, -31785, -31580, -31356, -31113,
	-30852, -30571,
	-30273, -29956, -29621, -29268, -28898, -28510, -28105, -27683, -27245, -26790, -26319, -25832, -25329, -24811,
	-24279, -23731,
	-23170, -22594, -22005, -21403, -20787, -20159, -19519, -18868, -18204, -17530, -16846, -16151, -15446, -14732,
	-14010, -13279,
	-12539, -11793, -11039, -10278, -9512, -8739, -7962, -7179, -6393, -5602, -4808, -4011, -3212, -2410, -1608, -804
};

static void barrier(void)
{
#ifdef NE_HOST
	__sync_synchronize();
#else
	__asm__ volatile("sync" : : : "memory");
#endif
}

void ne_mic_init(ne_mic *m, ne_mic_src src)
{
	memset(m, 0, sizeof(*m));
	m->src = src;
}

void ne_mic_push48k(ne_mic *m, const int16_t *s, uint32_t n)
{
	uint32_t w = m->w, i;

	for (i = 0; i < n; i++)
	{
		if (w - m->r >= NE_MIC_RING)
		{
			m->over++;		/* full: the rest of this push is dropped (only the consumer moves r) */
			break;
		}
		m->ring[w & MASK] = s[i];
		w++;
	}
	barrier();				/* the samples are in the ring before w says so */
	m->w = w;
}

static void meter(ne_mic *m, const int16_t *out, uint32_t n)
{
	uint32_t i;

	for (i = 0; i < n; i++)
	{
		if (m->last < 0 && out[i] >= 0)
			m->cross++;
		m->last = out[i];
		if (++m->out_n >= m->rate)
		{
			m->pitch_hz = m->cross;
			m->cross = 0;
			m->out_n = 0;
		}
	}
}

uint32_t ne_mic_pull(ne_mic *m, int16_t *out, uint32_t n, uint32_t rate)
{
	uint32_t i = 0;

	if (!rate)
		rate = 48000;
	if (rate != m->rate)
	{
		m->rate = rate;
		m->out_n = m->cross = 0;
		m->frac = 0;
	}
	if (m->src == NE_MIC_TONE)
	{
		uint32_t step = (uint32_t)(((uint64_t)NE_MIC_TONE_HZ << 32) / rate);

		for (i = 0; i < n; i++)
		{
			out[i] = (int16_t)(sine[m->phase >> 24] / 4);	/* about -12 dBFS */
			m->phase += step;
		}
	}
	else if (m->src == NE_MIC_PICO)
	{
		uint32_t step = (48000u << 16) / rate, r = m->r, w = m->w;

		barrier();				/* read w before the samples it covers */
		if (m->refill && (int32_t)(w - r) < NE_MIC_PREFILL)
			i = n;			/* still refilling after an underrun: this whole pull is silence */
		else
			m->refill = 0;
		for (; i < n; i++)
		{
			int32_t a, b;

			/* signed: downsampling moves r by up to 5 per sample, so r can step past w; unsigned, w - r would then
			 * read as "plenty" and old samples would come out as new (12-04, M7) */
			if ((int32_t)(w - r) < 2)
			{
				if ((int32_t)(w - r) < 0)
					r = w;		/* never leave the reader ahead of the writer */
				m->frac = 0;
				m->under++;
				m->refill = 1;		/* a jitter buffer: play again only once 10 ms are buffered */
				break;
			}
			a = m->ring[r & MASK];
			b = m->ring[(r + 1) & MASK];
			out[i] = (int16_t)(a + (int32_t)(((int64_t)(b - a) * (int64_t)m->frac) >> 16));
			m->frac += step;
			r += m->frac >> 16;
			m->frac &= 0xffff;
		}
		m->r = r;
	}
	for (; i < n; i++)
		out[i] = 0;
	meter(m, out, n);
	return n;
}
