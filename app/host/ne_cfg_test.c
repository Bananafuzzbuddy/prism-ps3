/* Prism on non-BC consoles: src/ne_cfg.c, the NE module's cfg for one PS2 start, on the PC.
 * Run by host/ne_test.sh. The expected texts are what lr/netemu/tools/ne_tests_rel.py feeds the module (R2 / R5). */
#include <stdio.h>
#include <string.h>
#include "ne_cfg.h"

static int checks, fails;

static void ok(const char *what, int good, const char *got)
{
	checks++;
	if (!good)
		fails++;
	printf("%s %s%s%s\n", good ? "PASS" : "FAIL", what, good ? "" : ": got ", good ? "" : got);
}

static void text(const char *what, ne_launch_t l, int want_r, const char *want)
{
	char out[1100], got[1200];
	int r = ne_cfg_text(out, sizeof out, &l);

	snprintf(got, sizeof got, "r=%d [%s]", r, out);
	/* want_r 1 = "the text's own length" (counted from want, never by hand) */
	ok(what, r == (want_r == 1 ? (int)strlen(want) : want_r) && !strcmp(out, want), got);
}

int main(void)
{
	char long255[300], long256[300], iso256[300], out[64];
	ne_launch_t l;
	int r;

	text("usb, online", (ne_launch_t){ 1, "/PS2ISO/MGS3D2.ISO", NE_CARRIER, "SLUS_212.43", 1 }, 1,
		"mode=iso\niso=/PS2ISO/MGS3D2.ISO\ncarrier=/dev_hdd0/PS2ISO/Prism Launcher.iso\nwait=20000\ntest=0\nid=SLUS_212.43\n"
		"smap=1\ndma=1\nwifi=auto\n");
	text("usb, online off", (ne_launch_t){ 1, "/DVD/Game.iso", NE_CARRIER, "SLES-50000", 0 }, 1,
		"mode=iso\niso=/DVD/Game.iso\ncarrier=/dev_hdd0/PS2ISO/Prism Launcher.iso\nwait=20000\ntest=0\nid=SLES-50000\n");
	text("hdd, online", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/MGS3D2.ISO", "SLUS_212.43", 1 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/MGS3D2.ISO\nid=SLUS_212.43\nsmap=1\ndma=1\nwifi=auto\n");
	text("hdd, online off (0.94): mode=net, no adapter, for the USB port", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/MGS3D2.ISO", "SLUS_212.43", 0 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/MGS3D2.ISO\nid=SLUS_212.43\n");
	text("hdd, online off, no serial", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", NULL, 0 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\n");
	text("usb, no serial (NULL): no id line", (ne_launch_t){ 1, "/CD/x.bin", NE_CARRIER, NULL, 1 }, 1,
		"mode=iso\niso=/CD/x.bin\ncarrier=/dev_hdd0/PS2ISO/Prism Launcher.iso\nwait=20000\ntest=0\nsmap=1\ndma=1\nwifi=auto\n");
	text("hdd, serial \"\": no id line", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "", 1 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nsmap=1\ndma=1\nwifi=auto\n");

	/* 0.97 test 13: usbhs=2 for a USB game with the setting on; never for an HDD or a network game */
	text("usb, USB 2.0 on", (ne_launch_t){ 1, "/PS2ISO/MGS3D2.ISO", NE_CARRIER, "SLUS_212.43", 1, NULL, 1 }, 1,
		"mode=iso\niso=/PS2ISO/MGS3D2.ISO\ncarrier=/dev_hdd0/PS2ISO/Prism Launcher.iso\nwait=20000\ntest=0\nusbhs=2\nid=SLUS_212.43\n"
		"smap=1\ndma=1\nwifi=auto\n");
	text("usb, USB 2.0 off: no key", (ne_launch_t){ 1, "/DVD/Game.iso", NE_CARRIER, "SLES-50000", 0, NULL, 0 }, 1,
		"mode=iso\niso=/DVD/Game.iso\ncarrier=/dev_hdd0/PS2ISO/Prism Launcher.iso\nwait=20000\ntest=0\nid=SLES-50000\n");
	text("hdd with USB 2.0 set: no key", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/MGS3D2.ISO", "SLUS_212.43", 1, NULL, 1 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/MGS3D2.ISO\nid=SLUS_212.43\nsmap=1\ndma=1\nwifi=auto\n");
	text("network game with USB 2.0 set: no key", (ne_launch_t){ 0, NULL, NE_CARRIER, "SLUS_212.43", 0, "ns=192.168.1.2:38008\nnsfile=/PS2ISO/a.iso\nnsip=192.168.1.9\n", 1 }, 1,
		"mode=iso\ncarrier=/dev_hdd0/PS2ISO/Prism Launcher.iso\ntest=0\nid=SLUS_212.43\nns=192.168.1.2:38008\nnsfile=/PS2ISO/a.iso\nnsip=192.168.1.9\n");

	/* 0.99: the picture size, video=1..4, last in the file, for every kind of start; 0 and anything else: no line */
	text("hdd, video 4 (1080p)", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS_212.43", 1, NULL, 0, 4 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nid=SLUS_212.43\nsmap=1\ndma=1\nwifi=auto\nvideo=4\n");
	text("hdd, online off, video 1 (native)", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS_212.43", 0, NULL, 0, 1 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nid=SLUS_212.43\nvideo=1\n");
	text("usb, USB 2.0 on, video 2 (720p)", (ne_launch_t){ 1, "/PS2ISO/MGS3D2.ISO", NE_CARRIER, "SLUS_212.43", 1, NULL, 1, 2 }, 1,
		"mode=iso\niso=/PS2ISO/MGS3D2.ISO\ncarrier=/dev_hdd0/PS2ISO/Prism Launcher.iso\nwait=20000\ntest=0\nusbhs=2\nid=SLUS_212.43\n"
		"smap=1\ndma=1\nwifi=auto\nvideo=2\n");
	text("network game, video 3 (1080i)", (ne_launch_t){ 0, NULL, NE_CARRIER, "SLUS_212.43", 0, "ns=192.168.1.2:38008\nnsfile=/PS2ISO/a.iso\nnsip=192.168.1.9\n", 0, 3 }, 1,
		"mode=iso\ncarrier=/dev_hdd0/PS2ISO/Prism Launcher.iso\ntest=0\nid=SLUS_212.43\nns=192.168.1.2:38008\nnsfile=/PS2ISO/a.iso\nnsip=192.168.1.9\nvideo=3\n");
	text("video 0 (auto): no line", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS_212.43", 0, NULL, 0, 0 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nid=SLUS_212.43\n");
	text("video 5: no line", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS_212.43", 0, NULL, 0, 5 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nid=SLUS_212.43\n");
	text("video -1: no line", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS_212.43", 0, NULL, 0, -1 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nid=SLUS_212.43\n");
	{
		/* the line needs its own 8 bytes: a buffer without them gets nothing, never a cut line */
		static char longp[300], want[1200], b0[1200];
		int base;

		memset(longp, 'p', 255);
		memcpy(longp, "/dev_hdd0/", 10);
		l = (ne_launch_t){ 0, NULL, longp, "SLUS_212.43", 1 };
		base = ne_cfg_text(b0, (int)sizeof b0, &l);
		l.video = 4;
		r = ne_cfg_text(want, (int)sizeof want, &l);
		ok("the line adds exactly 8 bytes at the end", base > 0 && r == base + 8 && !strncmp(want, b0, (size_t)base) && !strcmp(want + base, "video=4\n"), want);
		b0[0] = 'x';
		r = ne_cfg_text(b0, base + 8, &l);	/* one byte short for the line and the NUL */
		ok("no room for the line: -1 and nothing usable left", r == -1 && b0[0] == 0, b0);
		r = ne_cfg_text(b0, base + 9, &l);
		ok("room to the byte: written", r == base + 8 && !strcmp(b0, want), b0);
	}

	/* 0.99: cheats=1, only for exactly 1, before video= and after everything else, for every kind of start */
	text("hdd, cheats, video 4: cheats before video, video last", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS_212.43", 1, NULL, 0, 4, 1, 0 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nid=SLUS_212.43\nsmap=1\ndma=1\nwifi=auto\ncheats=1\nvideo=4\n");
	text("hdd, online off, cheats, no video: cheats is the last line", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS_212.43", 0, NULL, 0, 0, 1, 0 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nid=SLUS_212.43\ncheats=1\n");
	text("usb, USB 2.0 on, cheats, video 2", (ne_launch_t){ 1, "/PS2ISO/MGS3D2.ISO", NE_CARRIER, "SLUS_212.43", 0, NULL, 1, 2, 1, 0 }, 1,
		"mode=iso\niso=/PS2ISO/MGS3D2.ISO\ncarrier=/dev_hdd0/PS2ISO/Prism Launcher.iso\nwait=20000\ntest=0\nusbhs=2\nid=SLUS_212.43\ncheats=1\nvideo=2\n");
	text("network game, cheats", (ne_launch_t){ 0, NULL, NE_CARRIER, "SLUS_212.43", 0, "ns=192.168.1.2:38008\nnsfile=/PS2ISO/a.iso\nnsip=192.168.1.9\n", 0, 0, 1, 0 }, 1,
		"mode=iso\ncarrier=/dev_hdd0/PS2ISO/Prism Launcher.iso\ntest=0\nid=SLUS_212.43\nns=192.168.1.2:38008\nnsfile=/PS2ISO/a.iso\nnsip=192.168.1.9\ncheats=1\n");
	text("cheats 0: no line", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS_212.43", 0, NULL, 0, 0, 0, 0 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nid=SLUS_212.43\n");
	text("cheats 2: no line (only 1 writes it)", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS_212.43", 0, NULL, 0, 0, 2, 0 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nid=SLUS_212.43\n");
	text("cheats -1 (the build failed): no line", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS_212.43", 0, NULL, 0, 3, -1, 0 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nid=SLUS_212.43\nvideo=3\n");
	{
		/* the line needs its own 9 bytes: a buffer without them gets nothing, never a cut line */
		static char longp[300], want[1200], b0[1200];
		int base;

		memset(longp, 'p', 255);
		memcpy(longp, "/dev_hdd0/", 10);
		l = (ne_launch_t){ 0, NULL, longp, "SLUS_212.43", 1 };
		base = ne_cfg_text(b0, (int)sizeof b0, &l);
		l.cheats = 1;
		r = ne_cfg_text(want, (int)sizeof want, &l);
		ok("cheats adds exactly 9 bytes at the end", base > 0 && r == base + 9 && !strncmp(want, b0, (size_t)base) && !strcmp(want + base, "cheats=1\n"), want);
		b0[0] = 'x';
		r = ne_cfg_text(b0, base + 9, &l);	/* one byte short for the line and the NUL */
		ok("no room for cheats: -1 and nothing usable left", r == -1 && b0[0] == 0, b0);
		r = ne_cfg_text(b0, base + 10, &l);
		ok("room to the byte for cheats: written", r == base + 9 && !strcmp(b0, want), b0);
		l.video = 4;
		b0[0] = 'x';
		r = ne_cfg_text(b0, base + 9 + 8, &l);	/* room for cheats, one byte short for video */
		ok("cheats fits, video does not: -1 and nothing usable left", r == -1 && b0[0] == 0, b0);
	}

	/* 0.99 test 7: fix=3 (less input delay), only for exactly 3, after cheats= and before video=, for every kind of start */
	text("hdd, fix 3: the last line", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS_212.43", 0, NULL, 0, 0, 0, 3 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nid=SLUS_212.43\nfix=3\n");
	text("hdd, online, cheats, fix 3, video 4: cheats, fix, video", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS_212.43", 1, NULL, 0, 4, 1, 3 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nid=SLUS_212.43\nsmap=1\ndma=1\nwifi=auto\ncheats=1\nfix=3\nvideo=4\n");
	text("hdd, fix 3, video 2: fix before video, video last", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS_212.43", 0, NULL, 0, 2, 0, 3 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nid=SLUS_212.43\nfix=3\nvideo=2\n");
	text("usb, USB 2.0 on, cheats, fix 3", (ne_launch_t){ 1, "/PS2ISO/MGS3D2.ISO", NE_CARRIER, "SLUS_212.43", 0, NULL, 1, 0, 1, 3 }, 1,
		"mode=iso\niso=/PS2ISO/MGS3D2.ISO\ncarrier=/dev_hdd0/PS2ISO/Prism Launcher.iso\nwait=20000\ntest=0\nusbhs=2\nid=SLUS_212.43\ncheats=1\nfix=3\n");
	text("network game, fix 3, video 3", (ne_launch_t){ 0, NULL, NE_CARRIER, "SLUS_212.43", 0, "ns=192.168.1.2:38008\nnsfile=/PS2ISO/a.iso\nnsip=192.168.1.9\n", 0, 3, 0, 3 }, 1,
		"mode=iso\ncarrier=/dev_hdd0/PS2ISO/Prism Launcher.iso\ntest=0\nid=SLUS_212.43\nns=192.168.1.2:38008\nnsfile=/PS2ISO/a.iso\nnsip=192.168.1.9\nfix=3\nvideo=3\n");
	{
		static const int no[] = { 0, 1, 2, 4, 5, -1, -3, 30, 33, 0x103 };
		unsigned i;

		for (i = 0; i < sizeof no / sizeof no[0]; i++)
		{
			char what[64];

			snprintf(what, sizeof what, "fix %d: no line (only 3 writes it)", no[i]);
			text(what, (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS_212.43", 0, NULL, 0, 0, 0, no[i] }, 1, "mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nid=SLUS_212.43\n");
			snprintf(what, sizeof what, "fix %d with cheats and video 1: the two lines, nothing between", no[i]);
			text(what, (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS_212.43", 0, NULL, 0, 1, 1, no[i] }, 1, "mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nid=SLUS_212.43\ncheats=1\nvideo=1\n");
		}
	}
	{
		/* the line needs its own 6 bytes: a buffer without them gets nothing, never a cut line */
		static char longp[300], want[1200], b0[1200];
		int base;

		memset(longp, 'p', 255);
		memcpy(longp, "/dev_hdd0/", 10);
		l = (ne_launch_t){ 0, NULL, longp, "SLUS_212.43", 1 };
		base = ne_cfg_text(b0, (int)sizeof b0, &l);
		l.fix = 3;
		r = ne_cfg_text(want, (int)sizeof want, &l);
		ok("fix adds exactly 6 bytes at the end", base > 0 && r == base + 6 && !strncmp(want, b0, (size_t)base) && !strcmp(want + base, "fix=3\n"), want);
		b0[0] = 'x';
		r = ne_cfg_text(b0, base + 6, &l);	/* one byte short for the line and the NUL */
		ok("no room for fix: -1 and nothing usable left", r == -1 && b0[0] == 0, b0);
		r = ne_cfg_text(b0, base + 7, &l);
		ok("room to the byte for fix: written", r == base + 6 && !strcmp(b0, want), b0);
		l.cheats = 1;
		l.video = 4;
		b0[0] = 'x';
		r = ne_cfg_text(b0, base + 9 + 6, &l);	/* room for cheats, one byte short for fix */
		ok("cheats fits, fix does not: -1 and nothing usable left", r == -1 && b0[0] == 0, b0);
		b0[0] = 'x';
		r = ne_cfg_text(b0, base + 9 + 6 + 8, &l);	/* room for cheats and fix, one byte short for video */
		ok("cheats and fix fit, video does not: -1 and nothing usable left", r == -1 && b0[0] == 0, b0);
		r = ne_cfg_text(b0, base + 9 + 6 + 9, &l);
		ok("all three fit to the byte: cheats, fix, video", r == base + 23 && !strcmp(b0 + base, "cheats=1\nfix=3\nvideo=4\n"), b0);
	}
	{
		/* the module reads 1,023 bytes: a file the fix line would take past that is refused, never cut */
		static char keys[1200], b1[1300];
		int base, pad, more;

		snprintf(keys, sizeof keys, "ns=1.2.3.4:38008\nnsfile=/x\nnsip=1.2.3.5\n");
		l = (ne_launch_t){ 0, NULL, NE_CARRIER, "SLUS_212.43", 0, keys };
		base = ne_cfg_text(b1, (int)sizeof b1, &l);
		pad = NE_CFG_MAX - 6 - base;	/* so many more letters in the file's name: a start file of 1,017 bytes */
		ok("setup: a short network start file", base > 0 && pad > 0 && pad < 1000, b1);
		for (more = 0; more < 2 && pad > 0 && pad < 1000; more++)
		{
			int r0;

			memset(keys, 0, sizeof keys);
			strcpy(keys, "ns=1.2.3.4:38008\nnsfile=/x");
			memset(keys + strlen(keys), 'x', (size_t)(pad + more));
			strcat(keys, "\nnsip=1.2.3.5\n");
			l.fix = 0;
			r0 = ne_cfg_text(b1, (int)sizeof b1, &l);
			l.fix = 3;
			b1[0] = 'x';
			r = ne_cfg_text(b1, (int)sizeof b1, &l);
			if (!more)
				ok("1,017 bytes and the fix line: 1,023 bytes, written whole", r0 == NE_CFG_MAX - 6 && r == NE_CFG_MAX && (int)strlen(b1) == NE_CFG_MAX && !strcmp(b1 + r - 6, "fix=3\n"), "");
			else
				ok("1,018 bytes and the fix line: refused (-1), nothing usable left", r0 == NE_CFG_MAX - 5 && r == -1 && b1[0] == 0, "");
		}
	}

	/* the module keeps 255 bytes of a path and DROPS a longer one (ne17 matched every title then): refused here */
	memset(long255, 'L', sizeof long255);
	memcpy(long255, "/dev_hdd0/PS2ISO/", 17);
	strcpy(long255 + 251, ".iso");			/* 255 bytes */
	strcpy(long256, long255);
	memmove(long256 + 252, long256 + 251, 5);	/* 256 bytes */
	long256[251] = 'L';
	l = (ne_launch_t){ 0, NULL, long255, "SLUS_212.43", 1 };
	r = ne_cfg_text((char[1100]){ 0 }, 1100, &l);
	ok("a 255-byte carrier is written", r > 0 && strlen(long255) == 255, "");
	l.mounted = long256;
	text("a 256-byte carrier is refused (-2)", l, -2, "");
	memset(iso256, 'I', 256);
	iso256[0] = '/';
	iso256[256] = 0;
	text("a 256-byte iso path is refused (-2)", (ne_launch_t){ 1, iso256, NE_CARRIER, NULL, 1 }, -2, "");

	text("a line break in a path is refused (-3)", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a\nmode=iso.iso", NULL, 1 }, -3, "");
	text("a line break in the stick path is refused (-3)", (ne_launch_t){ 1, "/PS2ISO/a\r.iso", NE_CARRIER, NULL, 1 }, -3, "");
	text("a serial with a space is left out (the game still starts)", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS 212", 1 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nsmap=1\ndma=1\nwifi=auto\n");
	text("a 16-byte serial is left out", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS_212.4300000", 1 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nsmap=1\ndma=1\nwifi=auto\n");
	text("a usb game without its stick path is refused (-3)", (ne_launch_t){ 1, NULL, NE_CARRIER, NULL, 1 }, -3, "");
	text("a stick path without its leading / is refused (-3)", (ne_launch_t){ 1, "PS2ISO/a.iso", NE_CARRIER, NULL, 1 }, -3, "");
	text("no mounted path is refused (-3)", (ne_launch_t){ 0, NULL, NULL, NULL, 1 }, -3, "");
	l = (ne_launch_t){ 1, "/PS2ISO/MGS3D2.ISO", NE_CARRIER, "SLUS_212.43", 1 };
	out[0] = 'x';
	r = ne_cfg_text(out, sizeof out, &l);
	ok("a buffer too small: -1 and nothing usable left in it", r == -1 && out[0] == 0, out);
	printf("ne_cfg: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
