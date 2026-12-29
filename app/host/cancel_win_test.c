/* 0.98: the Circle window before a start (src/cancel_win.h), on the PC. bash host/cancel_win_test.sh */
#include <stdio.h>
#include "cancel_win.h"

#define CIRCLE	0x20u
#define CROSS	0x40u
#define START	0x08u

static int checks, fails;

static void ok(const char *what, int good)
{
	checks++;
	if (!good)
		fails++, printf("FAIL %s\n", what);
}

/* the window run over a pad history (one entry per look, the last one held to the end): the look that cancelled, or -1 */
static int run(unsigned at_open, const unsigned *h, int n)
{
	unsigned was = at_open;
	int t;

	for (t = 0; t < cancel_win_steps(); t++)
		if (cancel_win_step(&was, h[t < n ? t : n - 1], CIRCLE))
			return t;
	return -1;
}

/* 0.98 final: a whole start as main.c and busy.c run it. at_entry = the buttons start() takes before the mount; m = the
 * pad at each of the mount's watched looks (nm of them; 0 = no ticker, nothing watched); h = the window's looks.
 * -2 = cancelled at the window's opening by a press during the mount, else as run() */
static int start_run(unsigned at_entry, const unsigned *m, int nm, const unsigned *h, int n)
{
	unsigned was = at_entry, seen = 0;
	int i, t;

	for (i = 0; i < nm; i++)
		cancel_watch_step(&was, &seen, m[i]);
	if (cancel_win_seen(seen, CIRCLE))
		return -2;
	for (t = 0; t < cancel_win_steps(); t++)
		if (cancel_win_step(&was, h[t < n ? t : n - 1], CIRCLE))
			return t;
	return -1;
}

/* the window's length on the clock, in us, when every look and its frame take frame_us */
static unsigned long long win_len(unsigned frame_us)
{
	unsigned long long el = 0;
	int t;

	for (t = 0; t < cancel_win_steps(); t++)
	{
		el += frame_us;
		el += cancel_win_sleep_us(el, t);
	}
	return el;
}

/* 0.98 item 24 (a): the guard after a cancel, run over a pad history (the last entry held to the end): the look at which
 * it ended (1 = the first), or -1 if it had not ended after 1000 looks */
static int guard(const unsigned *h, int n)
{
	int quiet = 0, looks = 0, t;

	for (t = 0; t < 1000; t++)
		if (cancel_guard_step(&quiet, &looks, h[t < n ? t : n - 1], CIRCLE))
			return t + 1;
	return -1;
}

int main(void)
{
	static const unsigned none[] = { 0 }, held[] = { CIRCLE }, press3[] = { 0, 0, 0, CIRCLE }, cross[] = { CROSS, CROSS, 0, CROSS | START },
		rel_press[] = { CIRCLE, CIRCLE, 0, 0, CIRCLE }, with_cross[] = { CROSS, CROSS | CIRCLE }, all_but[] = { ~CIRCLE },
		tap[] = { 0, CIRCLE, 0 }, cross_then[] = { CROSS, CROSS, CROSS, 0, 0, CIRCLE }, reflex[] = { CIRCLE, 0 }, held_let_go[] = { CIRCLE, CIRCLE, 0 },
		cross_reflex[] = { CROSS | CIRCLE, CIRCLE, 0 };
	unsigned last[64];
	int i;

	ok("C01 the window is open 2 to 3 seconds (0.98 final: 2.5, was 1.5)", LAUNCH_CANCEL_MS >= 2000 && LAUNCH_CANCEL_MS <= 3000);
	ok("C02 it looks at the pad at least 20 times a second and the steps fill the window", LAUNCH_CANCEL_STEP_MS <= 50 && LAUNCH_CANCEL_STEP_MS > 0
		&& cancel_win_steps() * LAUNCH_CANCEL_STEP_MS == LAUNCH_CANCEL_MS && cancel_win_steps() <= 64);
	ok("C03 nothing pressed: the game starts", run(0, none, 1) == -1);
	ok("C04 Circle already down at the opening and held: the game starts", run(CIRCLE, held, 1) == -1);
	ok("C05 Circle pressed at the fourth look: cancelled at that look", run(0, press3, 4) == 3);
	ok("C06 Cross and START never cancel", run(0, cross, 4) == -1 && run(CROSS, cross, 4) == -1);
	ok("C07 Circle held from before, let go, pressed again: cancelled at the new press", run(CIRCLE, rel_press, 5) == 4);
	ok("C08 Circle pressed while Cross is still down: cancelled", run(CROSS, with_cross, 2) == 1);
	ok("C09 every button but Circle: the game starts", run(0, all_but, 1) == -1);
	ok("C10 a one-look tap: cancelled", run(0, tap, 3) == 1);
	ok("C11 Circle down at the first look (not at the opening): cancelled at once", run(0, held, 1) == 0);
	ok("C12 the user's own Cross let go, then Circle: cancelled", run(CROSS, cross_then, 6) == 5);
	for (i = 0; i < 64; i++)
		last[i] = 0;
	last[cancel_win_steps() - 1] = CIRCLE;
	ok("C13 a press at the last look still cancels", run(0, last, cancel_win_steps()) == cancel_win_steps() - 1);
	{
		/* 0.98 item 24 (a): after a cancel, Circle is ignored until it has been up for a second */
		static unsigned h[400];
		const int q = CANCEL_GUARD_MS / LAUNCH_CANCEL_STEP_MS, cap = CANCEL_GUARD_MAX_MS / LAUNCH_CANCEL_STEP_MS;
		int k;

		ok("C14 the guard: 1 second of quiet, never longer than 6 seconds, the cap at least 3 times the quiet", CANCEL_GUARD_MS == 1000
			&& CANCEL_GUARD_MAX_MS == 6000 && q == 20 && cap == 120);
		ok("C15 nothing pressed after the cancel: over after exactly 1 second", guard(none, 1) == q);
		for (k = 0; k < 400; k++)
			h[k] = k < 10 ? CIRCLE : 0;
		ok("C16 Circle still down for half a second, then let go: over 1 second after the release", guard(h, 400) == 10 + q);
		for (k = 0; k < 400; k++)
			h[k] = k < 60 && k % 5 == 0 ? CIRCLE : 0;	/* a tap every quarter second for 3 seconds: the last at look 55 */
		ok("C17 Circle tapped again and again: never over while the taps go on, over 1 second after the last", guard(h, 400) == 56 + q);
		ok("C18 Circle held for good (a stuck button): over at 6 seconds, not before, not never", guard(held, 1) == cap);
		ok("C19 other buttons held do not keep the guard up", guard(all_but, 1) == q && guard(cross, 4) == q);
		for (k = 0; k < 400; k++)
			h[k] = k == q - 1 ? CIRCLE : 0;	/* one tap at the very last quiet look */
		ok("C20 a tap just before the second is up starts the second again", guard(h, 400) == q + q);
		for (k = 0; k < 400; k++)
			h[k] = k % 10 == 0 ? CIRCLE : 0;	/* a tap every half second, for ever */
		ok("C21 taps that never stop: the 6 second cap ends it", guard(h, 400) == cap);
		for (k = 0; k < 400; k++)
			h[k] = k < 3 ? CIRCLE | CROSS : k < 6 ? CROSS : 0;
		ok("C22 Circle with Cross, then Cross alone: the second counts from Circle's release", guard(h, 400) == 3 + q);
	}
	/* 0.98 final (12-23, the slim, D5): the buttons "at the opening" are now the buttons BEFORE the mount (main.c start();
	 * host/i2324_text.py checks where they are taken). The mount is not watched: the first look is the first after it */
	ok("C23 Circle up when the start began, pressed during the mount, let go at the second look: cancelled at the first look", run(0, reflex, 2) == 0);
	ok("C24 Circle held from the list through the mount, let go in the window: the game starts", run(CIRCLE, held_let_go, 3) == -1);
	ok("C25 X still down from the start, Circle pressed during the mount: cancelled at the first look", run(CROSS, cross_reflex, 3) == 0);
	{
		/* 0.98 final: the mount is watched (busy.c's thread, cancel_watch_step) and the window is on the clock */
		static const unsigned m_tap[] = { 0, 0, CIRCLE, CIRCLE, 0, 0 }, m_held[] = { CIRCLE, CIRCLE, CIRCLE }, m_held_go[] = { CIRCLE, CIRCLE, 0, 0 },
			m_again[] = { CIRCLE, 0, CIRCLE, 0 }, m_cross[] = { CROSS, 0, CROSS | START, 0 }, m_last[] = { 0, 0, 0, CIRCLE }, m_none[] = { 0, 0, 0 },
			m_x_then[] = { CROSS, CROSS, 0, CIRCLE, 0 };
		unsigned was = 0, seen = 0;

		ok("C26 Circle tapped inside the mount (down and up before the window): cancelled at the opening", start_run(0, m_tap, 6, none, 1) == -2);
		ok("C27 Circle held from the list through the whole mount and the window: the game starts", start_run(CIRCLE, m_held, 3, held, 1) == -1);
		ok("C28 Circle held from the list, let go during the mount: the game starts", start_run(CIRCLE, m_held_go, 4, none, 1) == -1);
		ok("C29 Circle held from the list, let go and pressed again during the mount: cancelled at the opening", start_run(CIRCLE, m_again, 4, none, 1) == -2);
		ok("C30 Cross and START tapped during the mount: the game starts", start_run(CROSS, m_cross, 4, none, 1) == -1);
		ok("C31 Circle down at the mount's last look and still down in the window: cancelled at the opening, once", start_run(0, m_last, 4, held, 1) == -2);
		ok("C32 nothing in the mount, Circle at the fourth look of the window: cancelled at that look", start_run(0, m_none, 3, press3, 4) == 3);
		ok("C33 no ticker (nothing watched), Circle went down in the mount and is still down: cancelled at the first look", start_run(0, m_none, 0, held, 1) == 0);
		ok("C34 the user's own X let go in the mount, then Circle tapped there: cancelled at the opening", start_run(CROSS, m_x_then, 5, none, 1) == -2);
		cancel_watch_step(&was, &seen, CROSS);
		cancel_watch_step(&was, &seen, CROSS | CIRCLE);
		cancel_watch_step(&was, &seen, 0);
		ok("C35 the watch keeps every button that went down, and the last look's buttons", seen == (CROSS | CIRCLE) && was == 0);
		ok("C36 only the cancel button in what was seen counts", cancel_win_seen(CROSS | START, CIRCLE) == 0 && cancel_win_seen(CROSS | CIRCLE, CIRCLE) == 1
			&& cancel_win_seen(0, CIRCLE) == 0);
		ok("C37 the sleep fills the step up: 50 ms after a look that took no time, 33 after a 17 ms frame, 0 after a 50 or 80 ms one",
			cancel_win_sleep_us(0, 0) == 50000 && cancel_win_sleep_us(17000, 0) == 33000 && cancel_win_sleep_us(50000, 0) == 0 && cancel_win_sleep_us(80000, 0) == 0);
		ok("C38 the sleep is never longer than one step, whatever the clock says", cancel_win_sleep_us(0, 7) == 50000 && cancel_win_sleep_us(67000, 1) == 33000);
		ok("C39 the window is 2.5 s on the clock with 17 ms and with 33 ms frames (not 3.3 s and more)", win_len(17000) == LAUNCH_CANCEL_MS * 1000ULL
			&& win_len(33000) == LAUNCH_CANCEL_MS * 1000ULL);
		ok("C40 frames slower than a step: no sleep at all, the looks themselves are the window", win_len(80000) == 80000ULL * cancel_win_steps());
	}
	/* 0.98 final5: where the window opens (ask = launch_own() before the mount; ps2 / self = what the mount step left) */
	ok("C41 the window opens for a start that was offered the cancel and is still Prism's own: the PS2 hand-over, or a program started as Prism quits",
		cancel_win_open(1, 1, 0) == 1 && cancel_win_open(1, 0, 1) == 1 && cancel_win_open(1, 1, 1) == 1);
	ok("C42 no window when the mount step handed the start over after all (the XMB route as a fallback)", cancel_win_open(1, 0, 0) == 0);
	ok("C43 no window where the mount's screen did not offer the cancel, whatever the mount left", cancel_win_open(0, 1, 0) == 0 && cancel_win_open(0, 0, 1) == 0
		&& cancel_win_open(0, 1, 1) == 0 && cancel_win_open(0, 0, 0) == 0);
	printf("cancel_win: %d checks, %d FAILED\n", checks, fails);
	return fails ? 1 : 0;
}
