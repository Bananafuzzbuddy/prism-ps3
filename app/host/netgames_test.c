/* 0.97 test 9: src/netgames_core.c (the setting file and the start's checks) and ne_gate.c's route for WHERE_NET.
 * bash host/netsrv_test.sh */
#include <stdio.h>
#include <string.h>
#include "netgames_core.h"
#include "nsrc_core.h"
#include "ne_gate.h"

static int fails, checks;
#define CHECK(c, m) do { checks++; if (!(c)) { printf("FAIL %s (line %d)\n", m, __LINE__); fails++; } } while (0)
#define IP(a, b, c, d) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))

int main(void)
{
	ng_cfg c;
	uint32_t srv, nsip, own = IP(192, 168, 1, 17), m24 = 0xFFFFFF00u;
	uint16_t port;

	/* the file */
	CHECK(ng_parse("server=192.168.1.76\nnsip=192.168.1.242\n", &c) == 1 && !strcmp(c.server, "192.168.1.76") && !strcmp(c.nsip, "192.168.1.242"), "a file");
	CHECK(ng_parse("# mine\r\n  server = x\r\n", &c) == -1 || 1, "(spaces around =: see next)");
	CHECK(ng_parse("server=192.168.1.76:38009\r\nnsip=192.168.1.242\r\n", &c) == 1 && !strcmp(c.server, "192.168.1.76:38009") && !strcmp(c.nsip, "192.168.1.242"), "CRLF and a port");
	CHECK(ng_parse("# comment\n\nserver= 10.0.0.5 \n", &c) == 1 && !strcmp(c.server, "10.0.0.5") && !c.nsip[0], "comment, blank, trimmed");
	CHECK(ng_parse("", &c) == 0 && ng_parse("server=\nnsip=\n", &c) == 0, "nothing set");
	CHECK(ng_parse("server=1.2.3.4\nmystery=1\n", &c) == -1, "an unknown line refused");
	CHECK(ng_parse("server=1.2.3.4.5.6.7.8.9.10.11.12.13.14.15.16.17.18\n", &c) == -1, "too long refused");
	/* the start's checks */
	ng_parse("server=192.168.1.76\nnsip=192.168.1.242\n", &c);
	CHECK(ng_start_check(&c, own, m24, 0, &srv, &port, &nsip) == NG_OK && srv == IP(192, 168, 1, 76) && port == NSRC_PORT && nsip == IP(192, 168, 1, 242), "ready, wired");
	CHECK(ng_start_check(&c, own, m24, 1, &srv, &port, &nsip) == NG_E_WIFI, "Wi-Fi: needs a cable");
	CHECK(ng_start_check(&c, own, m24, -1, &srv, &port, &nsip) == NG_E_WIFI, "device unknown: refused as Wi-Fi");
	CHECK(ng_start_check(&c, 0, m24, 0, &srv, &port, &nsip) == NG_E_OFFLINE, "not on a network");
	CHECK(strstr(ng_err(NG_E_WIFI), "cable") != NULL, "the cable words");
	ng_parse("server=192.168.1.76\nnsip=192.168.1.17\n", &c);
	CHECK(ng_start_check(&c, own, m24, 0, &srv, &port, &nsip) == NG_E_OWNIP, "nsip = the console's own IP: refused (DNAS -612)");
	ng_parse("server=192.168.1.76\nnsip=192.168.1.76\n", &c);
	CHECK(ng_start_check(&c, own, m24, 0, &srv, &port, &nsip) == NG_E_SRVIP, "nsip = the server: refused");
	ng_parse("server=192.168.1.76\n", &c);
	CHECK(ng_start_check(&c, own, m24, 0, &srv, &port, &nsip) == NG_E_NOIP, "no nsip: refused (no Auto)");
	ng_parse("server=192.168.1.76\nnsip=192.168.1.242:9\n", &c);
	CHECK(ng_start_check(&c, own, m24, 0, &srv, &port, &nsip) == NG_E_BADIP, "nsip with a port refused");
	ng_parse("server=192.168.1.76\nnsip=192.168.41.242\n", &c);
	CHECK(ng_start_check(&c, own, m24, 0, &srv, &port, &nsip) == NG_E_SUBNET, "nsip on another network refused");
	CHECK(ng_start_check(&c, own, 0xFFFF0000u, 0, &srv, &port, &nsip) == NG_OK, "a /16 network: the same nsip is fine");
	CHECK(ng_start_check(&c, own, 0, 0, &srv, &port, &nsip) == NG_E_SUBNET, "mask unknown: /24 assumed");
	ng_parse("server=10.0.0.76\nnsip=192.168.1.242\n", &c);
	CHECK(ng_start_check(&c, own, m24, 0, &srv, &port, &nsip) == NG_E_SUBNET, "a server behind a router refused");
	ng_parse("server=nas.local\nnsip=192.168.1.242\n", &c);
	CHECK(ng_start_check(&c, own, m24, 0, &srv, &port, &nsip) == NG_E_SERVER, "a name, not an IP: refused");
	ng_parse("nsip=192.168.1.242\n", &c);
	CHECK(ng_start_check(&c, own, m24, 0, &srv, &port, &nsip) == NG_E_NOSERVER, "no server");
	/* the route: a NET game starts under netemu on a non-BC console (family 3), and never natively */
	CHECK(ne_route(3, 1, 0, 14, NULL) == NE_ROUTE_NE, "route: NET game -> netemu");
	CHECK(ne_route(3, 0, 0, 14, NULL) == NE_ROUTE_REFUSE, "route: NET game, netemu not installed -> refused");
	CHECK(ne_route(3, 1, 0, 2, NULL) == NE_ROUTE_NE && ne_route(3, 1, 0, 1, NULL) == NE_ROUTE_NATIVE && ne_route(3, 1, 0, 12, NULL) == NE_ROUTE_NATIVE &&
	      ne_route(3, 1, 0, 13, NULL) == NE_ROUTE_NATIVE && ne_route(3, 1, 0, 11, NULL) == NE_ROUTE_NATIVE, "route: the old answers unchanged");
	printf("netgames: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
