/* cht_build.c's output, read and run by the module's own ne_cheat.c (vid77, cut for the PC by lr/cheats/host/mk_pnjudge.py).
 * Folder t/ holds slim_step1's files under their console names. Exit code = failures. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "cht_build.h"
#include "cht_apply.h"
#include "gamesetio.h"
extern unsigned char ee[0x2000000];
int ne_cheat_load(const char *); void ne_cheat_pass(void);

static int checks, fails;
static void ok(const char *w, int g) { checks++; if (!g) fails++; printf("%s %s\n", g ? "PASS" : "FAIL", w); }
static int u(const char *p) { return access(p, F_OK) ? 0 : unlink(p); }
int ne_prism_exact(void) { return 1; }
const gs_ops gs_console = { NULL, u, rename, NULL };
void gs_game_key(const game_t *g, char *o, int n) { gs_key(g->id, g->name, 0, o, n); }
int gs_game_get(const game_t *g, const char *k, char *o, int n) { char key[GS_KEY_MAX]; gs_game_key(g, key, sizeof key); return gs_get_one("t/games", key, g->name, k, o, n); }
int ne_ufs_open(const char *p) { (void)p; return access(CB_OUT, R_OK) ? -1 : 3; }
int ne_ufs_read(int fd, unsigned long long off, void *b, unsigned long long n) { FILE *f = fopen(CB_OUT, "rb"); int r; (void)fd; (void)off; r = (int)fread(b, 1, n, f); fclose(f); return r; }
void ne_ufs_close(int fd) { (void)fd; }
static void put(const char *p, const char *s) { FILE *f = fopen(p, "wb"); fputs(s, f); fclose(f); }
static unsigned w(unsigned a) { return ee[a] | ee[a+1] << 8 | ee[a+2] << 16 | (unsigned)ee[a+3] << 24; }
static void sw(unsigned a, unsigned v) { int i; for (i = 0; i < 4; i++) ee[a + i] = (unsigned char)(v >> 8 * i); }

int main(void)
{
	static game_t g;
	static char big[60000];
	int i, k, o;

	strcpy(g.id, "SLUS_212.43"); strcpy(g.name, "MGS3D2.ISO");
	ok("slim step: the file is made", cht_build_launch_file(&g) == 1);
	ok("slim step: the module takes 1 line", ne_cheat_load("SLUS21243") == 1);
	sw(0x2050AC, 0x3F800000); ne_cheat_pass();
	ok("slim step: the picture word is 0.75", w(0x2050AC) == 0x3F400000);
	sw(0x2050AC, 0x3F800000); ne_cheat_pass();
	ok("slim step: held against the game", w(0x2050AC) == 0x3F400000);
	ok("another game's serial: no line", ne_cheat_load("SLUS21359") == 0);
	u("t/games/SLUS_212.43.txt");
	ok("settings file gone (Reset): 0 and no file", cht_build_launch_file(&g) == 0 && access(CB_OUT, F_OK));

	put("t/games/SLUS_212.43.txt", "ver=1\nname=MGS3D2.ISO\ncheat=SLUS-21243_01B2FA7F.pnach\n");
	put(CB_USR "/patches/SLUS-21243_01B2FA7F.pnach", "[W]\npatch=0,EE,20300000,extended,00000011\npatch=1,EE,20300004,extended,00000022\n");
	put(CB_PICKS "/SLUS_212.43.txt", "SLUS-21243_01B2FA7F.pnach\n@crc 01B2FA7F\n@wait 00100000 27BD8000\n0\tW\n");
	ok(".pnach: made", cht_build_launch_file(&g) == 1);
	ok(".pnach: the module takes both lines", ne_cheat_load("SLUS21243") == 2);
	ne_cheat_pass();
	ok(".pnach: nothing before the program is there", !w(0x300000) && !w(0x300004));
	sw(0x100000, 0x27BD8000); ne_cheat_pass();
	ok(".pnach: both written when it is", w(0x300000) == 0x11 && w(0x300004) == 0x22);
	sw(0x300000, 7); sw(0x300004, 7); ne_cheat_pass();
	ok(".pnach: once stays, hold comes back", w(0x300000) == 7 && w(0x300004) == 0x22);

	put("t/games/SLUS_212.43.txt", "ver=1\nname=MGS3D2.ISO\ncheat=SLUS_212.43.cht\n");
	put(CB_PICKS "/SLUS_212.43.txt", "SLUS_212.43.cht\n0\tBig\n");
	for (k = 1024; k <= 1025; k++)
	{
		o = sprintf(big, "Big\n");
		for (i = 0; i < k; i++) o += sprintf(big + o, "%08X 00000001\n", 0x400000 + i);
		put(CB_USR "/cheats/SLUS_212.43.cht", big);
		i = cht_build_launch_file(&g);
		ok(k == 1024 ? "1024 lines: made, and the module takes all" : "1025 lines: not made", k == 1024 ? i == 1 && ne_cheat_load("SLUS21243") == 1024 : i == 0);
	}
	printf("\n%d checks, %d failed\n", checks, fails);
	return fails;
}
