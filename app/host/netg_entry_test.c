/* 0.98 test 1: src/netg_entry.c (the addresses typed on the Settings page -> netgames.txt) and src/set_layout.c (the page's list).
 * bash host/netg_entry_test.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "netg_entry.h"
#include "netgames_core.h"
#include "set_layout.h"

static int fails, checks;
#define CHECK(c, m) do { checks++; if (!(c)) { printf("FAIL %s (line %d)\n", m, __LINE__); fails++; } } while (0)
#define IP(a, b, c, d) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))

static void put(const char *p, const char *t) { FILE *f = fopen(p, "wb"); fputs(t, f); fclose(f); }
static int get(const char *p, char *b, int n) { FILE *f = fopen(p, "rb"); int k; if (!f) return -1; k = (int)fread(b, 1, (size_t)n - 1, f); b[k] = 0; fclose(f); return k; }

int main(void)
{
	char t[200], ip[16], dg[12], pd[5], msg[300], b[300], path[300], bak[310];
	unsigned port;
	ng_cfg c;
	const uint32_t own = IP(192, 168, 1, 17);
	set_lay L;
	int r, rows, room, sel, first;

	/* building the file */
	CHECK(nge_build("192.168.1.76", 38008, "192.168.1.242", own, t, sizeof t) == 0 && !strcmp(t, "server=192.168.1.76\nnsip=192.168.1.242\n"), "default port left out");
	CHECK(nge_build("192.168.1.76", 38009, "192.168.1.242", own, t, sizeof t) == 0 && !strcmp(t, "server=192.168.1.76:38009\nnsip=192.168.1.242\n"), "another port written");
	CHECK(ng_parse(t, &c) == 1 && !strcmp(c.server, "192.168.1.76:38009") && !strcmp(c.nsip, "192.168.1.242"), "ng_parse reads it");
	CHECK(nge_build("192.168.001.076", 38008, "192.168.001.242", own, t, sizeof t) == 0 && !strcmp(t, "server=192.168.1.76\nnsip=192.168.1.242\n"), "digit-editor zeros are dropped");
	CHECK(nge_build("192.168.1.76", 1, "192.168.1.242", 0, t, sizeof t) == 0 && strstr(t, ":1\n"), "port 1, own address not known");
	CHECK(nge_build("192.168.1.76", 65535, "192.168.1.242", own, t, sizeof t) == 0 && strstr(t, ":65535\n"), "port 65535");
	CHECK(nge_build("192.168.1.76", 0, "192.168.1.242", own, t, sizeof t) == NGE_E_PORT && !t[0], "port 0 refused");
	CHECK(nge_build("192.168.1.76", 65536, "192.168.1.242", own, t, sizeof t) == NGE_E_PORT, "port 65536 refused");
	CHECK(nge_build("192.168.1.76", 38008, "192.168.1.17", own, t, sizeof t) == NG_E_OWNIP && !t[0], "streaming address = the console's own: refused");
	CHECK(nge_build("192.168.1.76", 38008, "192.168.001.017", own, t, sizeof t) == NG_E_OWNIP, "... also written with zeros");
	CHECK(nge_build("192.168.1.76", 38008, "192.168.1.76", own, t, sizeof t) == NG_E_SRVIP, "streaming address = the server: refused");
	CHECK(nge_build("192.168.1.76", 38008, "192.168.1.242", IP(192, 168, 1, 242), t, sizeof t) == NG_E_OWNIP, "own = 242: refused");
	CHECK(nge_build("192.168.1.256", 38008, "192.168.1.242", own, t, sizeof t) == NG_E_SERVER, "server 256 refused");
	CHECK(nge_build("nas.local", 38008, "192.168.1.242", own, t, sizeof t) == NG_E_SERVER, "a name refused");
	CHECK(nge_build("", 38008, "192.168.1.242", own, t, sizeof t) == NG_E_SERVER, "no server refused");
	CHECK(nge_build("192.168.1.76", 38008, "192.168.1.300", own, t, sizeof t) == NG_E_BADIP, "streaming 300 refused");
	CHECK(nge_build("192.168.1.76", 38008, "", own, t, sizeof t) == NG_E_NOIP, "no streaming address refused");
	CHECK(nge_build("192.168.1.76", 38008, "0.0.0.0", own, t, sizeof t) == NG_E_BADIP, "0.0.0.0 refused");
	CHECK(nge_build("192.168.1.76", 38008, "192.168.1.0", own, t, sizeof t) == NG_E_BADIP, "x.x.x.0 streaming address refused");
	CHECK(nge_build("192.168.1.76", 38008, "192.168.1.255", own, t, sizeof t) == NG_E_BADIP, "x.x.x.255 streaming address refused");
	CHECK(nge_build("192.168.1.0", 38008, "192.168.1.242", own, t, sizeof t) == NG_E_SERVER, "x.x.x.0 server refused");
	CHECK(nge_build("192.168.1.76", 38008, "192.168.1.242", own, t, 20) == NGE_E_LEN, "a buffer too small is an error, not a cut file");
	CHECK(nge_build("192.168.1.76", 38008, "192.168.1.242", own, t, 39) == NGE_E_LEN && nge_build("192.168.1.76", 38008, "192.168.1.242", own, t, 40) == 0, "a buffer exactly one byte short is an error, the exact fit builds");
	CHECK(nge_build("192.168.1.255", 38008, "192.168.1.242", own, t, sizeof t) == NG_E_SERVER, "x.x.x.255 server refused");
	CHECK(!strcmp(nge_err(NG_E_OWNIP), ng_err(NG_E_OWNIP)) && strstr(nge_err(NG_E_OWNIP), "DNAS -612"), "own-address words are ng_err's");
	CHECK(strstr(nge_err(NGE_E_PORT), "65535") != NULL, "port words");

	/* splitting what is in the file */
	CHECK(nge_split("192.168.1.76", ip, sizeof ip, &port) == 1 && !strcmp(ip, "192.168.1.76") && port == 38008, "split: no port");
	CHECK(nge_split("192.168.1.76:38009", ip, sizeof ip, &port) == 1 && port == 38009, "split: a port");
	CHECK(nge_split("192.168.1.76:", ip, sizeof ip, &port) == 0 && nge_split("192.168.1.76:0", ip, sizeof ip, &port) == 0 && nge_split("192.168.1.76:70000", ip, sizeof ip, &port) == 0, "split: bad ports");
	CHECK(nge_split("192.168.1.76:65535", ip, sizeof ip, &port) == 1 && port == 65535 && nge_split("192.168.1.76:65536", ip, sizeof ip, &port) == 0, "split: port 65535 ok, 65536 refused");
	CHECK(nge_split("1.1.1.1:0000000000000000000000000000001", ip, sizeof ip, &port) == 1 && port == 1 && nge_split("1.1.1.1:00000000000000000000000000000001", ip, sizeof ip, &port) == 0, "split: 39 characters ok, 40 refused");
	CHECK(nge_split("192.168.1.76:12x", ip, sizeof ip, &port) == 0 && nge_split("nas", ip, sizeof ip, &port) == 0, "split: junk");
	CHECK(nge_split("192.168.001.076:38009", ip, sizeof ip, &port) == 1 && !strcmp(ip, "192.168.1.76"), "split: zeros dropped");

	/* the digit editor */
	nge_ip_digits("192.168.1.76", dg);
	CHECK(!memcmp(dg, "192168001076", 12), "ip -> 12 digits");
	CHECK(nge_digits_ip(dg, ip) && !strcmp(ip, "192.168.1.76"), "12 digits -> ip");
	memcpy(dg, "192168001256", 12);
	CHECK(!nge_digits_ip(dg, ip), "an octet over 255 refused");
	nge_ip_digits("", dg);
	CHECK(!memcmp(dg, "000000000000", 12), "unset -> zeros");
	nge_port_digits(38008, pd);
	CHECK(!memcmp(pd, "38008", 5) && nge_digits_port(pd, &port) && port == 38008, "port digits round trip");
	nge_port_digits(80, pd);
	CHECK(!memcmp(pd, "00080", 5) && nge_digits_port(pd, &port) && port == 80, "port 80");
	CHECK(!nge_digits_port("00000", &port) && !nge_digits_port("65536", &port) && nge_digits_port("65535", &port), "port range");

	/* writing: backup, read-back, restore */
	snprintf(path, sizeof path, "/tmp/nge_test_%d.txt", (int)getpid());
	snprintf(bak, sizeof bak, "%s.bak", path);
	remove(path);
	remove(bak);
	r = nge_write(path, "server=1.2.3.4\nnsip=1.2.3.5\n", msg, sizeof msg);
	CHECK(r == 0 && get(path, b, sizeof b) > 0 && !strcmp(b, "server=1.2.3.4\nnsip=1.2.3.5\n"), "first write, no file before");
	CHECK(get(bak, b, sizeof b) < 0, "no backup when there was nothing");
	r = nge_write(path, "server=9.9.9.9\nnsip=9.9.9.8\n", msg, sizeof msg);
	CHECK(r == 0 && get(path, b, sizeof b) > 0 && !strcmp(b, "server=9.9.9.9\nnsip=9.9.9.8\n"), "second write");
	CHECK(get(bak, b, sizeof b) > 0 && !strcmp(b, "server=1.2.3.4\nnsip=1.2.3.5\n") && strstr(msg, ".bak"), "the old file is kept as .bak");
	nge_fault = 1;
	r = nge_write(path, "server=5.5.5.5\nnsip=5.5.5.6\n", msg, sizeof msg);
	nge_fault = 0;
	CHECK(r < 0 && get(path, b, sizeof b) > 0 && !strcmp(b, "server=9.9.9.9\nnsip=9.9.9.8\n") && strstr(msg, "back"), "a damaged read-back puts the old file back");
	CHECK(get(bak, b, sizeof b) > 0 && !strcmp(b, "server=9.9.9.9\nnsip=9.9.9.8\n"), "and the backup holds it");
	remove(path);
	nge_fault = 1;
	r = nge_write(path, "server=5.5.5.5\nnsip=5.5.5.6\n", msg, sizeof msg);
	nge_fault = 0;
	CHECK(r < 0 && get(path, b, sizeof b) < 0, "a damaged read-back with no old file: the new one is removed");
	{
		char big[2600];

		memset(big, 'a', sizeof big - 1);
		big[sizeof big - 1] = 0;
		put(path, big);
		r = nge_write(path, "server=5.5.5.5\n", msg, sizeof msg);
		CHECK(r < 0 && get(path, b, 10) == 9 && b[0] == 'a', "a file larger than expected is left alone");
	}
	CHECK(nge_write("/nonexistent_dir_xyz/netgames.txt", "server=1.1.1.1\n", msg, sizeof msg) < 0 && strstr(msg, "Nothing was kept"), "an unwritable path is an error, nothing left");
	remove(path);
	remove(bak);

	/* planted mistakes: the checks above must fail on a wrong answer (the test itself is alive) */
	CHECK(nge_build("192.168.1.76", 38008, "192.168.1.17", own, t, sizeof t) != 0, "planted: own address must not build");
	CHECK(nge_build("192.168.1.76", 38008, "192.168.1.76", own, t, sizeof t) != 0, "planted: same address must not build");
	CHECK(strcmp(t, "server=192.168.1.76\nnsip=192.168.1.76\n") != 0, "planted: refused text is empty");

	/* the page's list */
	set_layout(18, 294, 17, 21, 0, 0, &L);
	CHECK(L.small == 1 && L.vis >= 13 && L.vis <= 18 && L.pitch >= 21 && L.first == 0, "18 rows: small font, at least 13 in view");
	set_layout(19, 294, 17, 21, 18, 0, &L);
	CHECK(L.first == 19 - L.vis && L.first + L.vis == 19, "the last row selected: the list is scrolled to the end");
	set_layout(5, 294, 17, 21, 2, 0, &L);
	CHECK(L.small == 0 && L.vis == 5 && L.first == 0 && L.pitch <= 21 + 12, "5 rows all fit, body font");
	set_layout(10, 294, 17, 21, 0, 0, &L);
	CHECK(L.small == 1 && L.vis == 10 && L.pitch == 29, "10 rows: the room is shared by exactly 10 slots");
	set_layout(7, 294, 17, 21, 0, 0, &L);
	CHECK(L.small == 1, "7 rows: small font");
	set_layout(6, 294, 17, 21, 0, 0, &L);
	CHECK(L.small == 0 && L.vis == 6, "6 rows: body font");
	for (rows = 1; rows <= 30; rows++)
		for (room = 20; room <= 300; room += 7)
			for (sel = 0; sel < rows; sel++)
				for (first = 0; first < rows; first += 3)
				{
					set_layout(rows, room, 17, 21, sel, first, &L);
					if (!(L.vis >= 1 && L.vis <= rows && sel >= L.first && sel < L.first + L.vis && L.first >= 0 && L.first + L.vis <= rows
						&& (L.vis == 1 || L.pitch >= (L.small ? 17 : 21) + 4 || room < 40)))
					{
						printf("FAIL layout rows %d room %d sel %d first %d -> vis %d first %d pitch %d\n", rows, room, sel, first, L.vis, L.first, L.pitch);
						fails++;
						rows = 31;
						break;
					}
				}
	checks++;
	printf("netg_entry: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
