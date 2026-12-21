/* See bt_pads_ps3.h. The registry read is opl_bt.c's (the same file, read only). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <lv2/sysfs.h>
#include "bt_pads.h"
#include "bt_pads_ps3.h"

#define REG_MAX	(512 * 1024)	/* xRegistry.sys is 256 KB */

static int exists(const char *p)
{
	sysFSStat st;

	return sysFsStat(p, &st) == 0;
}

int bt_pads_on(void)
{
	return exists(BT_PADS_ON_FILE);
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

static unsigned char pf[BT_PADS_BYTES], back[BT_PADS_BYTES + 1];

int bt_pads_refresh(void)
{
	unsigned char *reg = NULL;
	u64 rn = 0;
	int len, pads = 0, r = -2, bn;
	FILE *f;

	if (read_all(BT_PADS_REG, &reg, &rn))
	{
		sysFsUnlink(BT_PADS_FILE);	/* no file = netemu does what stock does */
		return -1;
	}
	len = bt_pads_make(reg, (size_t)rn, pf, sizeof pf, &pads);
	memset(reg, 0, (size_t)rn);
	free(reg);
	if (len <= 0)
	{
		sysFsUnlink(BT_PADS_FILE);
		return len == 0 ? 0 : -1;
	}
	/* the same bytes there already: nothing to write (every Prism start comes here) */
	f = fopen(BT_PADS_FILE, "rb");
	bn = f ? (int)fread(back, 1, sizeof back, f) : -1;
	if (f)
		fclose(f);
	if (bn == len && !memcmp(back, pf, (size_t)len))
		r = pads;
	else
	{
		f = fopen(BT_PADS_FILE, "wb");
		if (f)
		{
			const int w = (int)fwrite(pf, 1, (size_t)len, f);

			if (fclose(f) == 0 && w == len)
			{
				f = fopen(BT_PADS_FILE, "rb");
				bn = f ? (int)fread(back, 1, sizeof back, f) : -1;
				if (f)
					fclose(f);
				r = bn == len && !memcmp(back, pf, (size_t)len) ? pads : -2;
			}
		}
		if (r < 0)
			sysFsUnlink(BT_PADS_FILE);	/* half a file is never left */
	}
	memset(pf, 0, sizeof pf);
	memset(back, 0, sizeof back);
	return r;
}

int bt_pads_clear(void)
{
	sysFsUnlink(BT_PADS_FILE);
	return exists(BT_PADS_FILE) ? -1 : 0;
}

int bt_pads_set(int on)
{
	FILE *f;

	if (!on)
	{
		sysFsUnlink(BT_PADS_ON_FILE);
		sysFsUnlink(BT_PADS_FILE);	/* the keys stay only where the console keeps them */
		return exists(BT_PADS_ON_FILE) || exists(BT_PADS_FILE) ? -1 : 0;
	}
	f = fopen(BT_PADS_ON_FILE, "w");
	if (f)
	{
		fputs("on\n", f);
		fclose(f);
	}
	if (!exists(BT_PADS_ON_FILE))
		return -3;
	return bt_pads_refresh();
}
