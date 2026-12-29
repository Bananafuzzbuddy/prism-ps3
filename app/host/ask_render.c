/* the config screen's boxes drawn by the app's cardpop.c and ui.c. usage: ask_render.sh <out dir> */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "gfx.h"
#include "ui.h"
#include "look.h"
#include "screens.h"
#include "cardpop.h"
u32 *fb; unsigned frame; int gfx_dead; u64 (*ui_clock)(void);
static void shot(const char *o, const char *n) { char p[300]; int i; FILE *f; snprintf(p, sizeof p, "%s/%s.ppm", o, n); f = fopen(p, "wb"); fprintf(f, "P6\n%d %d\n255\n", CW, CH); for (i = 0; i < CW * CH; i++) { fputc(fb[i] >> 16 & 255, f); fputc(fb[i] >> 8 & 255, f); fputc(fb[i] & 255, f); } fclose(f); memset(fb, 0, CW * CH * 4); }
void spectrum_bar(float a, float b, float y, float h, int n, int al) { (void)a; (void)b; (void)y; (void)h; (void)n; (void)al; }	/* screens.c: the coloured line on top */
int main(int c, char **v)
{
	static const cardpop_row a[2] = { { "raw.githubusercontent.com", "", 0, 0 }, { "SLUS_212.43.CONFIG", "/someone/some-repository/master/folder/CONFIG/CUSTOM/", 0, 0 } };
	static const cardpop_row q[2] = { { "Not fetched yet", "12 games", 0, 0 }, { "All again", "15 games", 0, 0 } };
	static const cardpop_row w[1] = { { "Asking: 7 of 12", "", 0, 0 } };
	static const cardpop_row r[6] = { { "Saved", "2", 0, 0 }, { "Not on the site", "3", 0, 0 }, { "Failed", "3", 0, 0 }, { "Had one already", "3", 0, 0 }, { "No known serial", "1", 0, 0 }, { "Not asked", "4", 0, 0 } };
	(void)c; fb = calloc(CW * CH, 4);
	cardpop_draw(a, 2, 0, 0, "Ask this address?", "Metal Gear Solid 3", "X: fetch  " DOT "  Circle: back"); shot(v[1], "ask");
	cardpop_draw(q, 2, 0, 0, "Ask this site for each game?", "raw.githubusercontent.com", "X: fetch  " DOT "  Circle: back"); shot(v[1], "all");
	cardpop_draw(w, 1, 0, 0, "PS2 game configs", "Metal Gear Solid 3", "Hold Circle: stop"); shot(v[1], "wait");
	cardpop_draw(r, 6, 0, 0, "PS2 game configs", "Stopped: a config could not be saved.", "Circle: back"); shot(v[1], "result");
	printf("host %d, file %d of %d\n", text_w(F_BODY, a[0].name, 0), text_w(F_BODY, a[1].name, 0), CARDPOP_NAME_W);
	return 0;
}
