/* 0.98 item 24 (c): src/home_quit.h on the PC. bash host/i2324_test.sh */
#include <stdio.h>
#include "home_quit.h"

static int checks, fails;

static void ok(const char *what, int good)
{
	checks++;
	if (!good)
		fails++, printf("FAIL %s\n", what);
}

int main(void)
{
	home_quit_t q = { 0, 0 };
	int i, quit = 0;

	ok("Q01 no question up: X, Circle, Left do nothing and it stays closed", !home_quit_pad(&q, 0, 1, 0) && !home_quit_pad(&q, 1, 0, 0) && !home_quit_pad(&q, 0, 0, 1) && !q.open);
	q.open = 0;
	q.quit = 1;
	ok("Q01b no question up, even with Quit left chosen from before: X does not quit", !home_quit_pad(&q, 0, 1, 0) && !q.open);
	home_quit_ask(&q);
	ok("Q02 the question opens with Quit chosen", q.open == 1 && q.quit == 1);
	ok("Q03 Circle closes the question and does not quit", !home_quit_pad(&q, 1, 0, 0) && !q.open);
	/* the home screen as screens.c runs it: Circle with no question = ask; with the question = the pad */
	for (i = 0; i < 101; i++)
	{
		if (!q.open)
			home_quit_ask(&q);
		else
			quit |= home_quit_pad(&q, 1, 0, 0);
	}
	ok("Q04 Circle tapped 101 times never quits Prism", !quit);
	q.open = 0;
	home_quit_ask(&q);
	ok("Q05 Circle then X quits (X on Quit), and the question is closed", home_quit_pad(&q, 0, 1, 0) == 1 && !q.open);
	home_quit_ask(&q);
	ok("Q06 Left moves to Stay and the question stays up", !home_quit_pad(&q, 0, 0, 1) && q.open && q.quit == 0);
	ok("Q06b X on Stay closes it and does not quit", !home_quit_pad(&q, 0, 1, 0) && !q.open);
	home_quit_ask(&q);
	home_quit_pad(&q, 0, 0, 1);
	home_quit_pad(&q, 0, 0, 1);
	ok("Q07 Left then Right is Quit again: X quits", q.quit == 1 && home_quit_pad(&q, 0, 1, 0) == 1);
	home_quit_ask(&q);
	ok("Q08 Circle and X in the same frame: closed, not quit", !home_quit_pad(&q, 1, 1, 0) && !q.open);
	home_quit_ask(&q);
	ok("Q09 Left and X in the same frame: it moves to Stay first, so no quit", !home_quit_pad(&q, 0, 1, 1) && !q.open);
	home_quit_ask(&q);
	ok("Q10 no press: nothing changes", !home_quit_pad(&q, 0, 0, 0) && q.open && q.quit == 1);
	q.quit = 0;
	home_quit_ask(&q);
	ok("Q11 asked again after Stay was chosen last time: Quit is chosen again", q.quit == 1);
	printf("home_quit: %d checks, %d FAILED\n", checks, fails);
	return fails ? 1 : 0;
}
