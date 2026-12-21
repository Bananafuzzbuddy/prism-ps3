/* 0.97 test 9: Network games (ps3netsrv) for the PS2 list, on the console. Pure rules: netgames_core.h; protocol: nsrc.h.
 * Games come from the server's PS2ISO / DVD / CD folders, where = WHERE_NET, path = "net:<dir>/<name>" (nsrc_core.h): never a
 * GameOS path, so mount / copy / delete / stat on one fail harmlessly. They start under netemu only (the slim / non-BC path),
 * streamed through NE_CARRIER by the NE module (ne66ns / ne67ns: ns= nsfile= nsip=). */
#ifndef PRISM_NETGAMES_H
#define PRISM_NETGAMES_H
#include "netgames_core.h"
#include "games.h"

int ng_load(ng_cfg *c);					/* NG_FILE: 1 server set, 0 none / no file, -1 unusable */
int ng_scan(game_t *list, int *n, int max);		/* adds the server's games to the list; how many */
int ng_test(char *msg, int n);				/* the Settings row: games found, or why not; < 0 = not ready */
/* the module's keys for this start (nsrc_cfg_keys), after the checks and an OPEN_FILE of the game. 0, or < 0 with why */
int ng_keys(const game_t *g, char *keys, int n, char *why, int why_n);
#endif
