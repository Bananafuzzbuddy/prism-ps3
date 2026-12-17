/* 12-16: a PS2 image that may be in parts (ps2parts.h). Read only. */
#include <stdio.h>
#include <string.h>
#include <lv2/sysfs.h>
#include "ps2parts.h"

int ps2p_first(const char *name, char *out, int n)
{
	size_t l = name ? strlen(name) : 0, i;
	char e[7];

	if (l < 7 || name[0] == '.' || (int)(l - 2) >= n)
		return 0;
	for (i = 0; i < 6; i++)
		e[i] = name[l - 6 + i] >= 'A' && name[l - 6 + i] <= 'Z' ? (char)(name[l - 6 + i] + 32) : name[l - 6 + i];
	e[6] = 0;
	if (strcmp(e, ".iso.0") && strcmp(e, ".bin.0"))
		return 0;
	memcpy(out, name, l - 2);
	out[l - 2] = 0;
	return 1;
}

static void part_name(char *o, int n, const char *path, int k, int parts)
{
	if (parts)
		snprintf(o, n, "%s.%d", path, k);
	else
		snprintf(o, n, "%s", path);
}

static int measure_set(ps2p_t *f, const char *path)
{
	char p[280];
	sysFSStat st;
	int k;

	memset(f, 0, sizeof *f);
	f->cur = f->fd = -1;
	if (!path || strlen(path) >= sizeof f->path)
		return -1;
	strcpy(f->path, path);
	if (sysFsStat(path, &st) == 0 && (st.st_mode & 0170000) != 0040000)
	{
		f->size = f->part[0] = st.st_size;
		return 0;
	}
	for (k = 0; ; k++)
	{
		part_name(p, sizeof p, path, k, 1);
		if (sysFsStat(p, &st) != 0)
			break;
		if (k == PS2P_MAX || (st.st_mode & 0170000) == 0040000 || !st.st_size || (k && f->part[k - 1] % 2048))
			return -2;
		f->part[k] = st.st_size;
		f->size += st.st_size;
	}
	if (!k)
		return -1;
	part_name(p, sizeof p, path, k + 1, 1);
	if (sysFsStat(p, &st) == 0)
		return -2;		/* part k is missing in the middle */
	f->parts = k;
	return 0;
}

int ps2p_stat(const char *path, u64 *size, int *parts)
{
	ps2p_t f;
	int r = measure_set(&f, path);

	if (size)
		*size = r ? 0 : f.size;
	if (parts)
		*parts = r ? 0 : f.parts;
	return r;
}

void ps2p_close(ps2p_t *f)
{
	if (f->cur >= 0)
		sysFsClose(f->fd);
	f->cur = f->fd = -1;
}

static int use_part(ps2p_t *f, int k)
{
	char p[280];

	if (f->cur == k)
		return 0;
	ps2p_close(f);
	part_name(p, sizeof p, f->path, k, f->parts);
	if (sysFsOpen(p, SYS_O_RDONLY, &f->fd, NULL, 0) != 0)
		return -1;
	f->cur = k;
	f->pos = 0;
	return 0;
}

int ps2p_open(ps2p_t *f, const char *path)
{
	int r = measure_set(f, path);

	return r ? r : use_part(f, 0) ? -3 : 0;
}

int ps2p_pread(ps2p_t *f, u64 off, void *buf, u64 n, u64 *got)
{
	*got = 0;
	while (n && off < f->size)
	{
		u64 in = off, want, g = 0, np = 0;
		int k = 0;

		while (in >= f->part[k])
			in -= f->part[k++];
		want = f->part[k] - in < n ? f->part[k] - in : n;
		if (use_part(f, k))
			return -1;
		if (f->pos != in)
		{
			if (sysFsLseek(f->fd, (s64)in, 0, &np) != 0)
				return -1;
			f->pos = in;
		}
		if (sysFsRead(f->fd, (u8 *)buf + *got, want, &g) != 0 || !g)
			return -1;	/* shorter than it was measured: an error, not an end */
		f->pos += g;
		*got += g;
		off += g;
		n -= g;
	}
	return 0;
}

int ps2p_read(ps2p_t *f, void *buf, u64 n, u64 *got)
{
	int r = ps2p_pread(f, f->at, buf, n, got);

	f->at += *got;
	return r;
}
