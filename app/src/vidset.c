/* See vidset.h. */
#include <stdio.h>
#include <string.h>
#include "vidset.h"
#include "gamesetio.h"
#include "check.h"
#include "ne_install.h"
#include "ne_prism.h"

static int dflt = -1;

int vid_default(void)
{
	if (dflt < 0)
	{
		char w[16] = "";
		FILE *f = fopen(VID_FILE, "rb");
		int v;

		if (f)
		{
			if (fgets(w, sizeof w, f))
				w[strcspn(w, "\r\n")] = 0;
			fclose(f);
		}
		v = vid_parse(w);
		dflt = v < 0 ? VID_AUTO : v;
	}
	return dflt;
}

int vid_default_set(int v)
{
	FILE *f;

	if (!vid_word(v))
		return -1;
	dflt = v;
	if (v == VID_AUTO)
	{
		remove(VID_FILE);
		f = fopen(VID_FILE, "rb");
		if (f)
		{
			fclose(f);
			return -1;
		}
		return 0;
	}
	f = fopen(VID_FILE, "wb");
	if (!f)
		return -1;
	fprintf(f, "%s\n", vid_word(v));
	return fclose(f) == 0 ? 0 : -1;
}

int vid_game(const game_t *g)
{
	char w[16];

	return gs_game_get(g, VID_KEY, w, sizeof w) ? vid_parse(w) : -1;
}

int vid_game_set(const game_t *g, int v)
{
	if (v != -1 && !vid_word(v))
		return -1;
	return gs_game_set(g, VID_KEY, v < 0 ? NULL : vid_word(v)) ? -1 : 0;
}

int vid_state(void)
{
#ifdef PRISM_NE_VIDEO
	const int build = 1;
#else
	const int build = 0;
#endif
	return vid_rule(build, chk.nonbc && chk.cobra, chk.hen, chk.ne == NE_INSTALLED, chk.ne == NE_OLDER, ne_prism_exact());
}

int vid_game_can(const game_t *g)
{
	return vid_game_ok(model_family(chk.model), g->kind, g->where);
}

int vid_for(const game_t *g)
{
	char w[16];

	if (vid_state() != VID_ST_OK || !vid_game_can(g))
		return VID_AUTO;	/* no line: an emulator that is not known to read it gets none */
	return vid_resolve(gs_game_get(g, VID_KEY, w, sizeof w) ? w : NULL, vid_default());
}
