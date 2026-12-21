/* 12-19: the firmware row lookup, the "is it compiled into the modules" test, and fw_row.bin (fwrow.h). No console calls. */
#include <string.h>
#include "fwrow.h"
#include "fw_rows.h"

static const fw_row_t rows[] = { FW_ROWS };
#define NROWS ((int)(sizeof rows / sizeof rows[0]) - 1)	/* the macro ends in { 0 } */

int fw_row_count(void) { return NROWS; }
const fw_row_t *fw_row_at(int i) { return i >= 0 && i < NROWS ? &rows[i] : NULL; }

static int lc(int c) { return c >= 'A' && c <= 'F' ? c + 32 : c; }

const fw_row_t *fw_row_find(unsigned long long size, const char *sha_hex)
{
	int i, k;

	if (!sha_hex)
		return NULL;
	for (i = 0; i < NROWS; i++)
	{
		if (rows[i].vsh_size != size)
			continue;
		for (k = 0; k < 64 && sha_hex[k] && lc((unsigned char)sha_hex[k]) == lc((unsigned char)rows[i].vsh_sha256[k]); k++)
			;
		if (k == 64 && !sha_hex[64])
			return &rows[i];
	}
	return NULL;
}

int fw_row_compiled(const fw_row_t *r)
{
	const fw_row_t *z = &rows[0];
	int i;

	if (!r)
		return 0;
	if (r->slot_render != z->slot_render || r->mode_at != z->mode_at || r->fade_at != z->fade_at || r->settings_obj != z->settings_obj
	    || r->code_hi != z->code_hi || r->ctl_get != z->ctl_get || r->ctl_set != z->ctl_set || r->ctl_toc != z->ctl_toc)
		return 0;
	if (memcmp(r->ctl_range, z->ctl_range, sizeof r->ctl_range) || memcmp(r->ctl_hash, z->ctl_hash, sizeof r->ctl_hash))
		return 0;
	if (r->n_guard != z->n_guard)
		return 0;
	for (i = 0; i < z->n_guard; i++)
		if (r->guard[i][0] != z->guard[i][0] || r->guard[i][1] != z->guard[i][1])
			return 0;
	return 1;
}

unsigned fw_row_mods(const fw_row_t *r) { return fw_row_compiled(r) ? r->allow : 0; }

int fw_allows(const fw_row_t *r, unsigned what)
{
	return r && fw_row_compiled(r) && (r->allow & what) != 0;
}

u32 fw_crc32(const unsigned char *p, size_t n)
{
	u32 c = 0xFFFFFFFFu;
	size_t i;
	int k;

	for (i = 0; i < n; i++)
	{
		c ^= p[i];
		for (k = 0; k < 8; k++)
			c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
	}
	return ~c;
}

static unsigned char *put32(unsigned char *p, u32 v) { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; return p + 4; }
static u32 get32(const unsigned char *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }

int fw_row_file(const fw_row_t *r, unsigned char *out, int n)
{
	unsigned char *p = out;
	int i, k;

	if (!r || !out || !r->vsh_sha256 || strlen(r->vsh_sha256) != 64 || r->n_guard > FW_GUARD_MAX)
		return -1;
	if (n < 8 + 4 + 32 + 8 + 8 * 4 + 8 * 2 * 4 + 8 * 8 * 4 + 4 + (int)r->n_guard * 8 + 4)
		return -1;
	memcpy(p, FW_ROW_MAGIC, 8); p += 8;
	p = put32(p, FW_ROW_FORMAT);
	for (i = 0; i < 32; i++)
	{
		int h = 0;

		for (k = 0; k < 2; k++)
		{
			int c = lc((unsigned char)r->vsh_sha256[2 * i + k]), v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;

			if (v < 0)
				return -1;
			h = h * 16 + v;
		}
		*p++ = (unsigned char)h;
	}
	p = put32(p, (u32)(r->vsh_size >> 32)); p = put32(p, (u32)r->vsh_size);
	p = put32(p, r->slot_render); p = put32(p, r->mode_at); p = put32(p, r->fade_at); p = put32(p, r->settings_obj);
	p = put32(p, r->code_hi); p = put32(p, r->ctl_get); p = put32(p, r->ctl_set); p = put32(p, r->ctl_toc);
	for (i = 0; i < 8; i++)
	{
		p = put32(p, r->ctl_range[i][0]); p = put32(p, r->ctl_range[i][1]);
	}
	for (i = 0; i < 8; i++)
		for (k = 0; k < 8; k++)
			p = put32(p, r->ctl_hash[i][k]);
	p = put32(p, r->n_guard);
	for (i = 0; i < r->n_guard; i++)
	{
		p = put32(p, r->guard[i][0]); p = put32(p, r->guard[i][1]);
	}
	p = put32(p, fw_crc32(out, (size_t)(p - out)));
	return (int)(p - out);
}

int fw_row_parse(const unsigned char *in, int n, fw_rowfile_t *o)
{
	const unsigned char *p = in;
	unsigned i, k, g;

	if (!in || !o || n < 8 + 4 + 32 + 8 + 8 * 4 + 8 * 2 * 4 + 8 * 8 * 4 + 4 + 4)
		return -1;
	if (memcmp(in, FW_ROW_MAGIC, 8))
		return -2;
	if (get32(in + 8) != FW_ROW_FORMAT)
		return -3;
	p = in + 12 + 32 + 8 + 8 * 4 + 8 * 2 * 4 + 8 * 8 * 4;
	g = get32(p);
	if (g > FW_GUARD_MAX || n != (int)(p - in) + 4 + (int)g * 8 + 4)
		return -1;
	if (get32(in + n - 4) != fw_crc32(in, (size_t)n - 4))
		return -4;
	p = in + 12;
	memset(o, 0, sizeof *o);
	memcpy(o->sha256, p, 32); p += 32;
	o->size = (unsigned long long)get32(p) << 32 | get32(p + 4); p += 8;
	o->slot_render = get32(p); o->mode_at = get32(p + 4); o->fade_at = get32(p + 8); o->settings_obj = get32(p + 12);
	o->code_hi = get32(p + 16); o->ctl_get = get32(p + 20); o->ctl_set = get32(p + 24); o->ctl_toc = get32(p + 28); p += 32;
	for (i = 0; i < 8; i++, p += 8)
	{
		o->ctl_range[i][0] = get32(p); o->ctl_range[i][1] = get32(p + 4);
	}
	for (i = 0; i < 8; i++)
		for (k = 0; k < 8; k++, p += 4)
			o->ctl_hash[i][k] = get32(p);
	o->n_guard = g; p += 4;
	for (i = 0; i < g; i++, p += 8)
	{
		o->guard[i][0] = get32(p); o->guard[i][1] = get32(p + 4);
	}
	return 0;
}
