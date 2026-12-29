/* 0.98 test 1: typing the network games addresses on the Settings page (settings.c). Pure C, no console calls
 * (host/netg_entry_test.c): turning three values (server, port, streaming address) into netgames.txt, the rules before it
 * is written, and writing it with a backup and a read-back. The two-line format and its reader are netgames_core.h. */
#ifndef PRISM_NETG_ENTRY_H
#define PRISM_NETG_ENTRY_H
#include <stdint.h>
#include <stddef.h>

#define NGE_PORT	38008	/* ps3netsrv's own; left out of the file when it is the one chosen */
enum { NGE_E_PORT = 100, NGE_E_LEN, NGE_E_TEXT };	/* after netgames_core.h's NG_E_* */

/* "a.b.c.d[:port]" -> ip ("a.b.c.d") and port (38008 when none). 1 = ok, 0 = not an address */
int nge_split(const char *server, char *ip, int ipn, unsigned *port);
/* "192.168.001.050" -> "192.168.1.50" (out >= 16 bytes). 1 = ok, 0 = not an IPv4 address */
int nge_norm_ip(const char *in, char *out);
/* the digit editor: 12 digits <-> "a.b.c.d"; 5 digits <-> a port. from_* return 1 ok, 0 = a number out of range */
void nge_ip_digits(const char *ip, char dg[12]);
int  nge_digits_ip(const char dg[12], char *out);
void nge_port_digits(unsigned port, char dg[5]);
int  nge_digits_port(const char dg[5], unsigned *port);
/* the text of netgames.txt for server ip + port and the streaming address. own_ip = the console's address (host order, 0 = not
 * known). 0 = ok, else NG_E_* (netgames_core.h) or NGE_E_* */
int nge_build(const char *srv_ip, unsigned port, const char *nsip, uint32_t own_ip, char *out, size_t n);
const char *nge_err(int e);	/* ng_err's words, and ours */
/* writes text to path: a copy of any file already there goes to path.bak first; after the write the file is read back and
 * compared, and on a mismatch the old file is put back (or the new one removed if there was none). 0 = saved, < 0 = not
 * (msg says what is as it was). nge_fault: a test hook, 1 = the read-back is damaged */
int nge_write(const char *path, const char *text, char *msg, int n);
extern int nge_fault;
#endif
