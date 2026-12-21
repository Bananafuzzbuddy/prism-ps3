/* Prism on non-BC consoles: the NE netemu on the console (ne_prism.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ppu-lv2.h>
#include <lv2/sysfs.h>
#include "ne_prism.h"
#include "ne_install.h"
#include "ne_cfg.h"
#include "ne_pins.h"
#include "webman.h"
#include "ne_own.h"
#include "sha256.h"

static const char *const ne_older[] = { NE_PIN_NE16, NE_PIN_NE17, NE_PIN_NE18, NULL };	/* bench builds, and ne18 (test pkgs only) */
/* option A (ne_own.h): after an own-patch Install, the record on the hard disk names this console's stock file and the
 * file Prism made from it; they replace the build's pins (a re-signed SELF differs on every console and every run) */
static char own_stock[65], own_current[65];
static ne_pins_t ne_pins = { NE_PIN_STOCK, NE_PIN_CURRENT, ne_older };

static int p_read(const char *path, unsigned char **d, unsigned long long *n)
{
	sysFSStat st;
	s32 fd;
	u64 got = 0, at = 0;

	*d = NULL;
	if (sysFsStat(path, &st) != 0)
		return -1;
	*d = malloc(st.st_size ? st.st_size : 1);
	if (!*d)
		return -1;
	if (sysFsOpen(path, SYS_O_RDONLY, &fd, NULL, 0) != 0)
	{
		free(*d);
		*d = NULL;
		return -1;
	}
	while (at < (u64)st.st_size)
	{
		if (sysFsRead(fd, *d + at, (u64)st.st_size - at, &got) != 0 || got == 0)
			break;
		at += got;
	}
	sysFsClose(fd);
	if (at != (u64)st.st_size)
	{
		free(*d);
		*d = NULL;
		return -1;
	}
	*n = at;
	return 0;
}

static int p_write(const char *path, const unsigned char *d, unsigned long long n)
{
	s32 fd;
	u64 w = 0, at = 0;

	if (sysFsOpen(path, SYS_O_WRONLY | SYS_O_CREAT | SYS_O_TRUNC, &fd, NULL, 0) != 0)
		return -1;
	while (at < n)
	{
		if (sysFsWrite(fd, d + at, n - at, &w) != 0 || w == 0)
			break;
		at += w;
	}
	sysFsClose(fd);
	return at == n ? 0 : -1;
}

/* lv2 sys_fs_rename (syscall 812: Mamba lv2/include/lv2/syscall.h SYS_CELLFSRENAME); PSL1GHT has no wrapper */
static s32 sc_rename(const char *a, const char *b)
{
	lv2syscall2(812, (u64)(unsigned long)a, (u64)(unsigned long)b);
	return_to_user_prog(s32);
}

static int p_rename(const char *a, const char *b)
{
	return sc_rename(a, b) == 0 ? 0 : -1;
}

static int p_unlink(const char *p)
{
	return sysFsUnlink(p) == 0 ? 0 : -1;
}

static int p_exists(const char *p)
{
	sysFSStat st;

	return sysFsStat(p, &st) == 0;
}

static int p_mkdir(const char *p)
{
	if (p_exists(p))
		return 0;
	return sysFsMkdir(p, 0777) == 0 ? 0 : -1;
}

/* webMAN mounts the flash partition writable at /dev_blind (lr/netemu/tools/ne_bench.py, on the E01 and the slim) */
static int p_blind(int on)
{
	char resp[256];
	int i;

	if (wm_get(on ? "/dev_blind?1" : "/dev_blind?0", resp, sizeof resp) != 200)
		return -1;
	if (!on)
		return 0;
	for (i = 0; i < 20 && !p_exists("/dev_blind/ps2emu"); i++)
		usleep(100000);
	return p_exists("/dev_blind/ps2emu") ? 0 : -1;
}

static void p_log(const char *line)
{
	FILE *f = fopen(NE_INSTALL_LOG, "a");

	if (f)
	{
		fprintf(f, "%s\n", line);
		fclose(f);
	}
}

static const ne_ops_t ops = { &ne_pins, p_read, p_write, p_rename, p_unlink, p_exists, p_mkdir, p_blind, p_log };

int ne_prism_remove(char *msg, int n);	/* below; 0.94 Update calls it */

static int own_mode(void)
{
	/* the patch file wins: a pkg install leaves an older test build's ps2_netemu_ne.self behind (slim, 12-05) */
	return p_exists(NE_SRC_PATCH);
}

/* the record's pins when there is a good record, else the build's */
static void pins_refresh(void)
{
	unsigned char *t = NULL;
	unsigned long long n = 0;

	ne_pins.stock = NE_PIN_STOCK;
	ne_pins.current = NE_PIN_CURRENT;
	if (p_exists(NE_OWN_RECORD) && !p_read(NE_OWN_RECORD, &t, &n)
	    && !ne_own_record_parse((const char *)t, (size_t)n, own_stock, own_current))
	{
		ne_pins.stock = own_stock;
		ne_pins.current = own_current;
	}
	free(t);
}

/* 0.94: 1 = the own-patched netemu in flash was made from a DIFFERENT .nepatch than the one this Prism carries (its record
 * names another target ELF, or none: 0.91-0.93 wrote no target line). The flash file is still Prism's (ne_state says
 * INSTALLED by the record's sha256), so Remove works as before; Update removes it and installs this one (own_install). */
static int own_stale(void)
{
	unsigned char *t = NULL, *patch = NULL;
	unsigned long long n = 0, pn = 0;
	char have[41], want[41];
	int stale = 0;

	if (!own_mode() || !p_exists(NE_OWN_RECORD))
		return 0;
	if (p_read(NE_OWN_RECORD, &t, &n) || p_read(NE_SRC_PATCH, &patch, &pn))
		stale = 0;	/* unreadable: say nothing new (Install reports the missing file itself) */
	else if (ne_own_patch_target_hex(patch, (size_t)pn, want))
		stale = 0;	/* a bad patch file: Install refuses it with its own message */
	else
		stale = ne_own_record_target((const char *)t, (size_t)n, have) || strcmp(have, want);
	free(t);
	free(patch);
	return stale;
}


int ne_prism_state(void)
{
	int k;

	pins_refresh();
	k = ne_state(&ops);
	if (k == NE_INSTALLED && own_stale())
		k = NE_OLDER;	/* 0.94: "Update netemu"; PS2 starts wait for it (ne_route) */
	/* own-patch build, nothing installed yet: any netemu file is a candidate; the Install decides by its ELF */
	if (k == NE_UNKNOWN && own_mode() && !p_exists(NE_OWN_RECORD))
		k = NE_STOCK;
	return k;
}

int ne_ship_seen;	/* 0.90 */

int ne_prism_shipped(void)
{
	return p_exists(NE_SRC_SELF) || p_exists(NE_SRC_PATCH);
}

static void hexsum(const unsigned char *d, unsigned long long n, char h[65])
{
	sha256_t s;
	unsigned char b[32];

	sha256_init(&s);
	sha256_add(&s, d, n);
	sha256_end(&s, b);
	sha256_hex(b, h);
}

/* the user's scetool keys + ldr_curves from PRISM_KEYS on the first USB drive that has both. 0 = read. */
static int keys_read(unsigned char **k, unsigned long long *kn, unsigned char **c, unsigned long long *cn)
{
	char a[64], b[64];
	int i;

	*k = *c = NULL;
	for (i = 0; i < 8; i++)
	{
		snprintf(a, sizeof a, "/dev_usb%03d/PRISM_KEYS/keys", i);
		snprintf(b, sizeof b, "/dev_usb%03d/PRISM_KEYS/ldr_curves", i);
		if (!p_exists(a) || !p_exists(b))
			continue;
		if (!p_read(a, k, kn) && !p_read(b, c, cn))
			return 0;
		if (*k)
			memset(*k, 0, (size_t)*kn);
		free(*k);
		free(*c);
		*k = *c = NULL;
		return -1;
	}
	return -1;
}

/* option A: make this console's own patched netemu in memory, record it, then the verified swap (ne_install) */
static int own_install(char *msg, int n)
{
	unsigned char *stock = NULL, *keys = NULL, *curves = NULL, *patch = NULL, *cand = NULL;
	unsigned long long sn = 0, kn = 0, cn = 0, pn = 0;
	size_t on = 0;
	char sh[65], ch[65], tg[41], rec[256], line[400];
	int r;

	if (p_exists(NE_OWN_RECORD) && ne_state(&ops) == NE_INSTALLED)
	{
		if (!own_stale())
		{
			snprintf(msg, n, "PS2 netemu is already installed");
			return 0;
		}
		/* 0.94 Update: an older Prism netemu (another .nepatch). The patch is made from the STOCK file, so the old one
		 * comes out first (the same Remove as the row's), then the install below. Everything the install needs is
		 * checked BEFORE the Remove, so a missing stick or patch leaves the older netemu working. */
		if (!p_exists(NE_SRC_PATCH))
		{
			snprintf(msg, n, "Prism's netemu patch file is missing: reinstall the Prism .pkg. Nothing changed");
			return -1;
		}
		if (keys_read(&keys, &kn, &curves, &cn))
		{
			snprintf(msg, n, "Put the USB stick with PRISM_KEYS (scetool's keys + ldr_curves) in a port. Nothing changed");
			return -20;
		}
		memset(keys, 0, (size_t)kn);
		memset(curves, 0, (size_t)cn);
		free(keys);
		free(curves);
		keys = curves = NULL;
		p_log("own patch: Update: the older Prism netemu comes out first");
		r = ne_prism_remove(msg, n);
		if (r < 0)
			return r;
		pins_refresh();	/* ne_remove checked the original back by its sha256; the patch's base check runs again below */
	}
	if (p_read(NE_SRC_PATCH, &patch, &pn))
	{
		snprintf(msg, n, "Prism's netemu patch file is missing: reinstall the Prism .pkg. Nothing changed");
		return -1;
	}
	if (p_read(NE_FLASH, &stock, &sn))
	{
		free(patch);
		snprintf(msg, n, "The netemu file is missing from flash: reinstall the CFW. Nothing changed");
		return -2;
	}
	if (keys_read(&keys, &kn, &curves, &cn))
	{
		free(patch);
		free(stock);
		snprintf(msg, n, "Put the USB stick with PRISM_KEYS (scetool's keys + ldr_curves) in a port. Nothing changed");
		return -20;
	}
	p_log("own patch: keys read from a USB stick (not copied, not logged)");
	if (ne_own_patch_target_hex(patch, (size_t)pn, tg))
		tg[0] = 0;	/* ne_own_prepare refuses a bad patch below */
	r = ne_own_prepare(stock, (size_t)sn, (const char *)keys, (size_t)kn, curves, (size_t)cn, patch, (size_t)pn,
			   &cand, &on, msg, n);
	memset(keys, 0, (size_t)kn);
	memset(curves, 0, (size_t)cn);
	free(keys);
	free(curves);
	free(patch);
	snprintf(line, sizeof line, "own patch: prepare %d: %s", r, msg);
	p_log(line);
	if (r)
	{
		free(stock);
		return -21;
	}
	hexsum(stock, sn, sh);
	hexsum(cand, on, ch);
	free(stock);
	snprintf(line, sizeof line, "own patch: stock sha256 %.16s, new sha256 %.16s, %u bytes", sh, ch, (unsigned)on);
	p_log(line);
	if (p_mkdir(NE_BACKUP_DIR) || ne_own_record_format(rec, sizeof rec, sh, ch, tg[0] ? tg : NULL)
	    || p_write(NE_OWN_RECORD ".new", (const unsigned char *)rec, strlen(rec)))
	{
		free(cand);
		snprintf(msg, n, "Could not write Prism's record on the hard disk. Nothing changed");
		return -22;
	}
	/* the pins for this swap: ne_install keeps the stock file as the backup only if the pins call it stock */
	memcpy(own_stock, sh, 65);
	memcpy(own_current, ch, 65);
	ne_pins.stock = own_stock;
	ne_pins.current = own_current;
	r = ne_install(&ops, cand, on, msg, n);
	free(cand);
	if (r < 0)
	{
		sysFsUnlink(NE_OWN_RECORD ".new");
		pins_refresh();
		return r;
	}
	sysFsUnlink(NE_OWN_RECORD);
	if (p_rename(NE_OWN_RECORD ".new", NE_OWN_RECORD))
		p_log("own patch: could not put the record in place (Remove may not recognise the file)");
	return r;
}

/* src to dst unless dst already holds the same bytes; 0 = dst holds them */
static int copy_same(const char *src, const char *dst)
{
	unsigned char *a = NULL, *b = NULL;
	unsigned long long an = 0, bn = 0;
	int r = -1;

	if (p_read(src, &a, &an))
		return -1;
	if (!p_read(dst, &b, &bn) && bn == an && !memcmp(a, b, an))
		r = 0;
	else if (!p_write(dst, a, an))
	{
		free(b);
		b = NULL;
		r = !p_read(dst, &b, &bn) && bn == an && !memcmp(a, b, an) ? 0 : -1;
	}
	free(a);
	free(b);
	return r;
}

/* 12-14: an app update brings new game patches, but only Install copied them. So at every start, a console with an NE
 * netemu in flash gets this Prism's patch file (hand edits of the /tmp copy are replaced). */
void ne_prism_refresh_patches(void)
{
	const int k = ne_prism_state();

	if ((k != NE_INSTALLED && k != NE_OLDER) || !p_exists(NE_SRC_CHT))
		return;
	if (copy_same(NE_SRC_CHT, NE_CHT))
		p_log("could not copy the patches to " NE_CHT);
}

int ne_prism_install(char *msg, int n)
{
	unsigned char *self = NULL;
	unsigned long long sn = 0;
	int r, bad = 0;
	char m2[200];

	p_log("--- Prism: Install PS2 netemu");
	pins_refresh();
	if (own_mode())
	{
		r = own_install(msg, n);
		if (r < 0)
			return r;
	}
	else
	{
		if (p_read(NE_SRC_SELF, &self, &sn))
		{
			snprintf(msg, n, "PS2 netemu is not in this version of Prism: nothing was written.");	/* 0.90: none is shipped */
			return -1;
		}
		r = ne_install(&ops, self, sn, msg, n);
		free(self);
		if (r < 0)
			return r;
	}
	/* what netemu starts need on the hard disk: the stand-in disc a USB game is served through, and the patches */
	sysFsUnlink(NE_BENCH_MARK);	/* 12-03: and no bench marker (ne_install.h) */
	sysFsMkdir("/dev_hdd0/PS2ISO", 0777);
	if (copy_same(NE_SRC_CARRIER, NE_CARRIER))
		bad = 1, p_log("could not copy the launcher image to " NE_CARRIER);
	if (copy_same(NE_SRC_CHT, NE_CHT))
		bad = 1, p_log("could not copy the patches to " NE_CHT);
	if (bad)
	{
		snprintf(m2, sizeof m2, "%s, but a file it needs could not be copied to the hard disk (prism_ne_install.log)", msg);
		snprintf(msg, n, "%s", m2);
	}
	return r;
}

int ne_prism_remove(char *msg, int n)
{
	int r;

	p_log("--- Prism: Remove PS2 netemu");
	pins_refresh();
	r = ne_remove(&ops, msg, n);
	if (r >= 0)
	{
		sysFsUnlink(NE_CFG_FILE);	/* nothing left for the module (it reads no cfg on stock netemu anyway) */
		sysFsUnlink(NE_OWN_RECORD);	/* option A: the stock file is back (its backup stays) */
	}
	return r;
}

int ne_prism_recover(char *msg, int n)
{
	pins_refresh();
	return ne_recover(&ops, msg, n);
}

int ne_online_on(void)
{
	return !p_exists(NE_ONLINE_OFF);
}

int ne_online_set(int on)
{
	if (!on)
	{
		FILE *f = fopen(NE_ONLINE_OFF, "w");

		if (!f)
			return -1;
		fputs("1\n", f);
		fclose(f);
		return p_exists(NE_ONLINE_OFF) ? 0 : -1;
	}
	sysFsUnlink(NE_ONLINE_OFF);
	return p_exists(NE_ONLINE_OFF) ? -1 : 0;
}

int ne_ship_own(void)
{
	return own_mode();
}
