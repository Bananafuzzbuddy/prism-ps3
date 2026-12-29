/* See cfg_place.h. */
#ifdef PRISM_CONFIG_APPLY
#include <stdio.h>
#include <string.h>
#include "cfg_place.h"
#include "cht_launch.h"		/* cl_hash */
#include "gamesetio.h"

#define PATH_N	512

/* the whole file; its length, -1 = not there, -2 = cap or more, or a read error */
static int slurp(const char *p, char *b, int cap)
{
	FILE *f = fopen(p, "rb");
	int n;

	if (!f)
		return -1;
	n = (int)fread(b, 1, (size_t)cap, f);
	if (n == cap || ferror(f))
		n = -2;
	fclose(f);
	return n;
}

static int spit(const char *p, const char *b, int n)
{
	FILE *f = fopen(p, "wb");
	int ok;

	if (!f)
		return -1;
	ok = fwrite(b, 1, (size_t)n, f) == (size_t)n;
	ok = fclose(f) == 0 && ok;
	return ok ? 0 : -1;
}

/* the file the record names, into path, when it is still what Prism placed. 1 = it is */
static int placed(char *path)
{
	char r[PATH_N + 32], b[CP_MAX + 1];
	int n = slurp(CP_REC, r, sizeof r), size, m, end = 0;
	unsigned hash;

	if (n <= 0)
		return 0;
	r[n] = 0;
	if (sscanf(r, "%d %8X %511[^\n]%n", &size, &hash, path, &end) != 3 || r[end] != '\n'
	    || strlen(path) <= 7 || strcmp(path + strlen(path) - 7, ".CONFIG"))
		return 0;
	m = slurp(path, b, sizeof b);
	return m >= 0 && m == size && cl_hash(b, m) == hash;
}

/* the last start's file goes. 0 = nothing of Prism's is left; -1 = it could not be removed */
static int remove_last(void)
{
	char path[PATH_N];

	if (placed(path) && gs_console.unlink(path))
		return -1;
	return gs_console.unlink(CP_REC) ? -1 : 0;
}

int cfg_place_is_ours(const char *config_path)
{
	char path[PATH_N];

	return placed(path) && !strcmp(path, config_path);
}

int cfg_place_tidy(const char *launcher)
{
	char to[PATH_N];

	snprintf(to, sizeof to, "%s.CONFIG", launcher);
	return cfg_place_is_ours(to) ? remove_last() : 0;
}

int cfg_players_there(const char *mounted)
{
	char to[PATH_N];
	FILE *f;

	snprintf(to, sizeof to, "%s.CONFIG", mounted);
	f = fopen(to, "rb");
	if (!f)
		return 0;
	fclose(f);
	return !cfg_place_is_ours(to);
}

int cfg_serial_ok(const char *s)	/* SLUS_212.43: it goes into a path */
{
	int i;

	for (i = 0; s[i]; i++)
		if (!(i < 4 ? s[i] >= 'A' && s[i] <= 'Z' : i == 4 ? s[i] == '_' : i == 8 ? s[i] == '.' : s[i] >= '0' && s[i] <= '9'))
			return 0;
	return i == 11;
}

static void say(const game_t *g, int r, const char *set, int len)
{
	FILE *f = fopen(CP_LOG, "ab");

	if (f && fseek(f, 0, SEEK_END) == 0 && ftell(f) > 65536)
	{
		fclose(f);
		f = fopen(CP_LOG, "wb");
	}
	if (!f)
		return;
	fprintf(f, "%s: %d, %s, %s, %d bytes\n", g->id[0] ? g->id : "no serial", r, r == CP_PLACED ? "placed" : r == CP_PLAYERS ? "the player's own is there"
		: r == CP_NONE ? "none" : r == CP_E_OLD ? "the last one could not be removed" : r == CP_E_REC ? "no record could be written"
		: r == CP_E_STALE ? "an earlier start's is still there: not started"
		: r == CP_E_WRITE ? "could not write it" : "could not put it in place", set, len);
	fclose(f);
}

static int place(const char *to, const char *b, int n)
{
	char r[PATH_N + 32], back[CP_MAX + 1];
	FILE *f = fopen(to, "rb");
	int k;

	if (f)
	{
		fclose(f);
		return CP_PLAYERS;	/* Prism's own went before this */
	}
	if (gs_console.unlink(CP_TMP) || spit(CP_TMP, b, n) || slurp(CP_TMP, back, sizeof back) != n || memcmp(back, b, (size_t)n))
	{
		gs_console.unlink(CP_TMP);
		return CP_E_WRITE;
	}
	k = snprintf(r, sizeof r, "%d %08X %s\n", n, cl_hash(b, n), to);
	if (spit(CP_REC, r, k) || slurp(CP_REC, back, sizeof back) != k || memcmp(back, r, (size_t)k))
	{
		gs_console.unlink(CP_TMP);
		gs_console.unlink(CP_REC);
		return CP_E_REC;
	}
	if (gs_console.rename(CP_TMP, to))
	{
		gs_console.unlink(CP_TMP);
		gs_console.unlink(CP_REC);
		return CP_E_MOVE;
	}
	return CP_PLACED;
}

int cfg_place_launch_file(const game_t *g, const char *mounted, int on)
{
	static const char *const sets[3] = { "FETCHED", "CUSTOM", "NET" };
	char p[PATH_N], to[PATH_N], b[CP_MAX + 1];
	int i, n = 0, r = CP_NONE;

	i = snprintf(to, sizeof to, "%s.CONFIG", mounted) < (int)sizeof to && !strchr(to, '\n');
	if (remove_last())
		r = strcmp(mounted, g->path) && cfg_place_is_ours(to) ? CP_E_STALE : CP_E_OLD;	/* a game's own image: the config is its own */
	else if (on && cfg_serial_ok(g->id) && i)
		for (i = 0; i < 3 && r == CP_NONE; i++)
		{
			if (i)
				snprintf(p, sizeof p, CP_PACK "/%s/%s.CONFIG", sets[i], g->id);
			else
				snprintf(p, sizeof p, CP_GOT "/%s.CONFIG", g->id);
			n = slurp(p, b, sizeof b);
			if (n > 0)
			{
				r = place(to, b, n);
				say(g, r, sets[i], n);
				return r;
			}
		}
	say(g, r, on ? "on" : "off", 0);
	return r;
}
#endif
