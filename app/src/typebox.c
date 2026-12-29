/* See typebox.h. */
#ifdef PRISM_CONFIG_FETCH
#include <stdio.h>
#include <string.h>
#include "typebox.h"
#include <ppu-types.h>
#include "screens.h"	/* PAD_* */

static const char *const keys[2][TB_ROWS] = {
	{ "1234567890-_=", "qwertyuiop/?&", "asdfghjkl.:;@", "zxcvbnm,%+~!$" },
	{ "1234567890-_=", "QWERTYUIOP/?&", "ASDFGHJKL.:;@", "ZXCVBNM,%+~!$" } };

char tb_char(const typebox_t *t, int row, int col)
{
	return keys[t->caps][row][col];
}

unsigned tb_held(tb_rep *h, unsigned now, unsigned was, u64 clock)
{
	unsigned k = now & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT | PAD_SQUARE), hit = now & ~was;

	if (k != h->key)
	{
		h->key = k;
		h->at = clock + TB_HZ * 4 / 10;
	}
	else if (k && clock >= h->at)
	{
		hit |= k;
		h->at = clock + TB_HZ * 9 / 100;
	}
	return hit;
}

int tb_press(typebox_t *t, unsigned hit)
{
	int n = (int)strlen(t->s);

	if (hit & PAD_CIRCLE)
		return -1;
	if (hit & PAD_START)
		return 1;
	if (hit & PAD_L1)
		t->caps = !t->caps;
	if (hit & PAD_LEFT)
		t->col = (t->col + TB_COLS - 1) % TB_COLS;
	if (hit & PAD_RIGHT)
		t->col = (t->col + 1) % TB_COLS;
	if (hit & PAD_UP)
		t->row = (t->row + TB_ROWS - 1) % TB_ROWS;
	if (hit & PAD_DOWN)
		t->row = (t->row + 1) % TB_ROWS;
	if ((hit & PAD_SQUARE) && n)
		t->s[n - 1] = 0;
	if ((hit & PAD_CROSS) && n < t->cap)
	{
		t->s[n] = tb_char(t, t->row, t->col);
		t->s[n + 1] = 0;
	}
	return 0;
}

#ifndef TB_KEYS_ONLY
#include <sysutil/sysutil.h>
#include "gfx.h"
#include "ui.h"
#include "look.h"
#include "pad.h"

#define X0	104.0f		/* cardpop.c's box */
#define X1	536.0f
#define Y0	96
#define WIDE	396		/* one line of the text */
#define LINES	5

int tb_fit(int font, const char *s, int room)
{
	char t[300];
	int n = (int)strlen(s);

	for (snprintf(t, sizeof t, "%s", s); n > 1 && text_w(font, t, 0) > room; t[n] = 0)
		n--;
	return n;
}

void typebox_draw(const typebox_t *t, const char *title, const char *before)
{
	char all[300], ln[300], k[2] = { 0, 0 };
	int r, c, i, n = 0, at[40], y = Y0 + 48;

	rect(LX0, 0.0f, LX1, 448.0f, RGBA(0x02, 0x04, 0x0C, 0x60));
	rect(X0, Y0, X1, 350.0f, RGBA(0x0D, 0x14, 0x33, 0x80));
	frame_rect(X0, Y0, X1, 350.0f, 1.0f, LINE);
	text_centre(F_BOLD, 320, Y0 + 14, 0, INK, title);
	snprintf(all, sizeof all, "%s%s_", before, t->s);
	for (i = 0; all[i] && n < 39; i += tb_fit(F_SMALL, all + i, WIDE))
		at[n++] = i;
	at[n] = i;
	for (i = n > LINES ? n - LINES : 0; i < n; i++, y += 16)	/* the end is always in view */
	{
		snprintf(ln, sizeof ln, "%.*s", at[i + 1] - at[i], all + at[i]);
		text(F_SMALL, 122, y, INK, ln);
	}
	for (r = 0; r < TB_ROWS; r++)
		for (c = 0; c < TB_COLS; c++)
		{
			int x = 138 + 30 * c, on = r == t->row && c == t->col;

			y = Y0 + 138 + 22 * r;
			if (on)
			{
				rect((float)x - 13.0f, (float)y - 3.0f, (float)x + 13.0f, (float)y + 18.0f, RGBA(0x7F, 0xE3, 0xFF, 0x1C));
				frame_rect((float)x - 13.0f, (float)y - 3.0f, (float)x + 13.0f, (float)y + 18.0f, 1.0f, GLOW);
			}
			k[0] = tb_char(t, r, c);
			text_centre(F_BODY, x, y, 0, on ? INK : DIM, k);
		}
	text_centre(F_SMALL, 320, 324, 0, DIM, "X: type  " DOT "  Square: delete  " DOT "  L1: capitals  " DOT "  START: done");
}

int tb_run(char *s, int size, const char *title, const char *before)
{
	static typebox_t t;
	tb_rep held = { 0, 0 };
	unsigned was = pad_buttons();
	int r;

	memset(&t, 0, sizeof t);
	t.row = 1;	/* on the q */
	t.cap = (size < (int)sizeof t.s ? size : (int)sizeof t.s) - 1;
	snprintf(t.s, (size_t)t.cap + 1, "%s", s);
	for (;;)
	{
		unsigned now = pad_buttons();

		r = tb_press(&t, tb_held(&held, now, was, ui_clock()));
		was = now;
		sysUtilCheckCallback();
		frame++;
		if (gfx_dead || r < 0)
			return 0;
		if (r)
		{
			snprintf(s, (size_t)size, "%s", t.s);
			return 1;
		}
		ui_draw();
		typebox_draw(&t, title, before);
		gfx_present();
	}
}
#endif
#endif
