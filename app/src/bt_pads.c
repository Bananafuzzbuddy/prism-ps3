/* The netemu pad file from the console's own xRegistry (bt_pads.h). Every rule below is mk_padfile.py's or padfile.py's;
 * a comment names the Python line where the C is not obviously the same. Nothing here prints or logs anything. */
#include <string.h>
#include "bt_pads.h"

#define REC_OFF		8		/* the 0x26E HID record inside the 0x27C record blob */
#define DESC_LEN_AT	(REC_OFF + 0x76)
#define DESC_AT		(REC_OFF + 0x78)
#define DESC_MAX	(0x26E - 0x78)
#define REC_END		(REC_OFF + 0x26E)
#define NAMES_AT	0x10
#define NAMES_END	0xFFF0
#define DATA_AT		0x10000
#define MAX_IDS		16		/* name-table entries per wanted name (a real registry has one) */
#define N_WANT		(2 * BT_PADS_MAX)

static const uint8_t HAT_OLD[12] = { 0x09, 0x39, 0x15, 0x00, 0x25, 0x07, 0x75, 0x04, 0x95, 0x01, 0x81, 0x42 };
static const uint8_t HAT_NEW[25] = { 0x09, 0x39, 0x15, 0x00, 0x25, 0x07, 0x35, 0x00, 0x46, 0x3B, 0x01, 0x65, 0x14,
	0x75, 0x04, 0x95, 0x01, 0x81, 0x42, 0x35, 0x00, 0x45, 0x00, 0x65, 0x00 };
#define GROW	((int)sizeof HAT_NEW - (int)sizeof HAT_OLD)

static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }

uint32_t bt_pads_crc32(const uint8_t *p, size_t n)
{
	uint32_t c = 0xFFFFFFFFu;
	int k;

	while (n--)
	{
		c ^= *p++;
		for (k = 0; k < 8; k++)
			c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
	}
	return c ^ 0xFFFFFFFFu;
}

/* the 11-byte wrapper "36 00 LL 36 HH LL 08 22 26 HH LL" for a description of n bytes */
static void wrapper(uint8_t w[11], int n)
{
	const int inner = n - 6, rep = n - 11;

	w[0] = 0x36; w[1] = 0; w[2] = (uint8_t)(inner & 0xFF); w[3] = 0x36; w[4] = (uint8_t)(inner >> 8);
	w[5] = (uint8_t)(inner & 0xFF); w[6] = 8; w[7] = 0x22; w[8] = 0x26; w[9] = (uint8_t)(rep >> 8); w[10] = (uint8_t)(rep & 0xFF);
}

int bt_pads_fix_hat(uint8_t b[BT_PADS_REC])
{
	uint8_t w[11], d[DESC_MAX];
	const int n = be16(b + DESC_LEN_AT);
	const uint8_t *s = b + DESC_AT;
	int i, hits = 0, at = -1, m;

	/* padfile: n < 11 or n + grow > DESC_MAX or len(d) != n or d.count(HAT_OLD) != 1 -> unchanged. len(d) == n always
	 * here: n + 13 <= DESC_MAX keeps DESC_AT + n inside the blob */
	if (n < 11 || n + GROW > DESC_MAX)
		return 0;
	for (i = 0; i + (int)sizeof HAT_OLD <= n; i++)
		if (!memcmp(s + i, HAT_OLD, sizeof HAT_OLD))
		{
			hits++;
			at = i;
			i += (int)sizeof HAT_OLD - 1;	/* bytes.count does not overlap (HAT_OLD cannot overlap itself anyway) */
		}
	if (hits != 1)
		return 0;
	wrapper(w, n);
	if (memcmp(s, w, 11))
		return 0;
	/* padfile replaces in d[11:] only: a hat that starts inside the wrapper is not replaced, the blob comes out 13
	 * bytes short and build() refuses it */
	if (at < 11)
		return -1;
	m = n + GROW;
	wrapper(d, m);
	memcpy(d + 11, s + 11, (size_t)(at - 11));
	memcpy(d + at, HAT_NEW, sizeof HAT_NEW);
	memcpy(d + at + sizeof HAT_NEW, s + at + sizeof HAT_OLD, (size_t)(n - at - (int)sizeof HAT_OLD));
	b[DESC_LEN_AT] = (uint8_t)(m >> 8);
	b[DESC_LEN_AT + 1] = (uint8_t)(m & 0xFF);
	memcpy(b + DESC_AT, d, (size_t)m);
	memset(b + DESC_AT + m, 0, (size_t)(REC_END - DESC_AT - m));
	memset(d, 0, sizeof d);
	return 1;
}

/* padfile: NETEMU_NATIVE and WANTED */
static int is_native(unsigned v, unsigned p)
{
	return (v == 0x054C && (p == 0x0268 || p == 0x042F || p == 0x03D5 || p == 0x05AF)) || (v == 0x0F0D && p == 0x004A);
}

static int is_wanted(unsigned v, unsigned p)
{
	return v == 0x054C && (p == 0x05C4 || p == 0x09CC || p == 0x0CE6 || p == 0x0DF2);
}

int bt_pads_check(const uint8_t *d, size_t n)
{
	size_t i, j, c;

	if (n < BT_PADS_HDR)
		return BT_PADS_E_SHORT;
	if (memcmp(d, "PDP1", 4))
		return BT_PADS_E_MAGIC;
	c = d[4];
	if (d[5] || d[6] || d[7])
		return BT_PADS_E_RESERVED;
	if (c > BT_PADS_MAX)
		return BT_PADS_E_COUNT;
	if (n != BT_PADS_HDR + c * BT_PADS_ENTRY)
		return BT_PADS_E_LENGTH;
	if (bt_pads_crc32(d + BT_PADS_HDR, n - BT_PADS_HDR) != ((uint32_t)d[8] << 24 | (uint32_t)d[9] << 16 | (uint32_t)d[10] << 8 | d[11]))
		return BT_PADS_E_CRC;
	for (i = 0; i < c; i++)
	{
		const uint8_t *k = d + BT_PADS_HDR + i * BT_PADS_ENTRY, *r = k + BT_PADS_KEY;
		static const uint8_t zero8[8];
		unsigned dlen;

		if (memcmp(k, r, 8))
			return BT_PADS_E_ADDR_MISMATCH;
		if (!memcmp(k, zero8, 8))
			return BT_PADS_E_ADDR_ZERO;
		for (j = 0; j < i; j++)
			if (!memcmp(k, d + BT_PADS_HDR + j * BT_PADS_ENTRY, 8))
				return BT_PADS_E_DUP;
		if (!k[8])
			return BT_PADS_E_KEY_UNUSED;
		if (is_native(be16(r + REC_OFF + 2), be16(r + REC_OFF + 4)))
			return BT_PADS_E_NATIVE_ID;
		dlen = be16(r + DESC_LEN_AT);
		if (dlen == 0 || dlen > DESC_MAX)
			return BT_PADS_E_DESC_LEN;
	}
	return BT_PADS_OK;
}

typedef struct
{
	char name[32];
	long id[MAX_IDS];
	int nid;
	const uint8_t *val;
	size_t len;
	int found;
} want_t;

/* mk_padfile.load, for the eight names entries() asks for. -1 where load() would raise (a name entry cut off) */
static int load(const uint8_t *d, size_t n, want_t *w)
{
	size_t i = NAMES_AT;
	int k;

	while (i < NAMES_END)
	{
		uint16_t ident, ln;
		size_t have;

		if (i + 5 > n)
			return -1;		/* struct.unpack on a short slice */
		ident = be16(d + i);
		ln = be16(d + i + 2);
		if (ident == 0xAABB || ln == 0 || ln > 300)
			break;
		have = i + 5 + ln <= n ? ln : (i + 5 < n ? n - (i + 5) : 0);	/* the slice, cut at the end of the file */
		for (k = 0; k < N_WANT; k++)
			if (have == strlen(w[k].name) && !memcmp(d + i + 5, w[k].name, have))
			{
				if (w[k].nid == MAX_IDS)
					return -1;	/* > 16 table entries with one wanted name: mk_padfile.py takes them, Prism refuses (no file). Never in a real registry */
				w[k].id[w[k].nid++] = (long)i - NAMES_AT;
			}
		i += 5 + (size_t)ln + 1;
	}
	i = DATA_AT;
	if (n >= DATA_AT + 2 && d[i] == 0x4D && d[i + 1] == 0x26)
		i += 2;
	while (n > 9 && i < n - 9)
	{
		const uint16_t fl = be16(d + i), off = be16(d + i + 2), ln = be16(d + i + 6);
		int j;

		if (fl == 0xAABB)
			break;
		for (k = 0; k < N_WANT; k++)
			for (j = 0; !w[k].found && j < w[k].nid; j++)
				if (w[k].id[j] == (long)off)
				{
					w[k].val = d + i + 9;		/* setdefault: the first one wins */
					w[k].len = i + 9 + ln <= n ? ln : n - (i + 9);
					w[k].found = 1;
				}
		i += 9 + (size_t)ln + 1;
	}
	return 0;
}

int bt_pads_make(const uint8_t *reg, size_t n, uint8_t *out, size_t on, int *pads)
{
	static want_t w[N_WANT];
	uint8_t *e;
	int i, c = 0, r = -1;

	if (pads)
		*pads = 0;
	if (!reg || !out || on < BT_PADS_BYTES)
		return -2;
	memset(w, 0, sizeof w);
	for (i = 0; i < BT_PADS_MAX; i++)
	{
		/* sprintf-free: "/setting/bt/hidN/linkkey" and ".../sdpinfo" */
		memcpy(w[2 * i].name, "/setting/bt/hid0/linkkey", 25);
		memcpy(w[2 * i + 1].name, "/setting/bt/hid0/sdpinfo", 25);
		w[2 * i].name[15] = w[2 * i + 1].name[15] = (char)('1' + i);
	}
	memset(out, 0, BT_PADS_BYTES);
	if (load(reg, n, w))
		goto done;
	for (i = 0; i < BT_PADS_MAX; i++)
	{
		const want_t *lk = &w[2 * i], *sd = &w[2 * i + 1];
		const uint8_t *rec;
		static const uint8_t zero8[8];

		/* entries(): len(lk) != 0x88 or len(sd) != 0x274 or not any(lk[4:12]) or lk[0xC] == 0 -> skipped */
		if (!lk->found || !sd->found || lk->len != 0x88 || sd->len != 0x274 || !memcmp(lk->val + 4, zero8, 8) || !lk->val[0xC])
			continue;
		rec = sd->val + 4;
		if (!is_wanted(be16(rec + 2), be16(rec + 4)))
			continue;
		e = out + BT_PADS_HDR + (size_t)c * BT_PADS_ENTRY;
		memcpy(e, lk->val + 4, BT_PADS_KEY);			/* key = lk[4:4 + KEY_SZ] */
		memcpy(e + BT_PADS_KEY, lk->val + 4, 8);		/* blob = key[:8] + rec + 00 00 + lk[0x54:0x58] */
		memcpy(e + BT_PADS_KEY + 8, rec, 0x26E);
		e[BT_PADS_KEY + REC_END] = 0;
		e[BT_PADS_KEY + REC_END + 1] = 0;
		memcpy(e + BT_PADS_KEY + REC_END + 2, lk->val + 0x54, 4);
		if (bt_pads_fix_hat(e + BT_PADS_KEY) < 0)
			goto done;					/* build(): bad blob size */
		c++;
	}
	if (!c)
	{
		r = 0;
		goto done;
	}
	{
		const size_t len = BT_PADS_HDR + (size_t)c * BT_PADS_ENTRY;
		const uint32_t crc = bt_pads_crc32(out + BT_PADS_HDR, len - BT_PADS_HDR);

		memcpy(out, "PDP1", 4);
		out[4] = (uint8_t)c;
		out[8] = (uint8_t)(crc >> 24);
		out[9] = (uint8_t)(crc >> 16);
		out[10] = (uint8_t)(crc >> 8);
		out[11] = (uint8_t)crc;
		if (bt_pads_check(out, len) != BT_PADS_OK)	/* make(): P.parse(data) raises -> nothing written */
			goto done;
		r = (int)len;
		if (pads)
			*pads = c;
	}
done:
	if (r <= 0)
		memset(out, 0, BT_PADS_BYTES);
	memset(w, 0, sizeof w);
	return r;
}
