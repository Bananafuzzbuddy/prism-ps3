/* nsrc_core.c on the PC: requests byte by byte against the protocol table (nsrc_core.h, from netiso.h), entries, the list rule,
 * the "net:" tag, the module keys, the address choice. gcc -I.. nsrc_test.c ../nsrc_core.c */
#include <stdio.h>
#include <string.h>
#include "nsrc_core.h"

static int fails, runs;
#define T(c) do { runs++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static uint32_t ip(const char *s) { uint32_t v = 0; uint16_t p; return nsrc_parse_server(s, &v, &p) ? 0 : v; }

static void ent(uint8_t *p, int64_t size, int dir, const char *name)
{
	int i;

	memset(p, 0, NSRC_DIRENT);
	for (i = 0; i < 8; i++)
		p[i] = (uint8_t)((uint64_t)size >> (56 - 8 * i));
	p[16] = (uint8_t)dir;
	memcpy(p + 17, name, strlen(name));
}

int main(void)
{
	uint8_t q[600], e[NSRC_DIRENT];
	char s[600], big[400];
	uint32_t v;
	uint16_t port;
	nsrc_ent_t x;

	/* servers */
	T(!nsrc_parse_server("192.168.1.76", &v, &port) && v == 0xC0A8014C && port == 38008);
	T(!nsrc_parse_server("10.0.0.5:38009", &v, &port) && v == 0x0A000005 && port == 38009);
	T(nsrc_parse_server("192.168.1.76:", &v, &port));
	T(nsrc_parse_server("192.168.1.76:0", &v, &port));
	T(nsrc_parse_server("192.168.1.76:65536", &v, &port));
	T(nsrc_parse_server("192.168.1", &v, &port));
	T(nsrc_parse_server("192.168.1.256", &v, &port));
	T(nsrc_parse_server("192.168.1.1x", &v, &port));
	T(nsrc_parse_server("0.0.0.0", &v, &port));
	T(nsrc_parse_server("127.0.0.1", &v, &port));
	T(nsrc_parse_server("192.168.1.255", &v, &port));
	T(nsrc_parse_server("nas.local", &v, &port));
	T(nsrc_parse_server("", &v, &port));
	T(nsrc_parse_server("1.2.3.0004", &v, &port));
	nsrc_ip_str(0xC0A8014C, s, sizeof s);
	T(!strcmp(s, "192.168.1.76"));

	/* requests: exact bytes */
	T(nsrc_req_open_dir(q, sizeof q, "/PS2ISO") == 23);
	T(q[0] == 0x12 && q[1] == 0x2A && q[2] == 0 && q[3] == 7 && !memcmp(q + 4, "\0\0\0\0\0\0\0\0\0\0\0\0", 12) && !memcmp(q + 16, "/PS2ISO", 7));
	T(nsrc_req_open_file(q, sizeof q, "/CD/a b.iso") == 27 && q[0] == 0x12 && q[1] == 0x24 && q[3] == 11);
	T(nsrc_req_open_file(q, 20, "/CD/a b.iso") == -1);
	T(nsrc_req_open_file(q, sizeof q, "CD/a.iso") == -1);
	T(nsrc_req_open_file(q, sizeof q, "/") == -1);
	T(nsrc_req_open_file(q, sizeof q, "/a\nb") == -1);
	memset(big, 'a', 300); big[0] = '/'; big[256] = 0;
	T(nsrc_req_open_file(q, sizeof q, big) == -1);	/* 256 chars */
	big[255] = 0;
	T(nsrc_req_open_file(q, sizeof q, big) == 271);	/* 255 chars: the module's limit */
	T(nsrc_req_read_dir(q, sizeof q) == 16 && q[0] == 0x12 && q[1] == 0x32 && !q[2] && !q[15]);
	T(nsrc_req_read_file(q, sizeof q, 0x123456789AULL, 0x8000) == 16);
	T(q[0] == 0x12 && q[1] == 0x27 && q[2] == 0 && q[3] == 0 && q[4] == 0 && q[5] == 0 && q[6] == 0x80 && q[7] == 0);
	T(q[8] == 0 && q[9] == 0 && q[10] == 0 && q[11] == 0x12 && q[12] == 0x34 && q[13] == 0x56 && q[14] == 0x78 && q[15] == 0x9A);
	T(nsrc_req_read_file(q, sizeof q, 0, 0) == -1);
	T(nsrc_req_read_file(q, sizeof q, 0, NSRC_READ_MAX + 1) == -1);
	T(nsrc_req_read_file(q, sizeof q, 0, NSRC_READ_MAX) == 16);

	/* replies */
	q[0] = 0xFF; q[1] = 0xFF; q[2] = 0xFF; q[3] = 0xFE;
	T(nsrc_s32(q) == -2);
	memset(q, 0xFF, 8);
	T(nsrc_s64(q) == -1);
	memcpy(q, "\0\0\0\x01\0\0\0\0", 8);
	T(nsrc_s64(q) == 0x100000000LL);

	/* entries and the list rule */
	ent(e, 3146505, 0, "Game (USA).iso");
	T(!nsrc_ent(e, &x) && x.size == 3146505 && !x.is_dir && !strcmp(x.name, "Game (USA).iso") && !x.name_long);
	T(nsrc_list_ok(&x, "PS2ISO") && nsrc_list_ok(&x, "CD") && !nsrc_list_ok(&x, "PS3ISO"));
	ent(e, 5, 0, "x.BIN"); nsrc_ent(e, &x); T(nsrc_list_ok(&x, "DVD"));
	ent(e, 5, 0, "x.cue"); nsrc_ent(e, &x); T(!nsrc_list_ok(&x, "DVD"));
	ent(e, 5, 0, "x.iso.part"); nsrc_ent(e, &x); T(!nsrc_list_ok(&x, "DVD"));
	ent(e, 5, 0, ".hidden.iso"); nsrc_ent(e, &x); T(!nsrc_list_ok(&x, "DVD"));
	ent(e, 0, 0, "empty.iso"); nsrc_ent(e, &x); T(!nsrc_list_ok(&x, "DVD"));
	ent(e, 5, 1, "folder.iso"); nsrc_ent(e, &x); T(!nsrc_list_ok(&x, "DVD"));
	ent(e, 5, 0, ".iso"); nsrc_ent(e, &x); T(!nsrc_list_ok(&x, "DVD"));
	ent(e, 5, 0, "a\nb.iso"); nsrc_ent(e, &x); T(!nsrc_list_ok(&x, "DVD"));
	memset(big, 'n', 400); memcpy(big + 246, ".iso", 5);	/* 250 chars: "/PS2ISO/" + 250 = 258 > 255 */
	ent(e, 5, 0, big); nsrc_ent(e, &x); T(!x.name_long && !nsrc_list_ok(&x, "PS2ISO") && nsrc_list_ok(&x, "CD"));
	memcpy(big + 242, ".iso", 5);	/* 246: "/CD/" + 246 = 250 fits; "/PS2ISO/" + 246 = 254 fits */
	ent(e, 5, 0, big); nsrc_ent(e, &x); T(nsrc_list_ok(&x, "CD") && nsrc_list_ok(&x, "PS2ISO"));
	memset(big, 'n', 400); memcpy(big + 300, ".iso", 5);
	ent(e, 5, 0, big); T(!nsrc_ent(e, &x) && x.name_long && !nsrc_list_ok(&x, "CD"));
	memset(e, 'z', sizeof e);
	T(nsrc_ent(e, &x) == -1);	/* no NUL in the name */

	/* tags */
	T(!nsrc_tag(s, sizeof s, "PS2ISO", "Game (USA).iso") && !strcmp(s, "net:PS2ISO/Game (USA).iso"));
	T(nsrc_is_net(s) && !nsrc_rel(s, big, sizeof big) && !strcmp(big, "/PS2ISO/Game (USA).iso"));
	T(!nsrc_is_net("/dev_usb000/PS2ISO/x.iso") && !nsrc_is_net("net:PS3ISO/x.iso") && !nsrc_is_net("net:PS2ISO/") && !nsrc_is_net("net:PS2ISO"));
	T(!nsrc_is_net("net:PS2ISO/a/b.iso") && !nsrc_is_net("net:/x.iso"));
	T(nsrc_tag(s, 10, "PS2ISO", "Game.iso") == -1 && s[0] == 0);
	T(nsrc_tag(s, sizeof s, "PS3ISO", "Game.iso") == -1);

	/* module keys: exactly what ne_ns.c parses */
	T(nsrc_cfg_keys(s, sizeof s, ip("192.168.1.76"), 38008, "/PS2ISO/x.iso", ip("192.168.1.17")) > 0);
	T(!strcmp(s, "ns=192.168.1.76:38008\nnsfile=/PS2ISO/x.iso\nnsip=192.168.1.17\n"));
	T(nsrc_cfg_keys(s, sizeof s, ip("192.168.1.76"), 38008, "/PS2ISO/x.iso", ip("192.168.1.76")) == -1 && !s[0]);
	T(nsrc_cfg_keys(s, sizeof s, ip("192.168.1.76"), 38008, "PS2ISO/x.iso", ip("192.168.1.17")) == -1);
	T(nsrc_cfg_keys(s, sizeof s, 0, 38008, "/PS2ISO/x.iso", ip("192.168.1.17")) == -1);
	T(nsrc_cfg_keys(s, sizeof s, ip("192.168.1.76"), 38008, "/PS2ISO/x.iso", 0) == -1);
	T(nsrc_cfg_keys(s, 30, ip("192.168.1.76"), 38008, "/PS2ISO/x.iso", ip("192.168.1.17")) == -1 && !s[0]);

	/* the module's address */
	/* 2026-12-19: no Auto; never the console's own IP (the -612 bug) */
	T(nsrc_pick_nsip(0, ip("192.168.1.17"), ip("192.168.1.76")) == 0);
	T(nsrc_pick_nsip(0, 0, ip("192.168.1.76")) == 0);
	T(nsrc_pick_nsip(ip("192.168.1.17"), ip("192.168.1.17"), ip("192.168.1.76")) == 0);
	T(nsrc_pick_nsip(ip("192.168.1.242"), ip("192.168.1.17"), ip("192.168.1.76")) == ip("192.168.1.242"));
	T(nsrc_pick_nsip(ip("192.168.1.242"), 0, ip("192.168.1.76")) == ip("192.168.1.242"));
	T(nsrc_pick_nsip(ip("192.168.1.76"), ip("192.168.1.17"), ip("192.168.1.76")) == 0);

	printf("%d checks, %d failed\n", runs, fails);
	return fails != 0;
}
