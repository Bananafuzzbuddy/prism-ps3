/* "PS2 game configs: your own address": the player types an https address of their own, and fetches the .CONFIG of one game, or
 * of all the listed ones after one question. PRISM_CONFIG_FETCH (needs PRISM_CONFIG_APPLY). Prism names no site. The site is shown before it is
 * asked; nothing is sent but the requests themselves. The site's certificate must be good (net.c), a redirect is not followed. What comes is kept in cfg_place.h CP_GOT and used
 * through cfg_place.c. The address is the one line of CS_FILE, which the player can delete. The log has the site's name and the
 * file asked for, never the address: it can hold a key of the player's. */
#ifndef PRISM_CFGSRC_H
#define PRISM_CFGSRC_H
#include "cfg_place.h"
#define CS_FILE	CP_USR "/config_source.txt"
#ifdef PRISM_CONFIG_FETCH
void configs_browse(void);			/* the Network row. Blocks; returns with the pad released */
int  configs_row_text(char *out, int n);	/* the site's name, or "Not set"; 1 = set */
#endif
#endif
