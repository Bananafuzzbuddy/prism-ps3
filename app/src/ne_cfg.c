/* Prism on non-BC consoles: the NE module's cfg for one PS2 start (ne_cfg.h). */
#include <stdio.h>
#include <string.h>
#include "ne_cfg.h"

/* a value the module reads back as written: not empty, no line break (it would start a new key), short enough */
static int value_ok(const char *s, int max)
{
	if (!s || !s[0])
		return -3;
	if (strpbrk(s, "\r\n"))
		return -3;
	return (int)strlen(s) <= max ? 0 : -2;
}

/* SYSTEM.CNF serials are letters, digits, '_', '.', '-' ("SLUS_212.43", "SCES-50000") */
static int serial_ok(const char *s)
{
	if ((int)strlen(s) > NE_ID_MAX)
		return 0;
	for (; *s; s++)
		if (!((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '_' || *s == '.' || *s == '-'))
			return 0;
	return 1;
}

int ne_cfg_text(char *out, int n, const ne_launch_t *l)
{
	int r, k;
	/* a serial the module could not take is LEFT OUT, not refused: the game plays, only its patch section is not
	 * picked by id= (a USB game's own SYSTEM.CNF still picks it in the module) */
	const char *id = l && l->serial && l->serial[0] && serial_ok(l->serial) ? l->serial : NULL;

	if (!out || n <= 0 || !l)
		return -3;
	out[0] = 0;
	if ((r = value_ok(l->mounted, NE_PATH_MAX)) != 0)
		return r;
	if (l->usb && (r = value_ok(l->dev_path, NE_PATH_MAX)) != 0)
		return r;
	if (l->usb && l->dev_path[0] != '/')
		return -3;
	/* 0.94 (ne50): an HDD game with online off gets a cfg too (mode=net, no smap / dma / udp), so the module runs and the
	 * PS2's USB port works (headset, keyboard, mouse). No hs / kb / ms: the module then watches for all of them (ne30). */
	/* test=0 (12-03, the slim): the module's USB speed test is ON unless the cfg turns it off (lr/netemu mod_main.c cfg:
	 * test_mb 16, six 16 MB reads in setup). The bench's cfg always said test=0; Prism's did not, and the first 16 MB
	 * took 21 s on the slim: netemu's disc window (~26.9 s) ran out and every start quit with 80028F17 */
	if (l->ns_keys)
	{
		/* Network source: the image comes from ps3netsrv (ne66ns). No iso= (the module would look for it on a USB drive if net
		 * mode stayed off; without it a refused net mode plays the carrier, never another file) and no wait= (no device) */
		if (l->usb || strncmp(l->ns_keys, "ns=", 3) || !strstr(l->ns_keys, "\nnsfile=") || !strstr(l->ns_keys, "\nnsip=") ||
			l->ns_keys[strlen(l->ns_keys) - 1] != '\n')
			return -3;
		k = snprintf(out, (size_t)n, "mode=iso\ncarrier=%s\ntest=0\n%s%s%s%s%s", l->mounted,
			id ? "id=" : "", id ? id : "", id ? "\n" : "", l->ns_keys, l->online ? "smap=1\ndma=1\nwifi=auto\n" : "");
	}
	else if (l->usb)
		k = snprintf(out, (size_t)n, "mode=iso\niso=%s\ncarrier=%s\nwait=%d\ntest=0\n%s%s%s%s%s", l->dev_path, l->mounted, NE_WAIT_MS,
			l->usbhs ? "usbhs=2\n" : "", id ? "id=" : "", id ? id : "", id ? "\n" : "", l->online ? "smap=1\ndma=1\nwifi=auto\n" : "");
	else
		k = snprintf(out, (size_t)n, "mode=net\ncarrier=%s\n%s%s%s%s", l->mounted,
			id ? "id=" : "", id ? id : "", id ? "\n" : "", l->online ? "smap=1\ndma=1\nwifi=auto\n" : "");
	if (k < 0 || k >= n || k > NE_CFG_MAX)
	{
		out[0] = 0;
		return -1;
	}
	/* 0.99: this start's cheats file is there (ne_cfg.h): exactly 1, nothing else, ever writes the line */
	if (l->cheats == 1)
	{
		const int v = snprintf(out + k, (size_t)(n - k), "cheats=1\n");

		if (v < 0 || v >= n - k || k + v > NE_CFG_MAX)
		{
			out[0] = 0;
			return -1;
		}
		k += v;
	}
	/* 0.99 test 7: less input delay (lagfix_core.h): exactly 3, nothing else, ever writes the line */
	if (l->fix == 3)
	{
		const int v = snprintf(out + k, (size_t)(n - k), "fix=3\n");

		if (v < 0 || v >= n - k || k + v > NE_CFG_MAX)
		{
			out[0] = 0;
			return -1;
		}
		k += v;
	}
	/* 0.99: the picture size, last in the file, for every kind of start. 1..4 only: no line is "auto" */
	if (l->video >= 1 && l->video <= 4)
	{
		const int v = snprintf(out + k, (size_t)(n - k), "video=%d\n", l->video);

		if (v < 0 || v >= n - k || k + v > NE_CFG_MAX)
		{
			out[0] = 0;
			return -1;
		}
		k += v;
	}
	return k;
}
