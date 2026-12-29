/* src/cfg_place.c on the PC with real files under t/. Exit code = failures. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "cfg_place.h"
#include "gamesetio.h"
#include "cht_launch.h"

static int checks, fails, no_unlink, fail_rename;
static const char *seen_at_move;	/* the record as it is when the config is moved into place */
static char rec_then[600];
static void ok(const char *w, int g) { checks++; if (!g) fails++; printf("%s %s\n", g ? "PASS" : "FAIL", w); }
static int rd(const char *p, char *b, int n) { FILE *f = fopen(p, "rb"); int k; if (!f) return -1; k = (int)fread(b, 1, (size_t)n - 1, f); b[k] = 0; fclose(f); return k; }
static int c_unlink(const char *p) { return access(p, F_OK) ? 0 : no_unlink && strstr(p, ".CONFIG") ? -1 : unlink(p); }
static int c_mkdir(const char *p) { return access(p, F_OK) ? mkdir(p, 0755) : 0; }
static int c_rename(const char *a, const char *b)
{
	if (strstr(b, ".CONFIG")) { seen_at_move = b; rd(CP_REC, rec_then, sizeof rec_then); if (fail_rename) return -1; }
	return access(b, F_OK) ? rename(a, b) : -1;
}
const gs_ops gs_console = { c_mkdir, c_unlink, c_rename, NULL };
static void putn(const char *p, const void *s, int n) { FILE *f = fopen(p, "wb"); fwrite(s, 1, (size_t)n, f); fclose(f); }
static void put(const char *p, const char *s) { putn(p, s, (int)strlen(s)); }
static int is(const char *p, const char *s) { static char b[9000]; int n = rd(p, b, sizeof b); return s ? n == (int)strlen(s) && !strcmp(b, s) : n < 0; }
#define CAR "t/iso/Prism Launcher.iso"
#define HDD "t/iso/MGS3D2.ISO"

int main(void)
{
	static game_t g, h;
	static char big[CP_MAX + 2];
	char b[600];
	int i;

	setvbuf(stdout, NULL, _IONBF, 0);
	strcpy(g.id, "SLUS_212.43"); strcpy(h.id, "SCUS_971.34");
	put("t/pack/CUSTOM/SLUS_212.43.CONFIG", "custom"); put("t/pack/NET/SLUS_212.43.CONFIG", "net"); put("t/pack/NET/SCUS_971.34.CONFIG", "socom");
	put("t/pack/GX/SLUS_999.99.CONFIG", "gx");
	ok("USB: CUSTOM first, beside the carrier", cfg_place_launch_file(&g, CAR, 1) == CP_PLACED && is(CAR ".CONFIG", "custom"));
	ok("the record was there before the file", seen_at_move && strstr(rec_then, CAR ".CONFIG"));
	ok("no work file left", is(CP_TMP, NULL));
	ok("the next game: NET, the old one gone", cfg_place_launch_file(&h, CAR, 1) == CP_PLACED && is(CAR ".CONFIG", "socom"));
	ok("a hard-disk game: beside its image, the carrier's gone", cfg_place_launch_file(&g, HDD, 1) == CP_PLACED && is(HDD ".CONFIG", "custom") && is(CAR ".CONFIG", NULL));
	ok("again: the same", cfg_place_launch_file(&g, HDD, 1) == CP_PLACED && is(HDD ".CONFIG", "custom"));
	ok("off: gone, and the record too", cfg_place_launch_file(&g, HDD, 0) == CP_NONE && is(HDD ".CONFIG", NULL) && is(CP_REC, NULL));
	cfg_place_launch_file(&g, CAR, 1); strcpy(h.id, "SLUS_999.99");
	ok("a game with none (GX is not read): the last one's is gone", cfg_place_launch_file(&h, CAR, 1) == CP_NONE && is(CAR ".CONFIG", NULL));
	h.id[0] = 0; cfg_place_launch_file(&g, CAR, 1);
	ok("no serial: none, the last one's gone", cfg_place_launch_file(&h, CAR, 1) == CP_NONE && is(CAR ".CONFIG", NULL));
	strcpy(h.id, "../NET/SLUS"); put("t/pack/NET/SLUS.CONFIG", "bad"); ok("a serial that is no serial is never a path", cfg_place_launch_file(&h, CAR, 1) == CP_NONE);

	put(HDD ".CONFIG", "mine");
	ok("the player's own: kept and used", cfg_place_launch_file(&g, HDD, 1) == CP_PLAYERS && is(HDD ".CONFIG", "mine"));
	ok("the player's own: kept with the setting off", cfg_place_launch_file(&g, HDD, 0) == CP_NONE && is(HDD ".CONFIG", "mine"));
	put(HDD ".CONFIG", "custom");
	ok("the player's own, same as the pack's: still the player's", cfg_place_launch_file(&g, HDD, 1) == CP_PLAYERS && cfg_place_launch_file(&g, HDD, 0) == CP_NONE && is(HDD ".CONFIG", "custom"));
	unlink(HDD ".CONFIG");
	cfg_place_launch_file(&g, HDD, 1); put(HDD ".CONFIG", "custoM");
	ok("changed by the player since: his now", cfg_place_launch_file(&g, CAR, 1) == CP_PLACED && is(HDD ".CONFIG", "custoM"));
	cfg_place_launch_file(&g, CAR, 0); unlink(HDD ".CONFIG");

	cfg_place_launch_file(&g, HDD, 1); no_unlink = 1;
	ok("the last one cannot be removed: said, nothing new, still known", cfg_place_launch_file(&g, CAR, 1) == CP_E_OLD && is(CAR ".CONFIG", NULL) && !is(CP_REC, NULL));
	strcpy(g.path, HDD); ok("beside the game's own image: its own config, no reason to stop", cfg_place_launch_file(&g, HDD, 1) == CP_E_OLD);
	g.path[0] = 0;
	no_unlink = 0;
	ok("and it goes the next time", cfg_place_launch_file(&g, CAR, 0) == CP_NONE && is(HDD ".CONFIG", NULL));
	strcpy(g.path, "t/usb/a.iso"); strcpy(h.path, "t/usb/b.iso"); strcpy(h.id, "SCUS_971.34"); cfg_place_launch_file(&g, CAR, 1); no_unlink = 1;
	ok("another game's beside the launcher image, cannot go: stop", cfg_place_launch_file(&h, CAR, 1) == CP_E_STALE && is(CAR ".CONFIG", "custom"));
	ok("the same with the setting off", cfg_place_launch_file(&h, CAR, 0) == CP_E_STALE);
	ok("tidy that fails says so", cfg_place_tidy(CAR) == -1 && !is(CP_REC, NULL));
	no_unlink = 0;
	ok("whose file, by its path", cfg_place_is_ours(CAR ".CONFIG") && !cfg_place_is_ours(HDD ".CONFIG") && !cfg_place_is_ours(CAR));
	ok("tidy: Prism's beside the launcher image goes, and the record", cfg_place_tidy(CAR) == 0 && is(CAR ".CONFIG", NULL) && is(CP_REC, NULL));
	ok("tidy again: nothing to do", cfg_place_tidy(CAR) == 0);
	put(CAR ".CONFIG", "mine"); ok("tidy: the player's own stays", cfg_place_tidy(CAR) == 0 && is(CAR ".CONFIG", "mine")); unlink(CAR ".CONFIG");
	cfg_place_launch_file(&g, HDD, 1);
	ok("tidy: one beside a game's own image stays, still known", cfg_place_tidy(CAR) == 0 && is(HDD ".CONFIG", "custom") && cfg_place_is_ours(HDD ".CONFIG"));
	cfg_place_launch_file(&g, CAR, 0); g.path[0] = 0;
	fail_rename = 1;
	ok("it cannot be put in place: nothing there, no record", cfg_place_launch_file(&g, CAR, 1) == CP_E_MOVE && is(CAR ".CONFIG", NULL) && is(CP_REC, NULL) && is(CP_TMP, NULL));
	fail_rename = 0;
	mkdir(CP_REC, 0755); put(CP_REC "/x", "x");
	ok("no record can be written: nothing is placed", cfg_place_launch_file(&g, CAR, 1) == CP_E_OLD && is(CAR ".CONFIG", NULL));
	unlink(CP_REC "/x"); rmdir(CP_REC);

	chmod("t", 0755); symlink("/nowhere/x", CP_REC);	/* not there to read, and cannot be written */
	ok("the record cannot be written: that is what is said", cfg_place_launch_file(&g, CAR, 1) == CP_E_REC && is(CAR ".CONFIG", NULL) && is(CP_TMP, NULL));
	unlink(CP_REC);

	put(CP_REC, "garbage\n"); put(CAR ".CONFIG", "x");
	ok("a damaged record removes nothing", cfg_place_launch_file(&g, CAR, 1) == CP_PLAYERS && is(CAR ".CONFIG", "x"));
	snprintf(b, sizeof b, "6 %08X %s\n", cl_hash("custom", 6), "t/iso/MGS3D2.ISO"); put(CP_REC, b); put(HDD, "custom");
	ok("a record that does not name a .CONFIG removes nothing", (cfg_place_launch_file(&g, HDD, 0), is(HDD, "custom")));
	unlink(CAR ".CONFIG");

	memset(big, 'a', sizeof big); putn("t/pack/CUSTOM/SLUS_212.43.CONFIG", big, CP_MAX + 1);
	ok("too big in CUSTOM: NET's is used", cfg_place_launch_file(&g, CAR, 1) == CP_PLACED && is(CAR ".CONFIG", "net"));
	putn("t/pack/CUSTOM/SLUS_212.43.CONFIG", big, CP_MAX); big[CP_MAX] = 0;
	ok("the biggest that fits", cfg_place_launch_file(&g, CAR, 1) == CP_PLACED && is(CAR ".CONFIG", big));
	put("t/pack/CUSTOM/SLUS_212.43.CONFIG", "");
	ok("an empty one is not used", cfg_place_launch_file(&g, CAR, 1) == CP_PLACED && is(CAR ".CONFIG", "net"));
	memset(b, 'd', 590); b[590] = 0;
	ok("a path too long: none, and the last one's gone", cfg_place_launch_file(&g, b, 1) == CP_NONE && is(CAR ".CONFIG", NULL));
	put(HDD ".CONFIG", "mine"); cfg_place_launch_file(&g, CAR, 1);
	ok("whose file it is", !cfg_players_there(CAR) && cfg_players_there(HDD) && !cfg_players_there("t/iso/none.iso"));
	mkdir(CP_GOT, 0755); put(CP_GOT "/SLUS_212.43.CONFIG", "fetched");
	ok("the one the player fetched comes before the pack", cfg_place_launch_file(&g, CAR, 1) == CP_PLACED && is(CAR ".CONFIG", "fetched"));
	i = rd("t/log", big, sizeof big);
	ok("the log says which", i > 0 && strstr(big, "SLUS_212.43: 1, placed, CUSTOM, 6 bytes") && strstr(big, "the player's own") && strstr(big, "SCUS_971.34: -5, an earlier start"));
	printf("\n%d checks, %d failed\n", checks, fails);
	return fails;
}
