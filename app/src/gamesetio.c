/* 0.97 test 4: the per-game settings file on the console (gamesetio.h) */
#include <stdio.h>
#include <string.h>
#include <lv2/sysfs.h>
#include <sys/file.h>	/* sysLv2FsRename */
#include "gamesetio.h"

static int c_mkdir(const char *p)
{
	sysFSStat st;

	if (sysFsStat(p, &st) == 0)
		return (st.st_mode & 0170000) == 0040000 ? 0 : -1;
	return sysFsMkdir(p, 0777) == 0 ? 0 : -1;
}

static int c_unlink(const char *p)
{
	sysFSStat st;

	if (sysFsStat(p, &st) != 0)
		return 0;	/* not there: gone */
	return sysFsUnlink(p) == 0 ? 0 : -1;
}

static int c_rename(const char *a, const char *b)
{
	return sysLv2FsRename(a, b) == 0 ? 0 : -1;
}

const gs_ops gs_console = { c_mkdir, c_unlink, c_rename, NULL };

void gs_game_key(const game_t *g, char *out, int n)
{
	gs_key(g->kind == KIND_OPL ? NULL : g->id, g->name, g->kind == KIND_OPL, out, n);
}

/* the name= a hashed key is checked against (an ID key checks nothing) */
static const char *gs_name(const game_t *g)
{
	return g->name;
}

int gs_game_get(const game_t *g, const char *k, char *out, int n)
{
	char key[GS_KEY_MAX];

	gs_game_key(g, key, sizeof key);
	return gs_get_one(GS_DIR, key, gs_name(g), k, out, n);
}

int gs_game_set(const game_t *g, const char *k, const char *v)
{
	char key[GS_KEY_MAX];

	gs_game_key(g, key, sizeof key);
	return gs_set_one(&gs_console, GS_DIR, key, gs_name(g), k, v);
}

int gs_game_load(const game_t *g, gs_t *s)
{
	char key[GS_KEY_MAX];

	gs_game_key(g, key, sizeof key);
	return gs_load(GS_DIR, key, gs_name(g), s);
}

int gs_game_reset(const game_t *g)
{
	char key[GS_KEY_MAX];

	gs_game_key(g, key, sizeof key);
	return gs_reset(&gs_console, GS_DIR, key);
}

static int old_live = 1;

void gs_start(void)
{
	int r = gs_migrate(&gs_console, GS_DIR, GS_OLD_CARDS, GS_OLD_PSPL);
	FILE *f = fopen("/dev_hdd0/tmp/prism_gameset.log", "a");

	old_live = r < 0;
	if (f)
	{
		fprintf(f, "gameset: migrate %d (%s)\n", r, old_live ? "old files still read" : "done");
		fclose(f);
	}
}

int gs_old_live(void)
{
	return old_live;
}
