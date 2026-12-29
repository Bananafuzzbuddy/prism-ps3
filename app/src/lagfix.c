/* See lagfix.h. */
#include <stdio.h>
#include <string.h>
#include "lagfix.h"
#include "vidset.h"
#include "gamesetio.h"
#include "check.h"
#include "ne_install.h"
#include "ne_prism.h"

int lag_state(void)
{
#ifdef PRISM_NE_LAGFIX
	const int build = 1;
#else
	const int build = 0;
#endif
	return lag_rule(build, chk.nonbc && chk.cobra, chk.hen, chk.ne == NE_INSTALLED, chk.ne == NE_OLDER, ne_prism_exact());
}

int lag_game_off(const game_t *g)
{
	char w[16];

	return gs_game_get(g, LAG_KEY, w, sizeof w) ? lag_word_off(w) : 0;
}

int lag_game_set(const game_t *g, int off)
{
	if (off != 0 && off != 1)
		return -1;
	return gs_game_set(g, LAG_KEY, off ? LAG_OFF_WORD : NULL) ? -1 : 0;
}

int lag_for(const game_t *g)
{
	char w[16];

	return lag_value(lag_state() == VID_ST_OK, vid_game_can(g), gs_game_get(g, LAG_KEY, w, sizeof w) ? w : NULL);
}
