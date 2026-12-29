/* 0.97 test 8: the memory card popup (cardpop.h). Plain drawing: no file is read here. */
#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "look.h"
#include "screens.h"
#include "cardpop.h"

int cardpop_top(int sel, int top, int n)
{
	if (n <= CARDPOP_ROWS)
		return 0;
	if (sel < top)
		top = sel;
	if (sel >= top + CARDPOP_ROWS)
		top = sel - CARDPOP_ROWS + 1;
	if (top > n - CARDPOP_ROWS)
		top = n - CARDPOP_ROWS;
	return top < 0 ? 0 : top;
}

#define PX0	104.0f
#define PX1	536.0f
#define ROW_H	30
#define NAME_X	CARDPOP_NAME_X
#define NAME_W	CARDPOP_NAME_W
#define INFO_R	CARDPOP_INFO_R
#define INFO_W	CARDPOP_INFO_W

void cardpop_draw(const cardpop_row *r, int n, int sel, int top, const char *title, const char *sub, const char *hint)
{
	char t[200];
	int k, rows = n < CARDPOP_ROWS ? n : CARDPOP_ROWS, more = n > CARDPOP_ROWS;
	int h = 76 + ROW_H * rows + (more ? 20 : 0) + 30, y0 = (448 - h) / 2, ry = y0 + 70;

	rect(LX0, 0.0f, LX1, 448.0f, RGBA(0x02, 0x04, 0x0C, 0x60));
	rect(PX0, (float)y0, PX1, (float)(y0 + h), RGBA(0x0D, 0x14, 0x33, 0x80));
	frame_rect(PX0, (float)y0, PX1, (float)(y0 + h), 1.0f, LINE);
	spectrum_bar(PX0, PX1, (float)y0, 2.0f, 6, 0x80);
	fit(t, sizeof t, F_BOLD, title, (int)(PX1 - PX0) - 32);
	text_centre(F_BOLD, 320, y0 + 14, 0, INK, t);
	fit(t, sizeof t, F_SMALL, sub, (int)(PX1 - PX0) - 32);
	text_centre(F_SMALL, 320, y0 + 44, 1, DIM, t);
	for (k = 0; k < rows && top + k < n; k++)
	{
		const cardpop_row *e = &r[top + k];
		int i = top + k, y = ry + ROW_H * k, on = i == sel;
		col_t ic = e->grey ? AMBER : e->glow ? GLOW : on ? INK : DIM;
		unsigned mt = on ? marquee_t(2, (unsigned)i, frame) : 0;	/* one clock for the chosen row's name and info */

		if (on)
		{
			rect(PX0 + 10.0f, (float)y - 5.0f, PX1 - 10.0f, (float)y + 23.0f, RGBA(0x7F, 0xE3, 0xFF, 0x1C));
			frame_rect(PX0 + 10.0f, (float)y - 5.0f, PX1 - 10.0f, (float)y + 23.0f, 1.0f, GLOW);
		}
		if (on && text_w(F_BODY, e->name, 0) > NAME_W)
			marquee(F_BODY, NAME_X, y, NAME_W, 0, e->grey ? DIM : INK, e->name, mt);
		else
		{
			fit(t, sizeof t, F_BODY, e->name, NAME_W);
			text(F_BODY, NAME_X, y, on && !e->grey ? INK : DIM, t);
		}
		if (cardpop_info_scrolls(on, text_w(F_SMALL, e->info, 0), INFO_W))
			marquee(F_SMALL, INFO_R - INFO_W, y + 3, INFO_W, 0, ic, e->info, mt);	/* 0.98 item 23 */
		else
		{
			fit(t, sizeof t, F_SMALL, e->info, INFO_W);
			text(F_SMALL, INFO_R - text_w(F_SMALL, t, 0), y + 3, ic, t);
		}
	}
	if (more)
	{
		float ax = PX1 - 4.0f - 6.0f, ty = (float)ry - 2.0f, by = (float)(ry + ROW_H * rows) - 12.0f;

		if (top > 0)
			quad(ax, ty, ax, ty, ax - 5.0f, ty + 7.0f, ax + 5.0f, ty + 7.0f, GLOW, GLOW, GLOW, GLOW);
		if (top + rows < n)
			quad(ax - 5.0f, by, ax + 5.0f, by, ax, by + 7.0f, ax, by + 7.0f, GLOW, GLOW, GLOW, GLOW);
		snprintf(t, sizeof t, "%d OF %d", sel + 1, n);
		text_centre(F_SMALL, 320, ry + ROW_H * rows + 2, 1, DIM, t);
	}
	text_centre(F_SMALL, 320, y0 + h - 26, 0, DIM, hint);
}
