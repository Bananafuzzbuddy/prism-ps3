/* the pick screen's popups drawn by the app's own ui.c / cardpop.c, one picture; and every fixed line measured. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "gfx.h"
#include "ui.h"
#include "look.h"
#include "cardpop.h"
#include "screens.h"
u32 *fb; unsigned frame; u64 (*ui_clock)(void);
void spectrum_bar(float a, float b, float y, float h, int s, int al) { (void)s; (void)al; rect(a, y, b, y + h, RGBA(0x7F, 0xE3, 0xFF, 0x80)); }
static void shot(const char *p) { FILE *f = fopen(p, "wb"); int i; fprintf(f, "P6\n%d %d\n255\n", CW, CH); for (i = 0; i < CW * CH; i++) { fputc(fb[i] >> 16 & 255, f); fputc(fb[i] >> 8 & 255, f); fputc(fb[i] & 255, f); } fclose(f); }
static void one(const char *out, const char *name, const cardpop_row *r, int n, int sel, const char *t, const char *s, const char *h)
{
	char p[300]; memset(fb, 0x10, CW * CH * 4); cardpop_draw(r, n, sel, 0, t, s, h); snprintf(p, sizeof p, "%s/%s.ppm", out, name); shot(p);
}
static int bad; static void fits(int f, const char *s, int room) { int w = text_w(f, s, 0); if (w > room) bad++; printf("%s %3d of %3d  %s\n", w > room ? "TOO WIDE" : "ok", w, room, s); }
int main(int c, char **v)
{
	static const cardpop_row a[] = { { "Turn everything off", "1 on", 0, 0 }, { "MGS3D2.cht", "Beside the game", 0, 0 }, { "SLUS-21243_01B2FA7F.pnach", "On the console: 1 on", 1, 0 } };
	static const cardpop_row b[] = { { "Widescreen 16:9", "Widescreen: On", 1, 0 }, { "No Letterbox V2", "Off", 0, 0 }, { "Sound fix", "Cannot run here", 0, 1 } };
	static const cardpop_row g[] = { { "Metal Gear Solid 3: Subsistence", "1 on", 1, 0 }, { "SOCOM II: U.S. Navy SEALs", "Off", 0, 0 }, { "Tiny Tees", "File is gone", 0, 0 } };
	static const cardpop_row m[] = { { "No file for SLUS_212.43." }, { "On a USB drive: .pnach" }, { "files in the folder" }, { "PRISM_PATCHES, .cht files" }, { "in PRISM_CHEATS." } };
	static const char *h[] = { "X: on / off  " DOT "  Circle: save and go back", "X: choose  " DOT "  Circle: back", "X: replace  " DOT "  Circle: back", "The console has a different file with this name" };
	unsigned i;
	(void)c; fb = calloc(CW * CH, 4); 

	one(v[1], "games", g, 3, 0, "Patches and cheats", "Choose a game", h[1]); one(v[1], "files", a, 3, 1, "Patches and cheats", "Metal Gear Solid 3: Subsistence", h[1]);
	one(v[1], "entries", b, 3, 1, "SLUS-21243_01B2FA7F.pnach", "Metal Gear Solid 3: Subsistence", h[0]); one(v[1], "message", m, 5, 0, "Patches and cheats", "Metal Gear Solid 3: Subsistence", "Circle: back");
	for (i = 0; i < 4; i++) fits(F_SMALL, h[i], 400);
	fits(F_BOLD, "Replace the file on the console?", 400); fits(F_BODY, "Turn everything off", CARDPOP_NAME_W); fits(F_BODY, "PRISM_PATCHES, .cht files", CARDPOP_NAME_W); fits(F_BODY, "MMMMMMMMMMMMMMMMMMMMMMMMMM", CARDPOP_NAME_W);
	fits(F_SMALL, "On the console: 12 on", CARDPOP_INFO_W); fits(F_SMALL, "Cannot run here", CARDPOP_INFO_W); fits(F_SMALL, "Widescreen: Off", CARDPOP_INFO_W);
	fits(F_SMALL, "No PS2 games on the hard disk, a USB drive or a server.", 600);
	return bad;
}
