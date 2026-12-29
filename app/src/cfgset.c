/* 0.99: see cfgset.h */
#include <stdio.h>
#include <sys/file.h>
#include "cfgset.h"

static int off = -1;

int cfg_apply_on(void)
{
	if (off < 0)
	{
		FILE *f = fopen(CFGSET_OFF, "rb");

		off = f != NULL;
		if (f)
			fclose(f);
	}
	return !off;
}

int cfg_apply_set(int on)
{
	FILE *f;

	off = !on;
	if (on)
	{
		remove(CFGSET_OFF);
		f = fopen(CFGSET_OFF, "rb");
		if (f)
		{
			fclose(f);
			return -1;
		}
		return 0;
	}
	f = fopen(CFGSET_OFF, "wb");
	if (!f)
		return -1;
	fputs("off\n", f);
	return fclose(f) == 0 ? 0 : -1;
}

int cfg_pack_there(void)
{
	sysFSStat st;

	return sysFsStat(CFGSET_PACK, &st) == 0;
}
