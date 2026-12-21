/* 12-19: which firmware row is this console (fwrow.h). One read of /dev_flash/vsh/module/vsh.self per app run, only when a
 * row has its size, then the lookup. NULL = unknown or unreadable: the modules stay off. */
#include <stdio.h>
#include <string.h>
#include <ppu-lv2.h>
#include <lv2/sysfs.h>
#include <sys/file.h>
#include "fwrow.h"
#include "sha256.h"

#define XMB_VSH		"/dev_flash/vsh/module/vsh.self"	/* the same file xmb_face.h pins */
#define FWROW_BIN	"/dev_hdd0/game/PRSM00001/USRDIR/fw_row.bin"
#define FWROW_NEW	FWROW_BIN ".new"

static int done;
static const fw_row_t *cached;

const fw_row_t *fw_row(void)
{
	sysFSStat st;
	FILE *f;
	sha256_t s;
	static unsigned char buf[65536];
	unsigned char d[32];
	char hex[65];
	size_t n;
	unsigned long long tot = 0;
	int i, size_known = 0;

	if (done)
		return cached;
	done = 1;
	cached = NULL;
	if (sysFsStat(XMB_VSH, &st) != 0)
		return NULL;
	for (i = 0; i < fw_row_count(); i++)
		if (fw_row_at(i)->vsh_size == (unsigned long long)st.st_size)
			size_known = 1;
	if (!size_known)
		return NULL;
	f = fopen(XMB_VSH, "rb");
	if (!f)
		return NULL;
	sha256_init(&s);
	while ((n = fread(buf, 1, sizeof buf, f)) > 0)
	{
		sha256_add(&s, buf, n);
		tot += n;
	}
	i = ferror(f);
	fclose(f);
	if (i || tot != (unsigned long long)st.st_size)
		return NULL;
	sha256_end(&s, d);
	sha256_hex(d, hex);
	cached = fw_row_find(tot, hex);
	return cached;
}

int fw_gate(unsigned what) { return fw_allows(fw_row(), what); }

static int slurp(const char *p, unsigned char *b, int max)
{
	FILE *f = fopen(p, "rb");
	int n;

	if (!f)
		return -1;
	n = (int)fread(b, 1, (size_t)max, f);
	fclose(f);
	return n;
}

int fw_row_write(void)
{
	const fw_row_t *r = fw_row();
	unsigned char b[FW_ROW_FILE_MAX], c[FW_ROW_FILE_MAX + 1];
	int n, m;
	FILE *f;

	if (!r)
	{
		sysFSStat st;

		if (sysFsStat(FWROW_BIN, &st) == 0 && sysFsUnlink(FWROW_BIN) != 0)
			return -1;
		return 0;
	}
	n = fw_row_file(r, b, (int)sizeof b);
	if (n < 0)
		return -2;
	m = slurp(FWROW_BIN, c, (int)sizeof c);
	if (m == n && !memcmp(b, c, (size_t)n))
		return 0;	/* already right */
	f = fopen(FWROW_NEW, "wb");
	if (!f)
		return -3;
	if (fwrite(b, 1, (size_t)n, f) != (size_t)n)
	{
		fclose(f);
		sysFsUnlink(FWROW_NEW);
		return -4;
	}
	fclose(f);
	m = slurp(FWROW_NEW, c, (int)sizeof c);
	if (m != n || memcmp(b, c, (size_t)n))
	{
		sysFsUnlink(FWROW_NEW);
		return -5;
	}
	if (sysLv2FsRename(FWROW_NEW, FWROW_BIN) != 0)
	{
		sysFsUnlink(FWROW_NEW);
		return -6;
	}
	return 0;
}
