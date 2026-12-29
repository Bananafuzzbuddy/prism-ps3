/* A small keyboard in a box, for one line of text (an address). Its own pad loop, as patchui.h's. */
#ifndef PRISM_TYPEBOX_H
#define PRISM_TYPEBOX_H
#include <ppu-types.h>

#define TB_COLS	13
#define TB_ROWS	4
typedef struct { char s[256]; int cap, row, col, caps; } typebox_t;	/* cap: the most letters */

char tb_char(const typebox_t *t, int row, int col);
/* newly pressed PAD_* bits. 0 = go on, 1 = START (done), -1 = Circle (leave) */
int  tb_press(typebox_t *t, unsigned hit);
/* the presses of this look: the new ones, and an arrow or Square held on: again after 0.4 s, then 11 a second (main.c's lists). clock: ui_clock's */
#define TB_HZ	79800000ULL
typedef struct { unsigned key; u64 at; } tb_rep;	/* starts as 0 */
unsigned tb_held(tb_rep *h, unsigned now, unsigned was, u64 clock);
/* s: in and out, size bytes; before: fixed text shown in front. 1 = done, 0 = left as it was */
int  tb_run(char *s, int size, const char *title, const char *before);
/* how many letters of s (under 300) fit in room pixels, at least 1 */
int  tb_fit(int font, const char *s, int room);
#endif
