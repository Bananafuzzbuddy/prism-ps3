/* 0.97 test 3 (Bananafuzzbuddy 12-17, SOCOM II online on card part 2: "settings not set up"). A game reads its network
 * settings (the BWNETCNF save) from the card in slot 1; a new 32 MB card part has none. At start (Auto, the
 * default, decided 12-17), when the chosen part has no BWNETCNF, Prism copies one onto it from another card.
 * Design: lr/game_settings/DESIGN_per_game_settings.md "Network settings on the chosen card part".
 *  - vmc_copy (vmcw.c) only: keep() first (<bak>/<card>.orig once, .last every time); it refuses when the part
 *    already has BWNETCNF, so nothing is ever overwritten;
 *  - source, first match: the card the game used last, the XMB's card, part 1 of the same 32 MB card, then any
 *    other PS2 card; nothing on the source card is written;
 *  - a full part: not copied, and the start goes on.
 * Pure C (host/netcopy_test.c). */
#ifndef PRISM_NETCOPY_H
#define PRISM_NETCOPY_H
#include "vmc.h"

enum { NETCOPY_COPIED, NETCOPY_HAD, NETCOPY_NOSRC, NETCOPY_FULL, NETCOPY_FAILED };
#define NETCOPY_SRC_MAX	64

/* the BWNETCNF save on a PS2 card read whole: its index, else -1 */
int netcopy_has(const card_t *c);

/* the sources to try, in order, as card file names ("X.VM2"); at most max; returns how many.
 * part: the chosen part's file; last: the card the game used last ("" none, "-" the XMB's card); xmb1: the
 * XMB's slot 1 card ("" not known); all: every card file on the hard disk, in list order. The part itself, "",
 * PS1 cards (.VM1) and repeats (any case) are left out. */
int netcopy_order(const char *part, const char *last, const char *xmb1, const char *const *all, int nall, const char **out, int max);

/* the copy: dir/part gets BWNETCNF from the first of dir/src[] that has one. used = that source ("" none);
 * why = the reason when FULL or FAILED. Returns NETCOPY_*. */
int netcopy(const char *dir, const char *part, const char *const *src, int nsrc, char *used, int used_n, char *why, int why_n);

/* the log line: "netcopy: <src> -> <part>: copied | had one | no source | full | failed <why>" */
void netcopy_line(char *out, int n, const char *src, const char *part, int r, const char *why);

#endif
