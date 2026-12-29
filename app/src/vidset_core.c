/* See vidset_core.h. */
#include <string.h>
#include "vidset_core.h"
#include "ne_gate.h"

static const char *const word[VID_N] = { "auto", "native", "720p", "1080i", "1080p" };
static const char *const label[VID_N] = { "Auto", "Native", "720p", "1080i", "1080p" };

const char *vid_word(int v)
{
	return v >= 0 && v < VID_N ? word[v] : NULL;
}

int vid_parse(const char *s)
{
	int i;

	if (!s)
		return -1;
	for (i = 0; i < VID_N; i++)
		if (!strcmp(s, word[i]))
			return i;
	return -1;
}

const char *vid_label(int v)
{
	return label[v >= 0 && v < VID_N ? v : VID_AUTO];
}

int vid_resolve(const char *game_word, int dflt)
{
	const int g = vid_parse(game_word);

	if (g >= 0)
		return g;
	return dflt >= 0 && dflt < VID_N ? dflt : VID_AUTO;
}

int vid_next_game(int now)
{
	return now < -1 || now >= VID_N - 1 ? -1 : now + 1;
}

int vid_prev_game(int now)
{
	return now < 0 || now >= VID_N ? (now == -1 ? VID_N - 1 : -1) : now - 1;
}

int vid_rule(int build, int nonbc, int hen, int installed, int older, int exact)
{
	if (!build)
		return VID_ST_NO_BUILD;
	if (!nonbc || hen)
		return VID_ST_NO_MODEL;
	if (older)
		return VID_ST_OLD_NETEMU;
	if (!installed)
		return VID_ST_NO_NETEMU;
	return exact ? VID_ST_OK : VID_ST_UNSURE;
}

const char *vid_why(int st)
{
	return st == VID_ST_OK ? NULL
		: st == VID_ST_OLD_NETEMU ? "The picture size needs the new PS2 netemu: Settings, PS2 netemu, Update."
		: st == VID_ST_NO_NETEMU ? "The picture size needs Prism's PS2 netemu: Settings, PS2 netemu, Install."
		: st == VID_ST_UNSURE ? "Prism cannot tell which PS2 netemu is installed: install the Prism .pkg again."
		: st == VID_ST_NO_MODEL ? "The picture size setting is for PS3 models without PS2 hardware."
		: "This version of Prism has no picture size setting.";
}

int vid_next_default(int now)
{
	return now < 0 || now >= VID_N - 1 ? 0 : now + 1;
}

int vid_game_ok(int family, int kind, int where)
{
	return ne_route(family, 1, kind, where, NULL) == NE_ROUTE_NE;
}
