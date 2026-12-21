/* The network start's cfg: nsrc_cfg_keys (nsrc_core.c) through the proposed ne_cfg.c. The expected text is what ne66ns's gate
 * feeds the module for net mode (tools/ne_tests_ns.py NS_CFG: mode=iso, ns=, nsfile=, nsip=, no iso=), plus Prism's usual lines. */
#include <stdio.h>
#include <string.h>
#include "ne_cfg.h"
#include "nsrc_core.h"

static int checks, fails;
#define T(c) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main(void)
{
	char keys[400], out[NE_CFG_MAX + 1], big[300];
	uint32_t srv, me;
	uint16_t port;
	ne_launch_t l;

	nsrc_parse_server("192.168.1.76", &srv, &port);
	nsrc_parse_server("192.168.1.17", &me, &port);
	port = 38008;
	T(nsrc_cfg_keys(keys, sizeof keys, srv, port, "/PS2ISO/SOCOM II.iso", me) > 0);
	l = (ne_launch_t){ 0, NULL, NE_CARRIER, "SCUS_972.75", 1, keys };
	T(ne_cfg_text(out, sizeof out, &l) > 0);
	T(!strcmp(out, "mode=iso\ncarrier=/dev_hdd0/PS2ISO/Prism Launcher.iso\ntest=0\nid=SCUS_972.75\n"
		"ns=192.168.1.76:38008\nnsfile=/PS2ISO/SOCOM II.iso\nnsip=192.168.1.17\nsmap=1\ndma=1\nwifi=auto\n"));
	T(!strstr(out, "iso=/") && !strstr(out, "wait="));
	l.online = 0;
	l.serial = NULL;
	T(ne_cfg_text(out, sizeof out, &l) > 0);
	T(!strcmp(out, "mode=iso\ncarrier=/dev_hdd0/PS2ISO/Prism Launcher.iso\ntest=0\n"
		"ns=192.168.1.76:38008\nnsfile=/PS2ISO/SOCOM II.iso\nnsip=192.168.1.17\n"));
	/* refused */
	l.usb = 1;
	l.dev_path = "/PS2ISO/x.iso";
	T(ne_cfg_text(out, sizeof out, &l) == -3);
	l.usb = 0;
	l.dev_path = NULL;
	l.ns_keys = "ns=1.2.3.4\nnsip=1.2.3.5\n";
	T(ne_cfg_text(out, sizeof out, &l) == -3);
	l.ns_keys = "ns=1.2.3.4\nnsfile=/a.iso\nnsip=1.2.3.5";
	T(ne_cfg_text(out, sizeof out, &l) == -3);
	l.ns_keys = "mode=net\nns=1.2.3.4\nnsfile=/a.iso\nnsip=1.2.3.5\n";
	T(ne_cfg_text(out, sizeof out, &l) == -3);
	/* the longest server path fits under NE_CFG_MAX with every other line */
	memset(big, 'a', sizeof big);
	memcpy(big, "/PS2ISO/", 8);
	big[255] = 0;
	T(nsrc_cfg_keys(keys, sizeof keys, srv, 38008, big, me) > 0);
	l = (ne_launch_t){ 0, NULL, NE_CARRIER, "SLUS_212.43", 1, keys };
	T(ne_cfg_text(out, sizeof out, &l) > 0 && strlen(out) <= NE_CFG_MAX);
	/* no ns_keys: byte-for-byte the current USB / HDD texts (the app's own host/ne_cfg_test.c covers them; one spot check) */
	l = (ne_launch_t){ 1, "/PS2ISO/MGS3D2.ISO", NE_CARRIER, "SLUS_212.43", 1, NULL };
	T(ne_cfg_text(out, sizeof out, &l) > 0 && !strncmp(out, "mode=iso\niso=/PS2ISO/MGS3D2.ISO\n", 32) && !strstr(out, "ns="));
	printf("nsrc_cfg: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
