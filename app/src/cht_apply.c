/* See cht_apply.h. Uses pnach.c and cht_core.c as they are in lr/cheats. */
#include "cht_apply.h"
#include "pnach.h"
#include <stdio.h>
#include <string.h>

static int alnum_(int c)
{
	return (c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z');
}

/* does s[0..n-1] start with this serial, whatever stands between its parts, and end there (SLUS_212.43 = SLUS-21243) */
static int starts_serial(const char *s, int n, const char *serial)
{
	int i = 0;

	for (; *serial; serial++)
	{
		if (!alnum_((unsigned char)*serial))
			continue;
		while (i < n && (s[i] == '_' || s[i] == '-' || s[i] == '.'))
			i++;
		if (i >= n || !alnum_((unsigned char)s[i]) || (s[i] | 32) != (*serial | 32))
			return 0;
		i++;
	}
	return i > 0 && (i >= n || !alnum_((unsigned char)s[i]));
}

int cht_name_serial(const char *file, const char *serial)
{
	return starts_serial(file, (int)strlen(file), serial);
}

int cht_is_for(const char *file, const char *text, int len, const char *serial)
{
	int i;

	if (cht_name_serial(file, serial))
		return 1;
	for (i = 0; i + 4 < len; i++)
		if (!memcmp(text + i, "/ID ", 4) && starts_serial(text + i + 4, len - i - 4, serial))
			return 1;
	return 0;
}

static int hex8(const char *s, int n, cht_u32 *v)
{
	int i;

	*v = 0;
	if (n < 8)
		return 0;
	for (i = 0; i < 8; i++)
	{
		int c = (unsigned char)s[i], l = c | 32;

		if (c >= '0' && c <= '9')
			*v = *v << 4 | (cht_u32)(c - '0');
		else if (l >= 'a' && l <= 'f')
			*v = *v << 4 | (cht_u32)(l - 'a' + 10);
		else
			return 0;
	}
	return n == 8 || !alnum_((unsigned char)s[8]);
}

typedef struct { cht_u32 crc, a[CA_WAITS], v[CA_WAITS]; int has_crc, waits, bad; } head_t;

/* the "@" lines */
static void read_head(const char *t, int len, head_t *h)
{
	int i, e;
	cht_u32 a, v;

	memset(h, 0, sizeof *h);
	for (i = 0; i < len; i = e + 1)
	{
		const char *s = t + i;
		int n;

		for (e = i; e < len && t[e] != '\n'; e++)
			;
		n = e - i;
		if (n >= 5 && !memcmp(s, "@crc ", 5))
			h->has_crc = hex8(s + 5, n - 5, &h->crc);
		else if (n >= 6 && !memcmp(s, "@wait ", 6))
		{
			if (n < 23 || s[14] != ' ' || !hex8(s + 6, n - 6, &a) || !hex8(s + 15, n - 15, &v)
			    || (a & 3) || a >= 0x2000000u || h->waits == CA_WAITS)
				h->bad = 1;
			else
				h->a[h->waits] = a, h->v[h->waits++] = v;
		}
	}
}

int cht_apply_build(const char *cheat_val, const char *picks_text, int picks_len, const char *src_text, int src_len,
		    const char *serial, char *out, int size, int *skipped, int *why)
{
	static char conv[256 * 1024];
	static cht_file f;
	static pn_info info;
	const char *ext;
	head_t h;
	int nl, l1, pnach, k = 0, i, r, pairs;

	*skipped = 0;
	*why = CA_OK;
	if (!cheat_val || !cheat_val[0])
		return *why = CA_NOKEY, 0;
	if (!picks_text)
		return *why = CA_NOPICKS, 0;
	for (nl = 0; nl < picks_len && picks_text[nl] != '\n'; nl++)
		;
	l1 = nl > 0 && picks_text[nl - 1] == '\r' ? nl - 1 : nl;
	if ((int)strlen(cheat_val) != l1 || memcmp(picks_text, cheat_val, (size_t)l1))
		return *why = CA_NAMEDIFF, 0;
	if (!src_text)
		return *why = CA_NOSRC, 0;
	if (!serial || !serial[0])
		return *why = CA_NOSERIAL, 0;
	ext = strrchr(cheat_val, '.');
	pnach = ext && !strcmp(ext, ".pnach");
	if (!pnach && (!ext || strcmp(ext, ".cht")))
		return *why = CA_BADSRC, 0;
	if (nl < picks_len)
		nl++;
	picks_text += nl;
	picks_len -= nl;
	read_head(picks_text, picks_len, &h);
	if (pnach ? !h.has_crc || !pn_file_matches(cheat_val, serial, h.crc) : !cht_is_for(cheat_val, src_text, src_len, serial))
		return *why = CA_NOMATCH, 0;
	if (h.bad || (pnach && !h.waits))
		return *why = CA_NOWAIT, 0;
	if (pnach)
	{
		src_len = pn_convert(src_text, src_len, conv, sizeof conv, &info);
		if (src_len < 0)
			return *why = CA_BADSRC, 0;
		src_text = conv;
	}
	cht_parse(&f, src_text, src_len);
	cht_picks_read(&f, picks_text, picks_len);
	if (h.waits)
	{
		k = snprintf(out, (size_t)size, "\"Prism /ID %s\"\n", serial);
		for (i = 0; i < h.waits && k > 0 && k < size; i++)
			k += snprintf(out + k, (size_t)(size - k), "@wait %08X %08X\n", h.a[i], h.v[i]);
		if (k <= 0 || k >= size)
			return *why = CA_TOOBIG, 0;
	}
	r = cht_emit_ne(&f, CA_ENGINE, serial, out + k, size - k, CA_PAIRS, &pairs, skipped);
	if (r > 0)
		return k + r;
	*why = r == 0 ? CA_NONEON : r == -2 ? CA_BADSRC : CA_TOOBIG;
	return 0;
}
