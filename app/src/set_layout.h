/* 0.98 test 1: the Settings page's list on the right: how many rows show, how tall each is, which one is first. Pure C
 * (host/netg_entry_test.c). The old page had ~108 px for the list; the new one gives it the whole right side. */
#ifndef PRISM_SET_LAYOUT_H
#define PRISM_SET_LAYOUT_H

typedef struct
{
	int small;	/* 1 = the small font, 0 = the body font */
	int pitch;	/* a row's slot height */
	int vis;	/* rows shown */
	int first;	/* the first row shown */
} set_lay;

/* rows rows in room px, fonts of th_small / th_body px; sel is in view, first = the row shown first before */
void set_layout(int rows, int room, int th_small, int th_body, int sel, int first, set_lay *o);
#endif
