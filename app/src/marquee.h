/* 0.97 test 2 (Bananafuzzbuddy 12-17: card names too long for the tab or row are cut off). The timing of ui.c's marquee():
 * a text wider than its place is still for 1.5 s, scrolls left at 30 pixels a second (half a pixel a frame) to
 * its end, is still for 1.5 s, and starts again. Pure C (host/vmcbank_test.c checks it). */
#ifndef PRISM_MARQUEE_H
#define PRISM_MARQUEE_H

#define MARQUEE_SLOTS	4	/* 0 the card tab, 1 a sheet's row, 2 the card picker's row, 3 spare */
#define MARQUEE_HOLD	90	/* frames still at each end */

/* frames since slot's key last changed (a new row or tab chosen starts again at 0) */
static inline unsigned marquee_t(int slot, unsigned key, unsigned now)
{
	static unsigned k[MARQUEE_SLOTS], since[MARQUEE_SLOTS];

	if (slot < 0 || slot >= MARQUEE_SLOTS)
		return 0;
	if (k[slot] != key + 1u)
	{
		k[slot] = key + 1u;
		since[slot] = now;
	}
	return now - since[slot];
}

/* how far left a text "over" pixels too wide is drawn at t */
static inline int marquee_off(int over, unsigned t)
{
	unsigned run, cyc;

	if (over <= 0)
		return 0;
	run = (unsigned)over * 2u;
	cyc = MARQUEE_HOLD + run + MARQUEE_HOLD;
	t %= cyc;
	return t < MARQUEE_HOLD ? 0 : t < MARQUEE_HOLD + run ? (int)((t - MARQUEE_HOLD) / 2u) : over;
}

#endif
