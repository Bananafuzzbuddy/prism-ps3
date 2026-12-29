/* 0.98 test 1: see set_layout.h. The rules are the 12-03 ones (a slot is never shorter than the text + 4; the list scrolls with
 * the chosen row in view), only the room is bigger. */
#include "set_layout.h"

void set_layout(int rows, int room, int th_small, int th_body, int sel, int first, set_lay *o)
{
	int f_small = rows >= 7, th, pitch, vis;

	if (rows < 1)
		rows = 1;
	th = f_small ? th_small : th_body;
	pitch = room / rows;
	vis = rows;
	if (pitch < th + 4)
	{
		f_small = 1;
		th = th_small;
		vis = room / (th + 4);
		if (vis < 1)
			vis = 1;
		if (vis > rows)
			vis = rows;
		pitch = room / vis;
	}
	if (pitch > th + 12)
		pitch = th + 12;
	if (sel < 0)
		sel = 0;
	if (sel > rows - 1)
		sel = rows - 1;
	if (sel < first)
		first = sel;
	if (sel >= first + vis)
		first = sel - vis + 1;
	if (first > rows - vis)
		first = rows - vis;
	if (first < 0)
		first = 0;
	o->small = f_small;
	o->pitch = pitch;
	o->vis = vis;
	o->first = first;
}
