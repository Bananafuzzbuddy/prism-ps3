/* 0.97 test 13: see usbhs.h */
#include <stdio.h>
#include "usbhs.h"

static int hs = -1;

int usbhs_on(void)
{
	if (hs < 0)
	{
		FILE *f = fopen(USBHS_FILE, "rb");

		hs = f != NULL;
		if (f)
			fclose(f);
	}
	return hs;
}

int usbhs_set(int on)
{
	FILE *f;

	hs = on != 0;
	if (!on)
	{
		remove(USBHS_FILE);
		f = fopen(USBHS_FILE, "rb");
		if (f)
		{
			fclose(f);
			return -1;
		}
		return 0;
	}
	f = fopen(USBHS_FILE, "wb");
	if (!f)
		return -1;
	fputs("on\n", f);
	return fclose(f) == 0 ? 0 : -1;
}
