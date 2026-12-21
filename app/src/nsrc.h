/* Network source (ps3netsrv) for Prism: the socket part. BSD sockets: the same file builds for the PS3 (PSL1GHT net/net.h,
 * as net.c and webman.c use) and for the PC (Linux, or Windows through Winsock for host/nsrc_live.c against ps3netsrv.exe).
 * One connection per job (a list, a disc ID, a download): the server drops the connection on any error (nsrc_core.h).
 * 12-18, measured on the PC: ps3netsrv 20161016 EXITS (for every client) when a request is sent on a connection after it refused
 * a folder. So a connection is DEAD after any error: every call on it then fails at once and sends nothing (nsrc_t.dead).
 * Also measured 12-18 (Python's client too, so it is the server): OPEN_FILE of a missing file while another file is open on the
 * same connection crashes ps3netsrv 20161016 (0xC0000005). So ONE OPEN_FILE per connection: a second is refused unsent. */
#ifndef PRISM_NSRC_H
#define PRISM_NSRC_H
#include <stdint.h>
#include "nsrc_core.h"

#define NSRC_TIMEOUT_MS	5000	/* connect, and each reply; a LAN box answers in < 50 ms */

typedef struct
{
	int s;		/* the socket; < 0 none */
	int dead;	/* 1 after any error: nothing more is sent on it */
	int opened;	/* 1 after an OPEN_FILE: another is refused (NSRC_E_ONEFILE) */
} nsrc_t;

int  nsrc_connect(nsrc_t *c, uint32_t ip, uint16_t port);	/* 0, or < 0 (NSRC_E_*; c is then dead) */
void nsrc_close(nsrc_t *c);

/* Every entry of dir that nsrc_list_ok takes, to cb (cb returns 0 to go on, else stop). The count given to cb, or < 0. A
 * folder the server does not have: NSRC_E_NODIR (the connection is then dead: reconnect). */
typedef int (*nsrc_cb)(void *ctx, const char *dir, const nsrc_ent_t *e);
int nsrc_list(nsrc_t *c, const char *dir, nsrc_cb cb, void *ctx);

/* Open a file (rel = "/<dir>/<name>"): its size, or < 0. Once per connection (see above): a second call returns NSRC_E_ONEFILE,
 * sends nothing and leaves the connection usable for reads of the first file. */
int64_t nsrc_open(nsrc_t *c, const char *rel);

/* Up to n bytes at off of the open file, in READ_FILE calls of at most NSRC_READ_MAX. The bytes read (fewer only at the end
 * of the file), or < 0. */
int64_t nsrc_read(nsrc_t *c, uint64_t off, void *buf, uint64_t n);

enum { NSRC_E_SOCK = -1, NSRC_E_CONNECT = -2, NSRC_E_SEND = -3, NSRC_E_RECV = -4, NSRC_E_ARG = -5, NSRC_E_NODIR = -6,
       NSRC_E_OPEN = -7, NSRC_E_READ = -8, NSRC_E_BADDIR = -9, NSRC_E_DEAD = -10, NSRC_E_ONEFILE = -11 };
const char *nsrc_err(int e);	/* words for the screen and the log */
#endif
