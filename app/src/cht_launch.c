/* The netemu cheats/patches launch file, I/O-discipline core. See cht_launch.h. Plain C; host/cht_launch_test.c. */
#include "cht_launch.h"
#include <stdio.h>
#include <string.h>

unsigned cl_hash(const char *p, int n)
{
	unsigned h = 2166136261u;
	int i;

	for (i = 0; i < n; i++)
	{
		h ^= (unsigned char)p[i];
		h *= 16777619u;
	}
	return h;
}

/* the whole file into buf; its length, -1 = can't open, -2 = bigger than cap */
static int slurp(const char *p, char *buf, int cap)
{
	FILE *f = fopen(p, "rb");
	int n;

	if (!f)
		return -1;
	n = (int)fread(buf, 1, (size_t)cap, f);
	if (n == cap && fgetc(f) != EOF)
		n = -2;
	fclose(f);
	return n;
}

int cht_launch_place(const cl_ops *o, const char *path, const char *body, int len, cl_rec *rec)
{
	static char back[CL_MAX];	/* one netemu start at a time: a static read-back buffer keeps it off the stack */
	char tmp[320];
	FILE *f;
	int got;

	if (rec)
	{
		rec->wrote = 0;
		rec->size = 0;
		rec->hash = 0;
	}

	/* ALWAYS remove the old file first, even when nothing is picked, so a stale file never applies */
	if (o->unlink(path))
		return CL_E_RM;

	if (len == 0)
		return 0;		/* nothing wanted; the old file is gone */
	if (len < 0 || len > CL_MAX)
		return CL_E_SIZE;

	snprintf(tmp, sizeof tmp, "%s.new", path);
	f = fopen(tmp, "wb");
	if (!f)
		return CL_E_WRITE;
	if ((int)fwrite(body, 1, (size_t)len, f) != len)
	{
		fclose(f);
		o->unlink(tmp);
		return CL_E_WRITE;
	}
	if (fclose(f) != 0)
	{
		o->unlink(tmp);
		return CL_E_WRITE;
	}

	if (o->written)
		o->written(tmp);

	got = slurp(tmp, back, CL_MAX);
	if (got != len || memcmp(back, body, (size_t)len))
	{
		o->unlink(tmp);
		return CL_E_BACK;
	}

	if (o->rename(tmp, path))
	{
		o->unlink(tmp);
		return CL_E_RENAME;
	}

	if (rec)
	{
		rec->wrote = 1;
		rec->size = len;
		rec->hash = cl_hash(body, len);
	}
	return 1;
}
