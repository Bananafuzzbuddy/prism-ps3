/* 0.98 item 23: src/cardpop.c drawn on the PC with stand-ins that write down every text call. bash host/i2324_test.sh
 * Widths here: F_SMALL 6 px a character, any other font 9 px. */
#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "look.h"
#include "screens.h"
#include "cardpop.h"

unsigned frame;

typedef struct { int kind, f, x, y, w; unsigned t; col_t c; char s[200]; } call_t;	/* kind: 'T' text, 'M' marquee, 'C' centred */
static call_t calls[200];
static int n_calls;
static int checks, fails;

static void ok(const char *what, int good)
{
	checks++;
	if (!good)
		fails++, printf("FAIL %s\n", what);
}

static void note(int kind, int f, int x, int y, int w, unsigned t, col_t c, const char *s)
{
	if (n_calls < 200)
	{
		calls[n_calls].kind = kind; calls[n_calls].f = f; calls[n_calls].x = x; calls[n_calls].y = y; calls[n_calls].w = w;
		calls[n_calls].t = t; calls[n_calls].c = c;
		snprintf(calls[n_calls].s, sizeof calls[n_calls].s, "%s", s);
		n_calls++;
	}
}

void rect(float x0, float y0, float x1, float y1, col_t c) { (void)x0; (void)y0; (void)x1; (void)y1; (void)c; }
void frame_rect(float x0, float y0, float x1, float y1, float t, col_t c) { (void)x0; (void)y0; (void)x1; (void)y1; (void)t; (void)c; }
void quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, col_t c0, col_t c1, col_t c2, col_t c3)
{ (void)x0; (void)y0; (void)x1; (void)y1; (void)x2; (void)y2; (void)x3; (void)y3; (void)c0; (void)c1; (void)c2; (void)c3; }
void spectrum_bar(float x0, float x1, float y, float h, int stops, int alpha) { (void)x0; (void)x1; (void)y; (void)h; (void)stops; (void)alpha; }
int text_w(int f, const char *s, int track) { (void)track; return (int)strlen(s) * (f == F_SMALL ? 6 : 9); }
int text(int f, int x, int y, col_t c, const char *s) { note('T', f, x, y, 0, 0, c, s); return x + text_w(f, s, 0); }
void text_centre(int f, int cx, int y, int track, col_t c, const char *s) { (void)track; note('C', f, cx, y, 0, 0, c, s); }
void marquee(int f, int x, int y, int w, int track, col_t c, const char *s, unsigned t) { (void)track; note('M', f, x, y, w, t, c, s); }
void fit(char *out, unsigned n, int f, const char *s, int w)	/* ui.c's rule */
{
	unsigned len;

	strncpy(out, s, n - 1);
	out[n - 1] = 0;
	len = (unsigned)strlen(out);
	while (len > 4 && text_w(f, out, 0) > w)
	{
		len--;
		strcpy(out + len - 3, "...");
	}
}

/* the one call that drew this text (whole, or its beginning for a cut one), or NULL; *n = how many did */
static const call_t *drew(const char *begins, int *n)
{
	const call_t *hit = NULL;
	int i;

	*n = 0;
	for (i = 0; i < n_calls; i++)
		if (calls[i].kind != 'C' && !strncmp(calls[i].s, begins, strlen(begins)))
		{
			hit = &calls[i];
			(*n)++;
		}
	return hit;
}

#define W25	"1234567890123456789012345"	/* 150 px in F_SMALL: fits exactly */
#define W26	"12345678901234567890123456"	/* 156 px: one character too wide */
#define LONG_INFO	"Widescreen - Some Author With A Really Long Name"
#define LONG_NAME	"A patch whose own name is far too long for its column here"

static cardpop_row r[6];

static void draw(int sel, unsigned at)
{
	n_calls = 0;
	frame = at;
	cardpop_draw(r, 6, sel, 0, "From PCSX2's patch collection", "Applying patches in games comes in a later update", "Circle: back");
}

int main(void)
{
	const call_t *c, *m;
	int n, y1;

	snprintf(r[0].name, sizeof r[0].name, "Short");			snprintf(r[0].info, sizeof r[0].info, "8 MB card");
	snprintf(r[1].name, sizeof r[1].name, "Widescreen 16:9");	snprintf(r[1].info, sizeof r[1].info, LONG_INFO);
	snprintf(r[2].name, sizeof r[2].name, "Edge fits");		snprintf(r[2].info, sizeof r[2].info, W25);
	snprintf(r[3].name, sizeof r[3].name, "Edge too wide");		snprintf(r[3].info, sizeof r[3].info, W26);
	snprintf(r[4].name, sizeof r[4].name, LONG_NAME);		snprintf(r[4].info, sizeof r[4].info, LONG_INFO " 2");
	snprintf(r[5].name, sizeof r[5].name, "Twenty");		snprintf(r[5].info, sizeof r[5].info, "abcdefghijklmnopqrst");	/* 120 px small, 180 px in the body font */
	r[1].glow = 1;
	r[3].grey = 1;

	ok("P01 the columns: name 122 + 236, info 150 wide ending at 518, and the info starts right of the name", CARDPOP_NAME_X == 122 && CARDPOP_NAME_W == 236
		&& CARDPOP_INFO_R == 518 && CARDPOP_INFO_W == 150 && CARDPOP_INFO_R - CARDPOP_INFO_W >= CARDPOP_NAME_X + CARDPOP_NAME_W);
	ok("P02 the rule: chosen and too wide scrolls; fits, or not chosen, does not", cardpop_info_scrolls(1, 151, 150) == 1 && cardpop_info_scrolls(1, 150, 150) == 0
		&& cardpop_info_scrolls(0, 151, 150) == 0 && cardpop_info_scrolls(0, 9999, 150) == 0 && cardpop_info_scrolls(1, 0, 150) == 0);

	/* the chosen row's wide info scrolls, whole, in the info column */
	draw(1, 1000);
	c = drew("Widescreen 16:9", &n);
	y1 = c ? c->y : -1;
	m = drew(LONG_INFO, &n);
	ok("P03 chosen row, info too wide: drawn once, by the marquee, the WHOLE text (no \"...\")", m && n == 1 && m->kind == 'M' && !strcmp(m->s, LONG_INFO));
	ok("P04 in the small font, in the info column (x 368, 150 wide), 3 px under the name's line", m && m->f == F_SMALL && m->x == 368 && m->w == 150 && m->y == y1 + 3);
	ok("P05 in the row's own colour (this row glows)", m && m->c == GLOW);
	c = drew("8 MB card", &n);
	ok("P06 a row that is not chosen, short info: plain text, right-aligned at 518", c && n == 1 && c->kind == 'T' && c->x == 518 - 54 && c->f == F_SMALL);
	c = drew("Widescreen - Some Aut", &n);
	ok("P07 a row that is not chosen, wide info (row 4): cut with \"...\", inside 150 px, right-aligned, no marquee", c && c->kind == 'T'
		&& strlen(c->s) >= 3 && !strcmp(c->s + strlen(c->s) - 3, "...") && text_w(F_SMALL, c->s, 0) <= 150 && c->x == 518 - text_w(F_SMALL, c->s, 0));
	/* the clock: the same for the name and the info, counted from when the row was chosen */
	draw(1, 1060);
	m = drew(LONG_INFO, &n);
	ok("P08 60 frames later the info's marquee is at t = 60", m && m->kind == 'M' && m->t == 60);
	draw(4, 2000);
	draw(4, 2075);
	c = drew(LONG_NAME, &n);
	m = drew(LONG_INFO " 2", &n);
	ok("P09 a long name and a long info on the chosen row both scroll, on one clock", c && m && c->kind == 'M' && m->kind == 'M' && c->t == 75 && m->t == 75
		&& c->f != F_SMALL && c->x == 122 && c->w == 236);
	draw(1, 2076);
	m = drew(LONG_INFO, &n);
	ok("P10 another row chosen: its clock starts at 0", m && m->kind == 'M' && m->t == 0);
	c = drew("Widescreen - Some Author With A Really Long Name 2", &n);
	ok("P10b and the row left behind is cut again, not scrolling", n == 0 && drew("Widescreen - Some Author With A Rea", &n) != NULL);
	/* the edges */
	draw(2, 3000);
	c = drew(W25, &n);
	ok("P11 chosen, info exactly as wide as the column: plain text, whole, no marquee", c && n == 1 && c->kind == 'T' && !strcmp(c->s, W25) && c->x == 518 - 150);
	draw(3, 3100);
	m = drew(W26, &n);
	ok("P12 chosen, one character too wide: the marquee, whole text", m && n == 1 && m->kind == 'M' && !strcmp(m->s, W26));
	ok("P13 a greyed row's info keeps its amber colour in the marquee", m && m->c == AMBER);
	draw(5, 3200);
	c = drew("abcdefghijklmnopqrst", &n);
	ok("P14 chosen, 20 characters (fits in the small font): not scrolled (measured in the font it is drawn in)", c && n == 1 && c->kind == 'T');
	ok("P14b and drawn in the ink colour, as a chosen row", c && c->c == INK);
	draw(0, 3300);
	c = drew("abcdefghijklmnopqrst", &n);
	ok("P15 the same row not chosen: dim", c && c->kind == 'T' && c->c == DIM);
	/* the title and the line under it are passed through whole (their own cut is fit() at 400 px) */
	{
		int i, t_ok = 0, s_ok = 0;

		for (i = 0; i < n_calls; i++)
			if (calls[i].kind == 'C')
			{
				t_ok |= !strcmp(calls[i].s, "From PCSX2's patch collection");
				s_ok |= !strcmp(calls[i].s, "Applying patches in games comes in a later update");
			}
		ok("P16 the title naming PCSX2 and the line under it are drawn whole (400 px is enough for both here)", t_ok && s_ok);
	}
	printf("cardpop: %d checks, %d FAILED\n", checks, fails);
	return fails ? 1 : 0;
}
