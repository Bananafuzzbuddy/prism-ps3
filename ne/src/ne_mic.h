/* ne_mic.h: the virtual headset's mic data (PS2_USB_DESIGN.md). A 48 kHz mono s16 ring (the Pico pushes), or a
 * generated tone; pulled at the rate the game picked. Pure (no netemu calls). No floating point: the module is built
 * -msoft-float. One producer (the Pico's completion callback) and one consumer (the frame pass), on different threads:
 * the producer writes ring then w, the consumer reads w and moves r, and neither ever writes the other's index. */
#ifndef PRISM_NE_MIC_H
#define PRISM_NE_MIC_H

#include <stdint.h>

#define NE_MIC_RING	4096		/* samples at 48 kHz, power of two (85 ms) */
#define NE_MIC_TONE_HZ	1000		/* NE's own source; the Pico sends 440 Hz */
#define NE_MIC_PREFILL	480		/* after an underrun, refill 10 ms before playing again (a jitter buffer; 12-04) */

typedef enum { NE_MIC_OFF = 0, NE_MIC_TONE = 1, NE_MIC_PICO = 2 } ne_mic_src;

typedef struct
{
	ne_mic_src src;
	int16_t ring[NE_MIC_RING];
	volatile uint32_t w, r;		/* free-running 48 kHz indexes: producer w, consumer r */
	uint32_t phase;			/* tone: one cycle = 2^32 */
	uint32_t frac;			/* resampler position between ring[r] and ring[r+1], Q16 */
	int16_t last;			/* last sample handed out (zero crossings) */
	uint32_t out_n, cross, pitch_hz;	/* pitch: rising zero crossings per `rate` samples handed out */
	uint32_t under, over, rate;
	int refill;			/* 1 after an underrun: silent until NE_MIC_PREFILL samples are buffered */
} ne_mic;

void     ne_mic_init(ne_mic *m, ne_mic_src src);
void     ne_mic_push48k(ne_mic *m, const int16_t *s, uint32_t n);	/* Pico samples, host order */
uint32_t ne_mic_pull(ne_mic *m, int16_t *out, uint32_t n, uint32_t rate);	/* -> n, always fills n (silence on underrun) */

#endif
