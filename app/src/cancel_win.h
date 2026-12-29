/* 0.98 (NEXT_UPDATE_LIST 16): the Circle window before a start (main.c launch_cancel_window), the part that decides.
 * Only a NEW press of the cancel button counts: a button that is already down when the window opens (the user's thumb
 * still on it from the screen before) never cancels, and no other button does. host/cancel_win_test.c
 * 0.98 final (12-23, the slim): "before the window" = before the MOUNT (main.c start() takes the buttons there and
 * hands them in), so a Circle that goes down while the game is being mounted and is still down at the first look
 * cancels at that look; and the window is 2.5 s, not 1.5.
 * The mount itself is WATCHED too (Bananafuzzbuddy's taps in D5 went down and up inside it): busy.c's thread looks at the pad
 * each time it wakes while the main thread waits in the mount (cancel_watch_step), and a Circle that went down there
 * cancels at the window's opening (cancel_win_seen). The looks are 50 ms apart on the clock (cancel_win_sleep_us):
 * a look also draws a frame, so 50 looks with a 50 ms sleep each were 3.3 s and more */
#ifndef PRISM_APP_CANCEL_WIN_H
#define PRISM_APP_CANCEL_WIN_H

#define LAUNCH_CANCEL_MS	2500	/* how long the window is open */
#define LAUNCH_CANCEL_STEP_MS	50	/* one look at the pad per step */

/* how many looks at the pad the window has */
static inline int cancel_win_steps(void)
{
	return LAUNCH_CANCEL_MS / LAUNCH_CANCEL_STEP_MS;
}

/* one look: *was = the buttons at the look before (at the window's opening for the first), now = the buttons now,
 * mask = the cancel button. 1 = cancel. */
static inline int cancel_win_step(unsigned *was, unsigned now, unsigned mask)
{
	int hit = ((now & ~*was) & mask) != 0;

	*was = now;
	return hit;
}

/* the mount's watch, one look: *was = the buttons at the look before (start()'s own look for the first), now = the
 * buttons now, *seen collects every button that went DOWN since the watch began. A button held from before the watch
 * never gets into *seen */
static inline void cancel_watch_step(unsigned *was, unsigned *seen, unsigned now)
{
	*seen |= now & ~*was;
	*was = now;
}

/* at the window's opening: 1 = the cancel button went down while the game was being mounted */
static inline int cancel_win_seen(unsigned seen, unsigned mask)
{
	return (seen & mask) != 0;
}

/* the sleep after look number `look` (0 = the first), elapsed_us after the window opened: up to the next look's time
 * on the clock, never longer than one step, 0 when the look and its frame already took the step */
static inline unsigned cancel_win_sleep_us(unsigned long long elapsed_us, int look)
{
	const unsigned long long step = LAUNCH_CANCEL_STEP_MS * 1000ULL, due = (unsigned long long)(look + 1) * step;

	if (elapsed_us >= due)
		return 0;
	return due - elapsed_us > step ? (unsigned)step : (unsigned)(due - elapsed_us);
}

/* 0.98 final5 (12-24): where the cancel is offered at all. A PSP or PS3 start, a disc the XMB starts and a PS2 start
 * that goes through the XMB are handed to the system (cellGameExecGame) or to webMAN INSIDE the mount step (launch.c
 * launch_prepare), before the window, and nothing takes that back: a "Cancelled" there would not be true. main.c asks
 * launch_own() before the mount (ask) and shows "Circle: cancel" only then; the window opens only when that was shown
 * AND the mount step really left the start to Prism: the PS2 hand-over (ps2) or a program started as Prism quits
 * (self, the PS1 emulator). Anything else: no window, no "Cancelled", the start goes on as it did before 0.98 */
static inline int cancel_win_open(int ask, int ps2, int self)
{
	return ask && (ps2 || self);
}

/* 0.98 item 24 (Bananafuzzbuddy 12-21, the slim: Circle tapped many times cancelled the start, and the next taps walked back to
 * the home screen and out of Prism). After a cancel the pad is only watched, not obeyed: the guard ends when Circle has
 * been up for CANCEL_GUARD_MS without a break, or after CANCEL_GUARD_MAX_MS whatever the pad says (a stuck button). */
#define CANCEL_GUARD_MS		1000
#define CANCEL_GUARD_MAX_MS	6000

/* one look in the guard: *quiet = looks in a row with the button up, *n = looks so far (both 0 before the first look).
 * 1 = the guard is over */
static inline int cancel_guard_step(int *quiet, int *n, unsigned now, unsigned mask)
{
	*quiet = (now & mask) ? 0 : *quiet + 1;
	*n += 1;
	return *quiet >= CANCEL_GUARD_MS / LAUNCH_CANCEL_STEP_MS || *n >= CANCEL_GUARD_MAX_MS / LAUNCH_CANCEL_STEP_MS;
}

#endif
