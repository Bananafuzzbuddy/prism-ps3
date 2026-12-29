/* 0.99 (Bananafuzzbuddy 12-25): the NETWORK page's "PS2 online servers" (dnsfind_core.h says what the list is and what
 * "answers" means). One blocking call, like the game page's popups: it asks every server once when it opens, X on a
 * server asks that one again, X on a game opens the game's own Server popup (cardpick.h server_choose), Circle or
 * Triangle leaves. Returns with the pad released. Nothing is written by this screen itself; one line per answer goes
 * to /dev_hdd0/tmp/prism_dnsfind.log (the table's public server addresses, nothing of the console's). */
#ifndef PRISM_DNSFIND_H
#define PRISM_DNSFIND_H

void dns_search(void);

#ifdef SET_RENDER
/* the PC renderer's way in: the list filled, these answers given (st[k] / ms[k] for the k-th server line), one line
 * lit, drawn once over what is on the screen. Returns the number of lines */
int dns_search_test(const int *st, const int *ms, int n, int sel);
int dns_search_test_kind(int line);	/* that line's kind (dnsfind_core.h DF_L_*), -1 = no such line */
const char *dns_search_test_text(int line, int info);	/* that line's left (0) or right (1) words */
#endif

#endif
