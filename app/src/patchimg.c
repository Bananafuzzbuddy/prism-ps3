/* See patchimg.h. */
#ifdef PRISM_PATCH_APPLY
#include <string.h>
#include "patchimg.h"
#include "storage.h"
#include "lr.h"
#include "usbps2.h"
#include "cardcheck.h"

int lr_fs_open_exfat(const char *path, u64 *size);	/* lr_fs.c, LR_APP (as games.c) */

int img_rd(void *ctx, unsigned long long off, unsigned char *buf, unsigned len)
{
	img_t *m = (img_t *)ctx;
	u64 got = 0;

	if (m->raw)
		return lr_file_read(off, buf, len) ? -1 : 0;
	return ps2p_pread(&m->p, off, buf, len, &got) || got != len ? -1 : 0;
}

static int usb_raw(const game_t *g)
{
	return g->exfat && g->where >= 3 && g->where <= 10;
}

/* 0 = open (a card or an exFAT USB drive through the card reader, else a file the console mounts) */
int img_open(img_t *m, const game_t *g)
{
	u64 size = 0;
	int r;

	memset(m, 0, sizeof *m);
	if (g->where != 1 && !usb_raw(g))
		return ps2p_open(&m->p, g->path);
	m->raw = 1;
	lr_fs_forget();
	{
		const char *rel = usb_raw(g) ? usbps2_rel(g->path) : g->path;

		if (!rel)
			return -1;
		r = fsport_attach(usb_raw(g) ? game_raw_dev(g) : slot_storage(g->slot));
		if (r == 0)
			r = lr_fs_mount();
		if (r == 0)
			r = usb_raw(g) ? lr_fs_open_exfat(rel, &size) : lr_fs_open(rel, &size);
	}
	if (r || !size)
	{
		fsport_detach();
		lr_fs_forget();
		return r ? r : -1;
	}
	return 0;
}

void img_close(img_t *m)
{
	if (m->raw)
	{
		fsport_detach();
		lr_fs_forget();
	}
	else
		ps2p_close(&m->p);
}
#endif
