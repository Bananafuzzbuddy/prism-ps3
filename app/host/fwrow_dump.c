/* 0.98: write every firmware row's fw_row.bin, made by the app's own writer (fwrow_core.c), into a folder as
 * row_NN.bin, for the XMB modules' PC stand-ins (re/work/bt_fixb_fe/rel_fw/emu_btfix.py). bash host/fwrow_dump.sh <folder> */
#include <stdio.h>
#include "fwrow.h"

int main(int argc, char **argv)
{
	static unsigned char b[FW_ROW_FILE_MAX];
	char p[1024];
	int i, n;
	FILE *f;

	if (argc != 2)
		return 2;
	for (i = 0; i < fw_row_count(); i++)
	{
		n = fw_row_file(fw_row_at(i), b, (int)sizeof b);
		if (n <= 0)
			return 3;
		snprintf(p, sizeof p, "%s/row_%02d.bin", argv[1], i);
		f = fopen(p, "wb");
		if (!f || fwrite(b, 1, (size_t)n, f) != (size_t)n || fclose(f))
			return 4;
		printf("row_%02d.bin %d bytes, %d guards: %s\n", i, n, fw_row_at(i)->n_guard, fw_row_at(i)->what);
	}
	printf("wrote %d rows\n", i);
	return 0;
}
