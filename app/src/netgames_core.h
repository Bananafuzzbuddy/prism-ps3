/* 0.97 test 9: "Network games" (ps3netsrv) for the PS2 list: the setting and the start's checks. Pure C, no console
 * calls (host/netgames_test.c). Design: lr/netsrv/app_ns/DESIGN.md; the module side is ne66ns / ne67ns.
 * The setting is a small text file (until the Settings page can type addresses):
 *     server=192.168.1.50          (or 192.168.1.50:38008)
 *     nsip=192.168.1.242           the streaming module's own address: a FREE one, never the PS3's own
 * Rules (lr/netsrv/DNAS_612_NOTE.md, 12-19): nsip must not be the console's IP (an online game's DNS replies would be eaten:
 * DNAS -612) nor the server's; streaming needs the wired port (ne66ns streams over gelic: on Wi-Fi the carrier plays). */
#ifndef PRISM_NETGAMES_CORE_H
#define PRISM_NETGAMES_CORE_H
#include <stdint.h>

#define NG_FILE	"/dev_hdd0/game/PRSM00001/USRDIR/netgames.txt"

typedef struct
{
	char server[40];	/* as written: "a.b.c.d" or "a.b.c.d:port" */
	char nsip[20];
} ng_cfg;

/* the file's text -> c. 1 = a server is set, 0 = none (no line, or empty), -1 = a line Prism cannot use (c left as read so far) */
int ng_parse(const char *text, ng_cfg *c);

enum { NG_OK, NG_E_NOSERVER, NG_E_SERVER, NG_E_OFFLINE, NG_E_WIFI, NG_E_NOIP, NG_E_BADIP, NG_E_OWNIP, NG_E_SRVIP, NG_E_SUBNET };

/* before a start: own_ip = the console's address (host order, 0 = not on a network), mask its netmask (0 = not known:
 * 255.255.255.0), dev = netctl's device (0 wired, 1 wireless,
 * -1 unknown). NG_OK fills srv / port / nsip. */
int ng_start_check(const ng_cfg *c, uint32_t own_ip, uint32_t mask, int dev, uint32_t *srv, uint16_t *port, uint32_t *nsip);
const char *ng_err(int e);	/* the words for the screen */
#endif
