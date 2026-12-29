/* 0.98 item 24 (c) (Bananafuzzbuddy 12-21: yes): Circle on the home screen asks "Quit Prism?" instead of quitting at once.
 * On the slim, Circle tapped many times to cancel a start walked back to the home screen and out of Prism. So the
 * question is NEVER answered by Circle: Circle opens it and Circle closes it again; only X on "Quit" quits. Tapping
 * Circle any number of times cannot leave Prism. The part that decides, in plain C: host/home_quit_test.c */
#ifndef PRISM_APP_HOME_QUIT_H
#define PRISM_APP_HOME_QUIT_H

typedef struct
{
	int open;	/* the question is on the screen */
	int quit;	/* 1: "Quit" is the chosen button, 0: "Stay" */
} home_quit_t;

/* Circle on the home screen with no question up: the question opens, "Quit" chosen (Circle then X quits) */
static inline void home_quit_ask(home_quit_t *q)
{
	q->open = 1;
	q->quit = 1;
}

/* one frame's NEW presses while the question is up. Returns 1 = quit Prism. Left / Right move between the two
 * buttons; Circle closes the question (and wins over X pressed in the same frame); X takes the chosen button. */
static inline int home_quit_pad(home_quit_t *q, int circle, int cross, int left_right)
{
	if (!q->open)
		return 0;
	if (left_right)
		q->quit ^= 1;
	if (circle)
	{
		q->open = 0;
		return 0;
	}
	if (cross)
	{
		q->open = 0;
		return q->quit;
	}
	return 0;
}

#endif
