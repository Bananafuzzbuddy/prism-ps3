/* cht_build.c on the PC: real files under ./t, the per-game settings answered here. Exit code = failures. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include "cht_build.h"
#include "gamesetio.h"

static int checks, fails, unlink_bad, exact = 1;
int ne_prism_exact(void);
int ne_prism_exact(void) { return exact; }
static char val[GS_VMAX], buf[70000];
static void ok(const char *w, int g) { checks++; if (!g) fails++; printf("%s %s\n", g ? "PASS" : "FAIL", w); }
static int u(const char *p) { return unlink_bad ? -1 : access(p, F_OK) ? 0 : unlink(p); }
static int mv(const char *a, const char *b) { return access(b, F_OK) ? rename(a, b) : -1; }	/* as on the PS3: never over a file */
const gs_ops gs_console = { NULL, u, mv, NULL };
void gs_game_key(const game_t *g, char *o, int n) { gs_key(g->id, g->name, 0, o, n); }
int gs_game_get(const game_t *g, const char *k, char *o, int n) { (void)g; if (strcmp(k, "cheat") || !val[0]) return 0; snprintf(o, (size_t)n, "%s", val); return 1; }

static void put(const char *p, const char *s) { FILE *f = fopen(p, "wb"); if (!f) { printf("BROKEN %s\n", p); exit(99); } fputs(s, f); fclose(f); }
static const char *get(const char *p) { FILE *f = fopen(p, "rb"); size_t n = f ? fread(buf, 1, sizeof buf - 1, f) : 0; buf[n] = 0; if (f) fclose(f); return f ? buf : NULL; }
static int has(const char *s) { const char *t = get(CB_OUT); return t && strstr(t, s); }
#define STALE put(CB_OUT, "stale")

int main(void)
{
	static game_t g, h;
	const char *PN = "SLUS-21243_01B2FA7F.pnach";
	int i, r;

	strcpy(g.id, "SLUS_212.43");
	strcpy(h.name, "No Serial.iso");
	put(CB_USR "/cheats/SLUS_212.43.cht", "Health\n0019A3C0 00000001\n");
	put(CB_PICKS "/SLUS_212.43.txt", "SLUS_212.43.cht\n0\tHealth\n");

	STALE; ok("nothing picked: 0 and the old file is gone", cht_build_launch_file(&g) == 0 && !get(CB_OUT));
	strcpy(val, "SLUS_212.43.cht");
	STALE; ok("a picked .cht is placed", cht_build_launch_file(&g) == 1 && has("0019A3C0 00000001") && !has("stale"));
	exact = 0; unlink(CB_LOG); STALE;
	ok("another netemu in flash: 0, no file", cht_build_launch_file(&g) == 0 && !get(CB_OUT));
	ok("and the log does not say applied", get(CB_LOG) && strstr(buf, "not this Prism's") && !strstr(buf, "applied"));
	unlink(CB_LOG); { char k[GS_VMAX]; strcpy(k, val); val[0] = 0; cht_build_launch_file(&g); strcpy(val, k); }
	ok("nothing picked is still what is said", get(CB_LOG) && strstr(buf, "nothing picked"));
	exact = 1; strcpy(val, "gone.cht");
	STALE; ok("names differ: 0, old file gone", cht_build_launch_file(&g) == 0 && !get(CB_OUT));
	strcpy(val, "sub/x.cht");
	mkdir(CB_USR "/cheats/sub", 0777);
	put(CB_USR "/cheats/sub/x.cht", "\"G /ID SLUS-21243\"\nHealth\n0019A3C0 00000001\n");
	put(CB_PICKS "/SLUS_212.43.txt", "sub/x.cht\n0\tHealth\n");
	STALE; ok("a name with a folder is not followed", cht_build_launch_file(&g) == 0 && !get(CB_OUT));

	strcpy(val, PN);
	put(CB_PICKS "/SLUS_212.43.txt", "SLUS-21243_01B2FA7F.pnach\n@crc 01B2FA7F\n@wait 00100000 27BD8000\n0\tW\n");
	STALE; ok("picked .pnach nowhere: 0, old file gone", cht_build_launch_file(&g) == 0 && !get(CB_OUT));
	put(CB_USR "/patches/SLUS-21243_01B2FA7F.pnach", "[W]\npatch=1,EE,20123450,extended,00000001\n");
	ok("the downloaded one", cht_build_launch_file(&g) == 1 && has("20123450 00000001"));
	put(CB_USR "/my_patches/SLUS-21243_01B2FA7F.pnach", "[W]\npatch=1,EE,20123450,extended,00000002\n");
	ok("the player's own goes first", cht_build_launch_file(&g) == 1 && has("20123450 00000002"));
	ok("no .new is left", access(CB_OUT ".new", F_OK) != 0);

	strcpy(val, "No.cht");
	put(CB_USR "/cheats/No.cht", "Health\n0019A3C0 00000001\n");
	{ char k[GS_KEY_MAX], p[300]; gs_game_key(&h, k, sizeof k); snprintf(p, sizeof p, "%s/%s.txt", CB_PICKS, k); put(p, "No.cht\n0\tHealth\n"); }
	STALE; ok("a game with no serial: 0, old file gone", cht_build_launch_file(&h) == 0 && !get(CB_OUT));

	strcpy(val, PN);
	unlink_bad = 1; STALE; r = cht_build_launch_file(&g); unlink_bad = 0;
	ok("old file cannot go: failed, so no cheats=1", r < 0);
	ok("the log says it", get(CB_LOG) && strstr(buf, "could not place"));
	for (i = 0; i < 1500; i++) cht_build_launch_file(&g);
	{ struct stat st; ok("the log stays bounded", !stat(CB_LOG, &st) && st.st_size < 66000); }

	cht_game_forget(&g);
	ok("forget removes the picks", access(CB_PICKS "/SLUS_212.43.txt", F_OK) != 0);
	cht_game_forget(&g);
	STALE; ok("after forget: 0, old file gone", cht_build_launch_file(&g) == 0 && !get(CB_OUT));
	printf("\n%d checks, %d failed\n", checks, fails);
	return fails;
}
