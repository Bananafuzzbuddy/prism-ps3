/* See ctlfix_core.h. The file's layout: bt_key.c (names in the first 64 KB; the data records after them). */
#include <string.h>
#include <stdio.h>
#include "ctlfix_core.h"

#define NAMES_END	0x10000
#define DATA_START	(0x10000 + 4)
#define N_HID		4
#define N_CTL		11
#define SDP_LEN		0x274
#define LINK_LEN	0x88

enum { SDP, LINK };
typedef struct
{
	long id;		/* -1 = the name is not in the table */
	const uint8_t *v;	/* NULL = no data record */
	int len;
} rec_t;

static unsigned be16(const uint8_t *p) { return (unsigned)p[0] << 8 | p[1]; }
static unsigned be32(const uint8_t *p) { return be16(p) << 16 | be16(p + 2); }

/* where the name is (with its ending 0), or -1 */
static long name_at(const uint8_t *reg, size_t lim, const char *s)
{
	const size_t l = strlen(s) + 1;
	size_t p;

	for (p = 0x15; p + l <= lim; p++)
		if (reg[p] == '/' && !memcmp(reg + p, s, l))
			return (long)p;
	return -1;
}

static void names(const uint8_t *reg, size_t n, const char *kind, int count, rec_t r[][2])
{
	static const char *const half[2] = { "sdpinfo", "linkkey" };
	const size_t lim = n < NAMES_END ? n : NAMES_END;
	char s[64];
	int i, h;

	for (i = 0; i < count; i++)
		for (h = 0; h < 2; h++)
		{
			long p;

			snprintf(s, sizeof s, "/setting/bt/%s%d/%s", kind, i + 1, half[h]);
			p = name_at(reg, lim, s);
			r[i][h].id = p < 0 ? -1 : p - 5 - 0x10;
			r[i][h].v = NULL;
			r[i][h].len = 0;
		}
}

static void take(rec_t r[][2], int count, long id, const uint8_t *v, int len)
{
	int i, h;

	for (i = 0; i < count; i++)
		for (h = 0; h < 2; h++)
			if (r[i][h].id == id)
			{
				r[i][h].v = v;
				r[i][h].len = len;
			}
}

/* 1 = both halves whole, 0 = empty (both length 0), -1 = anything else */
static int whole(rec_t r[2])
{
	if (!r[SDP].v || !r[LINK].v)
		return -1;
	if (!r[SDP].len && !r[LINK].len)
		return 0;
	return r[SDP].len == SDP_LEN && r[LINK].len == LINK_LEN ? 1 : -1;
}

/* the address without its pad byte: +4..+8 and +10..+11 */
static int same_adr(const uint8_t *a, const uint8_t *b)
{
	return !memcmp(a + 4, b + 4, 5) && !memcmp(a + 10, b + 10, 2);
}

static int no_adr(const uint8_t *a)
{
	static const uint8_t z[0x88];

	return same_adr(a, z);
}

static int is_pad(const uint8_t *sdp, const uint8_t *link)
{
	const unsigned id = be32(sdp + 6);

	return be32(link) == 4 && be32(sdp) == 4 && link[12] == 1 && sdp[4] == 1 && !no_adr(link)
		&& (id == 0x054c05c4u || id == 0x054c09ccu || id == 0x054c0ce6u || id == 0x054c0df2u);
}

int ctlfix_scan(const uint8_t *reg, size_t n, ctlfix_scan_t *o)
{
	rec_t hid[N_HID][2], ctl[N_CTL][2];
	const uint8_t *pad[N_HID];
	size_t p;
	int i, k, w, ended = 0;

	memset(o, 0, sizeof *o);
	if (!reg || n <= DATA_START + 8)
		return -1;
	names(reg, n, "hid", N_HID, hid);
	names(reg, n, "controller", N_CTL, ctl);
	for (p = DATA_START; p + 8 <= n; )
	{
		const unsigned flags = be16(reg + p), id = be16(reg + p + 2), len = be16(reg + p + 6);

		if (flags == 0xAABB || (flags == 0 && id == 0 && len == 0))
		{
			ended = 1;
			break;
		}
		if (p + 10 + len > n)
			break;
		take(hid, N_HID, (long)id, reg + p + 9, (int)len);
		take(ctl, N_CTL, (long)id, reg + p + 9, (int)len);
		p += 10 + len;
	}
	if (!ended)
		return -1;
	for (i = 0; i < N_HID; i++)
	{
		w = whole(hid[i]);
		o->unreadable += w < 0;
		if (w == 1 && is_pad(hid[i][SDP].v, hid[i][LINK].v))
			pad[o->pads++] = hid[i][LINK].v;
	}
	for (i = 0; i < N_CTL; i++)
	{
		const uint8_t *l = ctl[i][LINK].v;

		w = whole(ctl[i]);
		o->unreadable += w < 0;
		if (w != 1 || be32(l) != 4 || be32(l + 0x70) != 0x054c0268u || no_adr(l))
			continue;
		for (k = 0; k < o->pads; k++)
			if (same_adr(l, pad[k]))
			{
				o->matches++;
				o->mask |= 1u << i;
				break;
			}
	}
	return 0;
}

int ctlfix_request(char *out, size_t on, int count)
{
	if (count < 1 || count > CTLFIX_MAX || on < 19)
		return 0;
	return snprintf(out, on, "PRISMCTL1 count=%d\n", count);
}

int ctlfix_result(const char *t, size_t n, ctlfix_result_t *r)
{
	static const char *const k[7] = { " end=", " asked=", " found=", " wiped=", " left=", " unreadable=", " changed=" };
	unsigned v[7];
	size_t p = 9, l;
	int i, j;

	memset(r, 0, sizeof *r);
	if (n < 9 || memcmp(t, "PRISMCTL1", 9))
		return -1;
	for (i = 0; i < 7; i++)
	{
		l = strlen(k[i]);
		if (n - p < l + 8 || memcmp(t + p, k[i], l))
			return -1;
		p += l;
		for (v[i] = 0, j = 0; j < 8; j++, p++)
		{
			const char c = t[p];

			if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
				return -1;
			v[i] = v[i] << 4 | (unsigned)(c <= '9' ? c - '0' : c - 'a' + 10);
		}
	}
	if (n - p != 1 || t[p] != '\n' || v[0] >= CTLFIX_ENDS)
		return -1;
	r->end = v[0];
	r->asked = v[1];
	r->found = v[2];
	r->wiped = v[3];
	r->left = v[4];
	r->unreadable = v[5];
	r->changed = v[6];
	return 0;
}

ctlfix_state_t ctlfix_state(const ctlfix_in_t *in)
{
	if (!in->gx)
		return CF_OFF;
	/* pressed and not restarted yet. The module ended without a single write: nothing to restart for. Anything else,
	 * a write that failed half way too, waits for the restart */
	if (in->marked && !in->restarted)
	{
		if (in->request)
			return CF_LEAVE;
		if (!in->result_ok || in->result.end == CTLFIX_DONE || in->result.end == CTLFIX_NOT_ALL)
			return CF_RESTART;
	}
	if (!in->scan_ok)
		return CF_UNKNOWN;
	if (!in->scan.matches)
		return CF_NONE;
	if (in->scan.matches > CTLFIX_MAX || in->scan.unreadable)
		return CF_UNKNOWN;
	if (!in->fw493)
		return CF_FIRMWARE;
	if (!in->fixc)
		return CF_HELPER;
	return CF_OFFER;
}
