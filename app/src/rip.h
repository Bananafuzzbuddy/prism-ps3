#ifndef PRISM_APP_RIP_H
#define PRISM_APP_RIP_H
#include "games.h"
/* Copy the PS3 game disc in the drive to <a device the player picks>/GAMES/<TITLE_ID>. */
int rip_disc(unsigned (*pad)(void), char *msg, int msg_n);
/* v0.15: copy a PS1 / PS3 game from its storage device to another one the player picks. */
int copy_game(unsigned (*pad)(void), int plat, const game_t *g, char *msg, int msg_n);
/* v0.67: the same for several games (the ones marked in a list), the device chosen once for all of them;
 * msg says how many were copied and the first one that was not, with why */
int copy_games(unsigned (*pad)(void), int plat, const game_t *list, int n, char *msg, int msg_n);
/* v0.30: a PSP game on the SD card runs from a copy on the hard disk; 0 = path holds the copy's
 * path (made now, or kept from before), else msg says why not (-9 = the player stopped it) */
int psp_card_copy(unsigned (*pad)(void), const game_t *g, char *path, int path_n, char *msg, int msg_n);
/* 0.97 test 9b: Play from disc: the PS2 disc to /dev_hdd0/PS2ISO (no question; not again if it is there). 0 = path
 * holds the image; else msg says why not */
int rip_play_disc(unsigned (*pad)(void), char *path, int path_n, char *msg, int msg_n);
/* 0.98 (Bananafuzzbuddy 12-21: MGS3 disc 2 was copied again although MGS3D2.ISO was there, X pressed before the disc entry had its
 * ID): once the copy has read the disc's own title ID, it asks this first. 0 = a copy of that disc is in the list and path
 * names it (nothing is copied); set by the caller of rip_play_disc, NULL = not asked */
extern int (*rip_have_id)(const char *id, char *path, int path_n);
#endif
