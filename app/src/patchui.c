/* See patchui.h. */
#if defined(PRISM_PATCH_APPLY) || defined(PRISM_CONFIG_FETCH)
#include <stdio.h>
#include <string.h>
#include <sysutil/sysutil.h>
#include "patchui.h"
#include "gfx.h"
#include "look.h"
#include "pad.h"
#include "screens.h"

void pu_wait(const game_t *g, const char *title, const char *line)
{
	cardpop_row r;

	memset(&r, 0, sizeof r);
	snprintf(r.name, sizeof r.name, "%s", line);
	pu_wait_hint(g, title, &r, "Please wait");
}

void pu_wait_hint(const game_t *g, const char *title, const cardpop_row *r, const char *hint)
{
	sysUtilCheckCallback();
	frame++;
	if (gfx_dead)
		return;
	ui_draw();
	cardpop_draw(r, 1, 0, 0, title, g->shown, hint);
	gfx_present();
}

int pu_list(const cardpop_row *r, int n, int *sel, const char *title, const char *sub, const char *hint)
{
	int top = cardpop_top(*sel, 0, n);
	unsigned before = pad_buttons();

	for (;;)
	{
		unsigned b = pad_buttons(), hit = b & ~before;

		before = b;
		sysUtilCheckCallback();
		frame++;
		if (gfx_dead)
			return 0;
		if (hit & PAD_UP)
			*sel = *sel ? *sel - 1 : n - 1;
		if (hit & PAD_DOWN)
			*sel = *sel < n - 1 ? *sel + 1 : 0;
		if (hit & PAD_L1)		/* a page: a list of games can be long */
			*sel = *sel > CARDPOP_ROWS ? *sel - CARDPOP_ROWS : 0;
		if (hit & PAD_R1)
			*sel = *sel + CARDPOP_ROWS < n ? *sel + CARDPOP_ROWS : n - 1;
		top = cardpop_top(*sel, top, n);
		if (hit & (PAD_CIRCLE | PAD_TRIANGLE))
			return 0;
		if (hit & PAD_CROSS)
			return 1;
		ui_draw();
		cardpop_draw(r, n, *sel, top, title, sub, hint);
		gfx_present();
	}
}

/* a message in a few short rows (word-wrapped at 26 characters) */
void pu_message(const game_t *g, const char *title, const char *msg)
{
	cardpop_row r[CARDPOP_ROWS];
	int n = 0, sel = 0;
	const char *p = msg;

	memset(r, 0, sizeof r);
	while (*p && n < CARDPOP_ROWS)
	{
		int len = (int)strlen(p), cut;

		while (*p == ' ')
			p++;
		len = (int)strlen(p);
		if (len <= 26)
			cut = len;
		else
		{
			cut = 26;
			while (cut > 1 && p[cut] != ' ')
				cut--;
			if (cut <= 1)
				cut = 26;
		}
		memcpy(r[n].name, p, (size_t)cut);
		r[n].name[cut] = 0;
		p += cut;
		n++;
	}
	pu_list(r, n ? n : 1, &sel, title, g->shown, "Circle: back");
}
#endif
