/* Network source (ps3netsrv, port 38008) for Prism's PS2 list: the pure part. No console calls: host/nsrc_test.c runs it on
 * the PC. Protocol (webMAN-MOD cobra/netiso.h, GPL-3 like Prism): big-endian; every request is a 16-byte command, a path
 * follows OPEN_DIR / OPEN_FILE. Proven against ps3netsrv.exe by lr/netsrv/netiso_client.py (12-17).
 *   OPEN_DIR  0x122A u16 op, u16 pathlen, 12 x 0, path      -> s32 result (0 = open)
 *   READ_DIR  0x1232 u16 op, 14 x 0                         -> s64 count, then count x 529-byte entries
 *                                                             (s64 size, u64 mtime, u8 is_dir, char name[512])
 *   OPEN_FILE 0x1224 u16 op, u16 pathlen, 12 x 0, path      -> s64 size (< 0 = failed), u64 mtime
 *   READ_FILE 0x1227 u16 op, u16 0, u32 n, u64 off          -> s32 count (< 0 = failed), then count bytes
 * Server habits (measured 12-17): "/" alone closes the connection (the root is "/."); a folder that does not exist closes it
 * too. So: one connection per job, and any error means reconnect. */
#ifndef PRISM_NSRC_CORE_H
#define PRISM_NSRC_CORE_H
#include <stdint.h>

#define NSRC_PORT	38008
#define NSRC_CMD	16
#define NSRC_DIRENT	529
#define NSRC_PATH_MAX	255		/* the module's nsfile= is a 256-byte field */
#define NSRC_READ_MAX	(64 * 1024)	/* one READ_FILE: what netiso_client.py's sum used (byte-exact on a full image) */

enum { NSRC_OPEN_FILE = 0x1224, NSRC_READ_FILE = 0x1227, NSRC_OPEN_DIR = 0x122A, NSRC_READ_DIR = 0x1232 };

/* The PS2 folders listed on the server, one level under its root: the USB list's three (usbps2_dirs) */
#define NSRC_NDIRS	3
extern const char *const nsrc_dirs[NSRC_NDIRS];	/* "PS2ISO", "DVD", "CD" */

/* "a.b.c.d" or "a.b.c.d:port" (port 1..65535; none = NSRC_PORT). 0 and *ip (host order) / *port, or -1. No names: the
 * console has no DNS for a LAN box, and a fixed IP is what Bananafuzzbuddy chose (12-17). 0.0.0.0, 255.x and 127.x are refused. */
int nsrc_parse_server(const char *s, uint32_t *ip, uint16_t *port);
void nsrc_ip_str(uint32_t ip, char *out, int n);	/* "a.b.c.d" */

/* Requests into out (at least NSRC_CMD + path length bytes). Their length, or -1 (path empty, over NSRC_PATH_MAX, has a
 * line break, or does not start with '/'). */
int nsrc_req_open_dir(uint8_t *out, int n, const char *path);
int nsrc_req_open_file(uint8_t *out, int n, const char *path);
int nsrc_req_read_dir(uint8_t *out, int n);
int nsrc_req_read_file(uint8_t *out, int n, uint64_t off, uint32_t len);

/* Big-endian fields of replies */
int64_t nsrc_s64(const uint8_t *p);
int32_t nsrc_s32(const uint8_t *p);

typedef struct
{
	char name[256];		/* cut at 255 (a longer name could not be passed to the module anyway: nsrc_list_ok refuses it) */
	int64_t size;
	int is_dir;
	int name_long;		/* 1 = the server's name did not fit name[] */
} nsrc_ent_t;
/* One 529-byte READ_DIR entry. 0, or -1 (no NUL in the 512-byte name: a broken entry) */
int nsrc_ent(const uint8_t *p, nsrc_ent_t *e);

/* 1 = list this entry as a PS2 game: a file, not hidden, not empty, ".iso" or ".bin" in any case (the USB rule, usbps2_name_ok),
 * and its server path "/<dir>/<name>" fits NSRC_PATH_MAX with no line break. */
int nsrc_list_ok(const nsrc_ent_t *e, const char *dir);

/* "/<dir>/<name>" into out: 0, or -1 (dir not one of nsrc_dirs, name has '/' or a line break, or it does not fit) */
int nsrc_make_path(char *out, int n, const char *dir, const char *name);

/* The game's entry in Prism's list: the path field holds "net:<dir>/<name>", so nothing that takes a GameOS path
 * (mount, copy, delete, stat) can mistake it for a file. 1 = such a path; nsrc_rel gives "/<dir>/<name>" (into out). */
int nsrc_is_net(const char *path);
int nsrc_rel(const char *path, char *out, int n);
int nsrc_tag(char *out, int n, const char *dir, const char *name);	/* "net:<dir>/<name>"; 0 or -1 */

/* The NE module's keys for a network start, appended to the USB-style cfg Prism already writes (ne_cfg_text with usb = 1):
 * "ns=<a.b.c.d>:<port>\nnsfile=<rel>\nnsip=<a.b.c.d>\n". The module turns net mode on only with all three, mode=iso, and nsip
 * != the server (ne66ns ne_ns_cfg_check). Length, or -1 (bad input or no room). */
int nsrc_cfg_keys(char *out, int n, uint32_t srv, uint16_t port, const char *rel, uint32_t nsip);

/* The module's own address for this start: the fixed address from the setting. 2026-12-19 (lr/netsrv/DNAS_612_NOTE.md): the
 * console's own IP is NOT free while a PS2 game runs with its network adapter on (the game gets the console's network settings, and
 * ne66ns consumes every IPv4 frame to nsip: the game's DNS replies vanish, DNAS -612). So there is no Auto any more.
 * Returns fixed, or 0 = none usable: no setting, or it equals the server or the console's own IP (own_ip, from netctl; 0 = unknown). */
uint32_t nsrc_pick_nsip(uint32_t fixed, uint32_t own_ip, uint32_t srv);
#endif
