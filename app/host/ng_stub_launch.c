/* 0.97 test 9: ne_launch_test's stand-in for netgames.c (no NET game is in its world: a call here is a failure).
 * 0.99: the apply cases start one server game; they set ng_stub_allow for that start only */
#include <stdio.h>
#include <stdlib.h>
struct game_t_;
int ng_stub_allow;
int ng_keys(const void *g, char *keys, int n, char *why, int why_n)
{
	(void)g;
	if (ng_stub_allow)
	{
		snprintf(keys, (size_t)n, "ns=192.0.2.10:38008\nnsfile=/PS2ISO/MGS3D2.ISO\nnsip=192.0.2.242\n");
		return 0;
	}
	snprintf(why, (size_t)why_n, "ng_keys called for a game that is not on a server");
	fprintf(stderr, "FAIL ng_keys called\n");
	exit(5);
}
