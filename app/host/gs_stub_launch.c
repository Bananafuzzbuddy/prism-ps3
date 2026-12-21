/* 0.97 test 4: ne_launch_test's stand-in for the per-game settings file (gamesetio.h): no game has a file, and the old
 * psp_launcher.txt is still read, which is what 0.95.2's launch.c (the differential's base) does. */
#include "gamesetio.h"

int gs_game_get(const game_t *g, const char *k, char *out, int n)
{
	(void)g;
	(void)k;
	if (n > 0)
		out[0] = 0;
	return 0;
}

int gs_game_set(const game_t *g, const char *k, const char *v)
{
	(void)g;
	(void)k;
	(void)v;
	return 0;
}

int gs_old_live(void)
{
	return 1;
}
