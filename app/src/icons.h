#ifndef PRISM_APP_ICONS_H
#define PRISM_APP_ICONS_H

enum { ICON_PS1, ICON_PS2, ICON_PS3, ICON_GEAR, ICON_PSP };

/* the HOME tiles' pictures; t = seconds (animation), chosen = the tile under the cursor */
void console_icon(int which, float cx, float cy, float s, int al, float t, int chosen);
#ifdef PRISM_HOME_BAR
/* 0.99 (Bananafuzzbuddy 12-25): the HOME screen's small icons in the top bar: network, controllers, memory cards, settings */
enum { BAR_NET, BAR_PAD, BAR_CARD, BAR_GEAR, BAR_N };
void bar_icon(int which, float cx, float cy, float s, int al, int chosen);
#endif
#endif
