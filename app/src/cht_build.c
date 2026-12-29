/* See cht_build.h. */
#ifdef PRISM_PATCH_APPLY
#include <stdio.h>
#include <string.h>
#include "cht_build.h"
#include "cht_apply.h"
#include "cht_launch.h"
#include "gamesetio.h"
#include "ne_prism.h"

#define CB_NOT_OURS	11	/* in say(), after cht_apply.h's reasons */

static char src[256 * 1024], picks[48 * 1024], body[CA_BODY];

/* the whole file; its length, -1 = not there, -2 = too big or a read error */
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

static void say(const game_t *g, const char *name, int r, int why, int skipped)
{
	static const char *const w[] = { "applied", "nothing picked", "no picks file", "the picks are for another file", "the picked file is gone or too big",
		"the game's serial is not known", "the file is not for this game", "not a file that can be used", "no entry is on",
		"no wait words", "too many lines", "not used: the PS2 netemu in flash is not this Prism's" };
	FILE *f = fopen(CB_LOG, "ab");

	if (f && fseek(f, 0, SEEK_END) == 0 && ftell(f) > 65536)
	{
		fclose(f);
		f = fopen(CB_LOG, "wb");
	}
	if (!f)
		return;
	fprintf(f, "%s [%s]: %d, %s, %d left out\n", g->id[0] ? g->id : "no serial", name, r, r < 0 ? "could not place the file" : w[why], skipped);
	fclose(f);
}

void cht_picks_path(const game_t *g, char *p, int n)
{
	char key[GS_KEY_MAX];

	gs_game_key(g, key, sizeof key);
	snprintf(p, (size_t)n, "%s/%s.txt", CB_PICKS, key);
}

int cht_build_launch_file(const game_t *g)
{
	const cl_ops ops = { gs_console.unlink, gs_console.rename, NULL };
	char name[GS_VMAX], p[400];
	int np = -1, ns = -1, n, r, why, skipped;
	const char *ext;

	if (!gs_game_get(g, "cheat", name, sizeof name) || strchr(name, '/') || name[0] == '.')
		name[0] = 0;
	if (name[0])
	{
		cht_picks_path(g, p, sizeof p);
		np = slurp(p, picks, sizeof picks);
		ext = strrchr(name, '.');
		if (ext && !strcmp(ext, ".pnach"))
		{
			snprintf(p, sizeof p, "%s/my_patches/%s", CB_USR, name);
			ns = slurp(p, src, sizeof src);
			if (ns == -1)
			{
				snprintf(p, sizeof p, "%s/patches/%s", CB_USR, name);
				ns = slurp(p, src, sizeof src);
			}
		}
		else
		{
			snprintf(p, sizeof p, "%s/cheats/%s", CB_USR, name);
			ns = slurp(p, src, sizeof src);
			if (ns == -1)	/* not the player's own: one fetched from their address (cht_build.h) */
			{
				snprintf(p, sizeof p, "%s/" CB_GOT_CHEATS "/%s", CB_USR, name);
				ns = slurp(p, src, sizeof src);
			}
		}
	}
	n = cht_apply_build(name, np >= 0 ? picks : NULL, np, ns >= 0 ? src : NULL, ns, g->id, body, sizeof body, &skipped, &why);
	if (n > 0 && !ne_prism_exact())	/* another one may not know cheats=1: no file, and no word that it was applied */
	{
		n = 0;
		why = CB_NOT_OURS;
	}
	r = cht_launch_place(&ops, CB_OUT, body, n, NULL);
	say(g, name, r, why, skipped);
	return r;
}

void cht_game_forget(const game_t *g)
{
	char p[400];

	cht_picks_path(g, p, sizeof p);
	gs_console.unlink(p);
}
#endif
