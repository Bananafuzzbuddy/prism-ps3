/* 12-13: bt_ctl_list on a real xRegistry.sys against a real ps2bootparam.dat (entry i's BD_ADDR_T at 4 + 0x218 * i,
 * as the E01's own files show) and, optionally, a capture (prism_block.bin, list at file +0xA8). Verdicts only: no
 * address or key is printed.   bt_ctl_check <xRegistry.sys> <ps2bootparam.dat> [prism_block.bin] */
#include <stdio.h>
#include <string.h>
#include "bt_key.h"

static unsigned char reg[0x80000], bp[0x10000], cap[0x1000];
static size_t rd(const char *p, unsigned char *b, size_t m) { FILE *f = fopen(p, "rb"); size_t n = f ? fread(b, 1, m, f) : 0; if (f) fclose(f); return n; }

int main(int argc, char **argv)
{
	unsigned char l[BT_CTL_BYTES];
	static const unsigned char z[8];
	size_t rn, bn;
	int u, i, same = 0, diff = 0, bpu = 0, appended = 0;

	if (argc < 3 || !(rn = rd(argv[1], reg, sizeof reg)) || !(bn = rd(argv[2], bp, sizeof bp)))
		return printf("BROKEN: inputs\n"), 2;
	u = bt_ctl_list(reg, rn, l);
	for (i = 0; i < BT_CTL_SLOTS; i++)
	{
		const unsigned char *e = 4 + 0x218 * (size_t)i + 8 <= bn ? bp + 4 + 0x218 * i : z;

		bpu += memcmp(e, z, 8) != 0;
		if (!memcmp(l + 8 * i, e, 8))
			same++;
		else if (!memcmp(e, z, 8) && i >= bpu)
		{
			appended++;	/* a paired DS4 with no controllerN, in a slot the bootparam leaves empty: expected */
			printf("slot %2d: list set (a paired DS4 the XMB has not listed yet), bootparam empty: expected\n", i);
		}
		else
		{
			diff++;
			printf("slot %2d: list %s, bootparam %s: DIFFERENT\n", i, memcmp(l + 8 * i, z, 8) ? "set" : "empty", memcmp(e, z, 8) ? "set" : "empty");
		}
	}
	printf("rebuilt list: %d used; bootparam: %d used; %d/16 slots equal, %d appended\n", u, bpu, same, appended);
	if (argc > 3 && rd(argv[3], cap, sizeof cap) == sizeof cap)
	{
		int cs = 0;

		for (i = 0; i < BT_CTL_SLOTS; i++)
			cs += !memcmp(l + 8 * i, cap + 0xA8 + 8 * i, 8);
		printf("capture: %d/16 slots equal to the rebuilt list\n", cs);
	}
	memset(reg, 0, sizeof reg);
	return diff ? 1 : 0;
}
