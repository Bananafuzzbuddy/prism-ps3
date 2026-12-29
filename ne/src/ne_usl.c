/* ne17 (12-01): netemu's USB code's sleeps, through the loader's ne_tr_usleep (every `bl 0xb8f8c` from 0x54e04 to
 * 0x83bbc, 62 sites). The console (ne5, ne6, ne16) showed usbd holding NO device for ~14 s after it starts: the first
 * device reached us at +14.1 s of a 16.7 s setup. re_notes D2 found fixed 0.1-0.5 s waits in the hub code but could not
 * say which add up to 14 s. This counts every wait by site and shortens the ones the cfg names:
 *   usbms=N              the FIXED waits of 0.1-0.5 s (constants in netemu's code, fixed[] below) sleep at most N ms;
 *   usbsite=S:N[,S:N..]  hooked site S (hex, the bl's own address) sleeps at most N ms, whatever its length.
 * No cfg (or usbms=0 and no usbsite): every wait as stock, counted only.
 * Runs on netemu's USB threads (two hardware threads): no log, no netemu calls, atomic counters. */
#include "ne.h"
#include "ne_libc.h"
#include "lr.h"
#include "ne_usl.h"
#include "ne_usbh.h"
#include "ne_uhs.h"
#include "ne_lat.h"
#include "ne_fix.h"

/* netemu's own constants: lis r3,7 ; ori r3,r3,0xa120 (0.5 s), 0x30d40 (0.2 s), 0x186a0 (0.1 s) right before the bl */
static const u32 fixed[] = { 0x5b2cc, 0x5c458, 0x5da0c, 0x63e68, 0x67514, 0x67ab8, 0x74884, 0x7584c, 0x75878, 0x758a4,
	0x758d0, 0x758fc, 0x75928, 0x75954, 0x75980, 0x759ac, 0x759d8, 0x7827c, 0x793d0, 0x7982c };

static u32 usbms, nsite;
static struct
{
	u32 site, ms;
} want[NE_USL_CFG];

static struct
{
	u32 site, n, us, cut;		/* us: asked for in all; cut: taken off in all */
} tab[NE_USL_SITES + 1];		/* [NE_USL_SITES]: "other" (site 0) */

static const char *hex(const char *s, u32 *out)
{
	u32 v = 0;
	int n = 0;

	for (;; s++, n++)
	{
		int c = *s, d = c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 :
			(c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1));

		if (d < 0)
			break;
		v = v * 16 + (u32)d;
	}
	*out = v;
	return n ? s : NULL;
}

static const char *dec(const char *s, u32 *out)
{
	u32 v = 0;
	int n = 0;

	for (; *s >= '0' && *s <= '9'; s++, n++)
		v = v * 10 + (u32)(*s - '0');
	*out = v;
	return n ? s : NULL;
}

/* ne18: the cfg is not for this launch: netemu's waits as stock, whatever usbms= / usbsite= said */
void ne_usl_off(void)
{
	usbms = 0;
	nsite = 0;
}

int ne_usl_cfg(const char *k, const char *v)
{
	if (!strcmp(k, "usbms"))
	{
		if (!dec(v, &usbms))
			usbms = 0;
		return 1;
	}
	if (strcmp(k, "usbsite"))
		return 0;
	nsite = 0;
	while (*v && nsite < NE_USL_CFG)
	{
		u32 s, ms;

		v = hex(v, &s);
		if (!v || *v != ':')
			break;
		v = dec(v + 1, &ms);
		if (!v)
			break;
		want[nsite].site = s;
		want[nsite].ms = ms;
		nsite++;
		if (*v != ',')
			break;
		v++;
	}
	return 1;
}

u64 h_usleep(u64 us, u64 lr)
{
	u32 site = (u32)lr - 4, i, s;
	u64 cap = ~0ULL, got = us;

	ne_uhs_tick();		/* ne68uhs: register-only, while the stick is ours on EHCI0 */
	ne_fix_pass(lr);	/* ne79fix: with cfg fix=2 or 3 only: lines the emulated frame up with the TV, at the same two sites */
	ne_lat_pass(lr);	/* ne78lat: with cfg lat= only: writes the list of events to the disk, at the same two sites */
	ne_usbh_pass(lr);	/* 12-04: the PS2 USB port's frame pass, only at the HCD service's two sites (ne_usbh.c) */

	for (i = 0; i < nsite; i++)
		if (want[i].site == site)
		{
			cap = (u64)want[i].ms * 1000;
			break;
		}
	if (cap == ~0ULL && usbms)
		for (i = 0; i < sizeof(fixed) / sizeof(fixed[0]); i++)
			if (fixed[i] == site)
			{
				cap = (u64)usbms * 1000;
				break;
			}
	if (got > cap)
		got = cap;

	for (i = 0; i < NE_USL_SITES; i++)
	{
		s = tab[i].site;
		if (!s)
		{
			s = __sync_val_compare_and_swap(&tab[i].site, 0, site);
			if (!s)
				s = site;		/* this thread claimed the row */
		}
		if (s == site)
			break;
	}
	__sync_fetch_and_add(&tab[i].n, 1);
	__sync_fetch_and_add(&tab[i].us, (u32)us);
	if (got != us)
		__sync_fetch_and_add(&tab[i].cut, (u32)(us - got));
	return got;
}

void ne_usl_report(const char *when)
{
	u8 done[NE_USL_SITES + 1];
	u32 i, k, all = 0, cut = 0, rows = 0;

	for (i = 0; i <= NE_USL_SITES; i++)
	{
		done[i] = 0;
		all += tab[i].us;
		cut += tab[i].cut;
		rows += tab[i].n != 0;
	}
	lr_log("usb: sleeps %s: %u ms asked, %u ms cut, %u site(s) (usbms %u, %u usbsite)\n", when, all / 1000, cut / 1000,
		rows, usbms, nsite);
	for (k = 0; k < 16; k++)
	{
		u32 best = NE_USL_SITES + 1;

		for (i = 0; i <= NE_USL_SITES; i++)
			if (!done[i] && tab[i].n && (best > NE_USL_SITES || tab[i].us > tab[best].us))
				best = i;
		if (best > NE_USL_SITES || tab[best].us < 20000)
			break;
		done[best] = 1;
		lr_log("usb:   %05x x%u = %u ms, cut %u ms\n", tab[best].site, tab[best].n, tab[best].us / 1000,
			tab[best].cut / 1000);
	}
}
