/* See ctlfix.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ppu-lv2.h>
#include <lv2/sysfs.h>
#include <sys/systime.h>
#include "ctlfix.h"
#include "check.h"
#include "webman.h"
#include "opl.h"
#include "opl_core.h"
#include "opl_bt.h"

#define CTLFIX_PRX	"/dev_hdd0/game/PRSM00001/USRDIR/ctlfix.sprx"
#define CTLFIX_REQ	"/dev_hdd0/tmp/prism_ctlfix.txt"
/* Bananafuzzbuddy 12-26: with the icon row the pad rows are on the CONTROLLERS page only */
#ifdef PRISM_HOME_BAR
#define PAD_PAGE	"on the CONTROLLERS page"
#else
#define PAD_PAGE	"in SETTINGS"
#endif
#define CTLFIX_RES	"/dev_hdd0/tmp/prism_ctlfix_result.txt"
#define CTLFIX_MARK	"/dev_hdd0/game/PRSM00001/USRDIR/ctlfix.when"	/* the clock when the button was pressed */
#define REG_MAX		(512 * 1024)
#define PS3MAPI		0x7777
#define PS3MAPI_UNLOAD_VSH_PLUGIN	0x0046

/* The Bluetooth helpers that do not hand the DS4 back to the XMB as a DS3 ("fix C"), by sha256. ctlfix_go() wants the
 * helper this Prism starts (opl_core.c) to be one of them, or the records come back after the next OPL game */
static const char *const fixc_sha[] =
{
	"35e8d69d1d4dcada25be1aa4da0d378920ec6798200bd39ed9cf6997cad2d5e3",	/* BT15b: passed on the E01 12-15 */
	"48a5b1d65ce245b0f23fb503eb1da9266a250c54ad638355b528656c47e05570",	/* 0.95.2, CECHA / CECHB: PC test (test_exit_rc2) */
};

static ctlfix_in_t in;
static ctlfix_state_t state = CF_OFF;

static int there(const char *p)
{
	sysFSStat st;

	return sysFsStat(p, &st) == 0;
}

/* up to n bytes; how many, or -1 */
static int slurp(const char *p, void *b, size_t n)
{
	FILE *f = fopen(p, "rb");
	int r;

	if (!f)
		return -1;
	r = (int)fread(b, 1, n, f);
	fclose(f);
	return r;
}

/* written, closed and read back */
static int put_file(const char *p, const char *t, size_t n)
{
	char b[64];
	FILE *f = fopen(p, "wb");
	size_t w;

	if (!f)
		return -1;
	w = fwrite(t, 1, n, f);
	if (fclose(f) != 0 || w != n)
		return -1;
	return slurp(p, b, sizeof b) == (int)n && !memcmp(b, t, n) ? 0 : -1;
}

static u64 uptime_s(void)	/* setup.c */
{
	u64 t;

	__asm__ volatile("mftb %0" : "=r"(t));
	return t / 79800000ULL;
}

static u64 now_s(void)
{
	u64 s = 0, ns = 0;

	sysGetCurrentTime(&s, &ns);
	return s;
}

static int fixc(void)
{
	const opl_helper_t *h = opl_helper_bt(opl_emu());
	size_t i;

	for (i = 0; h && i < sizeof fixc_sha / sizeof fixc_sha[0]; i++)
		if (!strcmp(h->sha, fixc_sha[i]))
			return 1;	/* opl.c checks the file itself against h->sha at every start */
	return 0;
}

static void scan(void)
{
	uint8_t *b = malloc(REG_MAX);
	int n;

	in.scan_ok = 0;
	if (!b)
		return;
	n = slurp(OPL_BT_REG, b, REG_MAX);
	in.scan_ok = n > 0 && n < REG_MAX && ctlfix_scan(b, (size_t)n, &in.scan) == 0;
	memset(b, 0, REG_MAX);	/* it held link keys */
	free(b);
}

void ctlfix_refresh(void)
{
	char t[200];
	int n;

	memset(&in, 0, sizeof in);
	in.gx = opl_emu() != OPL_NONE;	/* 0.95.2: CECHA / CECHB too */
	state = CF_OFF;
	if (!in.gx)
		return;
	in.fw493 = (chk.fw_mods & FW_CTLFIX) != 0;	/* 12-19: a vsh.self row the module has compiled in (fwrow.h), not a version number; the field keeps its name */
	in.fixc = fixc();
	in.request = there(CTLFIX_REQ);
	n = slurp(CTLFIX_MARK, t, sizeof t - 1);
	if (n >= 0)
	{
		u64 when;

		t[n] = 0;
		when = strtoull(t, NULL, 10);
		in.marked = 1;
		/* no time in it, or the clock was set back: never hold PS2 games for good */
		in.restarted = !when || now_s() + 60 < when || now_s() > when + uptime_s() + 5;
	}
	n = slurp(CTLFIX_RES, t, sizeof t);
	in.result_ok = n > 0 && ctlfix_result(t, (size_t)n, &in.result) == 0;
	scan();
	state = ctlfix_state(&in);
}

ctlfix_state_t ctlfix_now(void)
{
	return state;
}

int ctlfix_count(void)
{
	return in.scan_ok ? in.scan.matches : 0;
}

const char *ctlfix_text(void)
{
	switch (state)
	{
	case CF_NONE:
		return "Nothing to repair: the XMB does not keep a paired DS4 as a DS3.";
	case CF_UNKNOWN:
		return "The PS3's Bluetooth list could not be checked. Nothing was changed.";
	case CF_FIRMWARE:
		return "This repair works on 4.93 only. Nothing was changed. At the XMB, use the DS4 by USB cable.";
	case CF_HELPER:
		return "Not possible with this version's Bluetooth helper. Nothing was changed.";
	case CF_LEAVE:
		return "Now leave Prism, wait 15 seconds at the XMB, then restart the PS3.";
	case CF_RESTART:
		return "Restart the PS3 to finish the repair. PS2 games wait until then.";
	default:
		return NULL;
	}
}

static s64 unload_old(void)
{
	static const char name[] = "ctlfix";

	lv2syscall3(8, PS3MAPI, PS3MAPI_UNLOAD_VSH_PLUGIN, (u64)(unsigned long)name);
	return_to_user_prog(s64);
}

static int give_up(void)
{
	sysFsUnlink(CTLFIX_REQ);	/* the request first: without it the module does nothing */
	if (!there(CTLFIX_REQ))
		sysFsUnlink(CTLFIX_MARK);
	ctlfix_refresh();
	return -1;
}

int ctlfix_go(void)
{
	char t[32], url[200], resp[256];
	int n;

	ctlfix_refresh();	/* the count of this moment */
	if (state != CF_OFFER || !there(CTLFIX_PRX))
		return -1;
	sysFsUnlink(CTLFIX_RES);
	if (there(CTLFIX_RES))
		return -1;
	unload_old();
	/* the mark before the request: from here on PS2 starts wait */
	n = snprintf(t, sizeof t, "%llu\n", (unsigned long long)now_s());
	if (put_file(CTLFIX_MARK, t, (size_t)n) != 0)
		return give_up();
	n = ctlfix_request(t, sizeof t, in.scan.matches);
	if (!n || put_file(CTLFIX_REQ, t, (size_t)n) != 0)
		return give_up();
	snprintf(url, sizeof url, "/loadprx.ps3?prx=%s", CTLFIX_PRX);
	if (wm_get(url, resp, sizeof resp) != 200)
		return give_up();
	ctlfix_refresh();
	return 0;
}

const char *ctlfix_blocks_ps2(void)
{
	return state == CF_LEAVE || state == CF_RESTART ? ctlfix_text() : NULL;
}

const char *ctlfix_startup(void)
{
	static char m[160];
	ctlfix_result_t r;

	ctlfix_refresh();
	if (!in.gx || !in.marked || state == CF_LEAVE || state == CF_RESTART)
		return ctlfix_blocks_ps2();
	r = in.result;
	if (!in.result_ok)
		snprintf(m, sizeof m, "The DS4 repair did not run, nothing was changed. You can start it again " PAD_PAGE ".");
	else if (r.end == CTLFIX_DONE && in.scan_ok && !in.scan.matches)
		snprintf(m, sizeof m, "DS4 repair done: %u wrong record%s removed.", r.wiped, r.wiped == 1 ? "" : "s");
	else if (r.end == CTLFIX_DONE || r.end == CTLFIX_NOT_ALL)
		snprintf(m, sizeof m, "The DS4 repair is not complete: %d left. You can start it again " PAD_PAGE ".", ctlfix_count());
	else
		snprintf(m, sizeof m, "The DS4 repair stopped before it changed anything (code %u).", r.end);
	/* a request the module never took must not run later; then the marks go */
	sysFsUnlink(CTLFIX_REQ);
	if (!there(CTLFIX_REQ))
	{
		sysFsUnlink(CTLFIX_MARK);
		sysFsUnlink(CTLFIX_RES);
	}
	ctlfix_refresh();
	return m;
}
