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
#include "ne_keep.h"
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

static int remove_core(char *msg, int n);	/* below; 0.94 Update calls it (the kept keys stay: ne_keep.h) */

/* the next update (Bananafuzzbuddy 12-24): the Install box's "keep the keys on this console" (settings.c), for ONE Install */
static int keep_want = 1;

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

/* 0.99, for ne_prism_exact: 1 = Prism's record is good (it gave the pins ne_state just judged the flash file by), the
 * package's patch file reads and is good, and the record names that patch's target. Everything else: 0. Reads only. */
static int own_exact(void)
{
	unsigned char *t = NULL, *patch = NULL;
	unsigned long long n = 0, pn = 0;
	char have[41], want[41], a[65], b[65];
	int ex = 0;

	if (!own_mode() || !p_exists(NE_OWN_RECORD))
		return 0;
	if (!p_read(NE_OWN_RECORD, &t, &n) && !p_read(NE_SRC_PATCH, &patch, &pn)
	    && !ne_own_record_parse((const char *)t, (size_t)n, a, b)	/* else pins_refresh took the BUILD's pins */
	    && !strcmp(b, own_current)					/* the record pins_refresh judged the flash file by */
	    && !ne_own_patch_target_hex(patch, (size_t)pn, want)
	    && !ne_own_record_target((const char *)t, (size_t)n, have))
		ex = !strcmp(have, want);
	free(t);
	free(patch);
	return ex;
}

static int exact_now;	/* set by every ne_prism_state() */

int ne_prism_exact(void)
{
	return exact_now;
}


int ne_prism_state(void)
{
	int k;

	exact_now = 0;	/* never an answer left over from an earlier look */
	pins_refresh();
	k = ne_state(&ops);
	/* 0.99: judged HERE, on ne_state's own answer: the bench pin below and a build's pin never make it exact */
	/* Installed must have been judged on the RECORD's pins: when pins_refresh could not read the record (one failed
	 * read), k is about the build's pins and says nothing about the record own_exact reads a moment later */
	exact_now = k == NE_INSTALLED && ne_pins.current == own_current && own_exact();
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

/* 1 = an error of ne_own_prepare that says "these keys are not right" */
static int keys_fault(int r)
{
	return r == NEO_KEYS || r == NEO_DECRYPT;
}

#define MSG_STICK	"Put the USB stick with PRISM_KEYS (scetool's keys + ldr_curves) in a port. Nothing changed"
#define MSG_KEPT_BAD	"The keys kept on this console could not be used: put the PRISM_KEYS stick in a port. Nothing changed"

/* Update only, BEFORE the older netemu comes out: the keys and the patch must make the new file from Prism's copy of the
 * original (the file the Remove puts back). Until the next update an Update with wrong keys removed the older netemu,
 * then failed and said "Nothing changed". 0 = they do; msg holds why not. No copy: 0, the Remove says so itself. */
static int own_dry(const ne_keys_t *K, char *msg, int n)
{
	unsigned char *stock = NULL, *patch = NULL, *cand = NULL;
	unsigned long long sn = 0, pn = 0;
	size_t on = 0;
	char sh[65], line[400];
	int r;

	if (p_read(NE_BACKUP, &stock, &sn))
		return 0;
	hexsum(stock, sn, sh);
	if (strcmp(sh, own_stock) || p_read(NE_SRC_PATCH, &patch, &pn))
	{
		free(stock);
		free(patch);
		return 0;	/* not the recorded original, or no patch: the steps after this one refuse with their own words */
	}
	r = ne_own_prepare(stock, (size_t)sn, (const char *)K->k, (size_t)K->kn, K->c, (size_t)K->cn, patch, (size_t)pn,
			   &cand, &on, msg, n);
	free(stock);
	free(patch);
	free(cand);
	snprintf(line, sizeof line, "own patch: Update: check before the older netemu comes out: prepare %d: %s", r, msg);
	p_log(line);
	if (r && K->from == NE_KEYS_KEPT && keys_fault(r))
		snprintf(msg, n, MSG_KEPT_BAD);
	return r ? -21 : 0;
}

/* option A: make this console's own patched netemu in memory, record it, then the verified swap (ne_install) */
static int own_install(char *msg, int n)
{
	unsigned char *stock = NULL, *patch = NULL, *cand = NULL;
	unsigned long long sn = 0, pn = 0;
	ne_keys_t K;
	size_t on = 0;
	char sh[65], ch[65], tg[41], rec[256], line[400];
	const int keep = keep_want;
	int r, kr;

	keep_want = 1;	/* one Install long */
	memset(&K, 0, sizeof K);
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
		if (ne_keys_get(&ops, &K) == NE_KEYS_NONE)
		{
			snprintf(msg, n, MSG_STICK);
			return -20;
		}
		r = own_dry(&K, msg, n);
		if (r)
		{
			ne_keys_wipe(&K);
			return r;
		}
		/* K is HELD from here to the install below: the keys that passed the check are the keys
		 * that install, also when the stick is pulled in between */
		p_log("own patch: Update: the older Prism netemu comes out first");
		r = remove_core(msg, n);
		if (r < 0)
		{
			ne_keys_wipe(&K);
			return r;
		}
		pins_refresh();	/* ne_remove checked the original back by its sha256; the patch's base check runs again below */
	}
	if (p_read(NE_SRC_PATCH, &patch, &pn))
	{
		ne_keys_wipe(&K);
		snprintf(msg, n, "Prism's netemu patch file is missing: reinstall the Prism .pkg. Nothing changed");
		return -1;
	}
	if (p_read(NE_FLASH, &stock, &sn))
	{
		ne_keys_wipe(&K);
		free(patch);
		snprintf(msg, n, "The netemu file is missing from flash: reinstall the CFW. Nothing changed");
		return -2;
	}
	if (K.from == NE_KEYS_NONE && ne_keys_get(&ops, &K) == NE_KEYS_NONE)	/* an Update holds them already */
	{
		free(patch);
		free(stock);
		snprintf(msg, n, MSG_STICK);
		return -20;
	}
	p_log(K.from == NE_KEYS_KEPT ? "own patch: keys read from the copy kept on this console (not logged)"
		: "own patch: keys read from a USB stick (not logged)");
	if (ne_own_patch_target_hex(patch, (size_t)pn, tg))
		tg[0] = 0;	/* ne_own_prepare refuses a bad patch below */
	r = ne_own_prepare(stock, (size_t)sn, (const char *)K.k, (size_t)K.kn, K.c, (size_t)K.cn, patch, (size_t)pn,
			   &cand, &on, msg, n);
	free(patch);
	snprintf(line, sizeof line, "own patch: prepare %d: %s", r, msg);
	p_log(line);
	if (r)
	{
		if (K.from == NE_KEYS_KEPT && keys_fault(r))
			snprintf(msg, n, MSG_KEPT_BAD);
		ne_keys_wipe(&K);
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
		ne_keys_wipe(&K);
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
		ne_keys_wipe(&K);
		sysFsUnlink(NE_OWN_RECORD ".new");
		pins_refresh();
		return r;
	}
	sysFsUnlink(NE_OWN_RECORD);
	if (p_rename(NE_OWN_RECORD ".new", NE_OWN_RECORD))
		p_log("own patch: could not put the record in place (Remove may not recognise the file)");
	/* the keys WORKED: now, and only now, they may be kept (or the kept copy deleted): ne_keep.h */
	kr = ne_keep_after(&ops, &K, keep);
	ne_keys_wipe(&K);
	if (kr == 1)
		snprintf(msg, n, "PS2 netemu installed. The keys are kept on this console for later updates");
	else if (kr == 2)
		snprintf(msg, n, "PS2 netemu installed. The keys kept on this console were deleted");
	else if (kr == -2)
		snprintf(msg, n, "PS2 netemu installed. The keys kept here could not be deleted (" NE_KEEP_DIR ")");
	else if (kr < 0)
		snprintf(msg, n, "PS2 netemu installed. The keys could not be kept: keep the stick for updates");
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

static int remove_core(char *msg, int n)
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

/* the player's Remove: the original is back, and Prism's kept copy of the keys goes too (ne_keep.h) */
int ne_prism_remove(char *msg, int n)
{
	int r = remove_core(msg, n);

	if (r >= 0)
	{
		/* whatever is there, also files a stop left half-made */
		const int f = ne_keep_forget(&ops);

		if (f > 0)
		{
			p_log("keys: the copy kept on this console was deleted with the Remove");
			snprintf(msg, n, "The original netemu is back. The keys kept on this console were deleted");
		}
		else if (f < 0)
			snprintf(msg, n, "The original netemu is back. The keys kept here could not be deleted (" NE_KEEP_DIR ")");
	}
	return r;
}

/* The kept keys alone, no flash write (without this they could only go with a Remove or at the next
 * Update). The netemu stays as it is; the next Update asks for the stick. */
int ne_prism_keys_forget(char *msg, int n)
{
	const int f = ne_keep_forget(&ops);

	if (f > 0)
	{
		p_log("keys: the copy kept on this console was deleted (the player's choice, SETTINGS)");
		snprintf(msg, n, "The kept keys were deleted. The next Update needs the PRISM_KEYS stick");
	}
	else if (f < 0)
		snprintf(msg, n, "The keys kept here could not be deleted (" NE_KEEP_DIR ")");
	else
		snprintf(msg, n, "No keys are kept on this console");
	return f;
}

int ne_prism_keys_kept(void)
{
	return own_mode() && ne_keep_have(&ops);
}

void ne_prism_keep_set(int keep)
{
	keep_want = keep != 0;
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
