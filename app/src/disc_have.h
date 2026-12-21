#ifndef DISC_HAVE_H
#define DISC_HAVE_H
/* 0.97 test 12 (Bananafuzzbuddy 12-19: "why do I need to copy it, I already have it on the hdd"): Play on a PS2 disc on a non-BC
 * console first looks for a copy of the same game already in the PS2 list, matched by the disc's serial, whatever the
 * file is called (MGS3D2.ISO for SLUS-21359...). Pure: host/disc_have_test.c. */

/* 1 when both serials are the same game: letters and digits only, any case ("SLUS_213.59" = "slus-21359"); 0 when
 * either is empty or has no letters/digits */
int dh_same_id(const char *a, const char *b);

/* how good a place is to play from (lower = better), -1 = never: the hard disk 0, a USB drive 1, a ps3netsrv server 2;
 * the disc itself, a shortcut, OPL, a card and anything else -1. where/kind as in games.h */
int dh_rank(int where, int kind);

#endif
