/* See lagfix_core.h. */
#include <string.h>
#include "lagfix_core.h"
#include "vidset_core.h"

int lag_word_off(const char *w)
{
	if (!w)
		return 0;
	return !strcmp(w, LAG_OFF_WORD);
}

int lag_value(int state_ok, int game_ok, const char *game_word)
{
	if (!state_ok || !game_ok)
		return 0;	/* no line: an emulator that is not known to read it gets none */
	return lag_word_off(game_word) ? 0 : LAG_FIX_ON;
}

int lag_rule(int build, int nonbc, int hen, int installed, int older, int exact)
{
	return vid_rule(build, nonbc, hen, installed, older, exact);
}

const char *lag_label(int off)
{
	return off ? "Off" : "On";
}

const char *lag_why(int st)
{
	return st == VID_ST_OK ? NULL
		: st == VID_ST_OLD_NETEMU ? "Less input delay needs the new PS2 netemu: Settings, PS2 netemu, Update."
		: st == VID_ST_NO_NETEMU ? "Less input delay needs Prism's PS2 netemu: Settings, PS2 netemu, Install."
		: st == VID_ST_UNSURE ? "Prism cannot tell which PS2 netemu is installed: install the Prism .pkg again."
		: st == VID_ST_NO_MODEL ? "Less input delay is for PS3 models without PS2 hardware."
		: "This version of Prism has no input delay setting.";
}
