/* See opl_bt.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <lv2/sysfs.h>
#include "opl_bt.h"
#include "bt_key.h"

#define REG_MAX	(512 * 1024)	/* xRegistry.sys is 256 KB */

static int exists(const char *p)
{
	sysFSStat st;

	return sysFsStat(p, &st) == 0;
}

int opl_bt_on(void)
{
	return exists(OPL_BT_ON_FILE);
}

int opl_bt_set(int on)
{
	if (!on)
	{
		sysFsUnlink(OPL_BT_ON_FILE);
		sysFsUnlink(BT_KEY_FILE);	/* the keys stay only where the console keeps them */
		return exists(OPL_BT_ON_FILE) ? -1 : 0;
	}
	{
		FILE *f = fopen(OPL_BT_ON_FILE, "w");

		if (f)
		{
			fputs("on\n", f);
			fclose(f);
		}
	}
	return exists(OPL_BT_ON_FILE) ? 0 : -1;
}

/* the whole file into a malloc'd buffer: 0 = read */
static int read_all(const char *p, unsigned char **d, u64 *n)
{
	sysFSStat st;
	s32 fd;
	u64 got = 0, at = 0;

	*d = NULL;
	*n = 0;
	if (sysFsStat(p, &st) != 0 || st.st_size == 0 || st.st_size > REG_MAX)
		return -1;
	if (sysFsOpen(p, SYS_O_RDONLY, &fd, NULL, 0) != 0)
		return -1;
	*d = malloc((size_t)st.st_size);
	while (*d && at < (u64)st.st_size && sysFsRead(fd, *d + at, (u64)st.st_size - at, &got) == 0 && got)
		at += got;
	sysFsClose(fd);
	if (!*d || at != (u64)st.st_size)
	{
		if (*d)
		{
			memset(*d, 0, (size_t)st.st_size);
			free(*d);
		}
		*d = NULL;
		return -1;
	}
	*n = at;
	return 0;
}

static unsigned char ctl[BT_CTL_BYTES];
static int ctl_used = -1;

const unsigned char *opl_bt_ctl(int *used)
{
	if (used)
		*used = ctl_used;
	return ctl_used > 0 ? ctl : NULL;
}

int opl_bt_make_key(void)
{
	unsigned char *reg = NULL, out[BT_KEY_BYTES], back[BT_KEY_BYTES + 1];
	u64 rn = 0;
	int k, found = 0, r = -2, bn;
	FILE *f;

	ctl_used = -1;
	if (read_all(OPL_BT_REG, &reg, &rn))
	{
		sysFsUnlink(BT_KEY_FILE);	/* 0.95 (BT13): a key file left would turn Bluetooth on */
		return -1;
	}
	k = bt_key_make(reg, (size_t)rn, out, sizeof out, &found);
	ctl_used = k > 0 ? bt_ctl_list(reg, (size_t)rn, ctl) : -1;
	memset(reg, 0, (size_t)rn);
	free(reg);
	if (k <= 0)
	{
		sysFsUnlink(BT_KEY_FILE);
		memset(out, 0, sizeof out);
		return k == 0 ? 0 : -1;
	}
	f = fopen(BT_KEY_FILE, "wb");
	if (f)
	{
		const int w = (int)fwrite(out, 1, (size_t)k, f);

		if (fclose(f) == 0 && w == k)
		{
			f = fopen(BT_KEY_FILE, "rb");
			bn = f ? (int)fread(back, 1, sizeof back, f) : -1;
			if (f)
				fclose(f);
			r = bn == k && !memcmp(back, out, (size_t)k) ? out[11] : -2;
		}
	}
	if (r < 0)
	{
		sysFsUnlink(BT_KEY_FILE);
		ctl_used = -1;
	}
	memset(out, 0, sizeof out);
	memset(back, 0, sizeof back);
	return r;
}
