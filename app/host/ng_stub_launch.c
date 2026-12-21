/* 0.97 test 9: ne_launch_test's stand-in for netgames.c (no NET game is in its world: a call here is a failure) */
#include <stdio.h>
#include <stdlib.h>
struct game_t_;
int ng_keys(const void *g, char *keys, int n, char *why, int why_n)
{
	(void)g; (void)keys; (void)n;
	snprintf(why, (size_t)why_n, "ng_keys called for a game that is not on a server");
	fprintf(stderr, "FAIL ng_keys called\n");
	exit(5);
}
