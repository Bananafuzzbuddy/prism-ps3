/* Bluetooth DS4 (experimental): the link-key file and the controller list from the console's own xRegistry (bt_key.h). */
#include <string.h>
#include "bt_key.h"

#define NAMES_END	0x10000		/* the name table: entry ids point into the first 64 KB */
#define DATA_START	(0x10000 + 4)
#define MAX_NAMES	64

static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }

/* "/setting/bt/<kind><digits>/linkkey" at p (bounded by end)? Returns the number (>= 0) or -1 */
static int is_linkkey(const uint8_t *p, const uint8_t *end, const char *kind)
{
	static const char a[] = "/setting/bt/", b[] = "/linkkey";
	const size_t al = sizeof a - 1, bl = sizeof b - 1, kl = strlen(kind);
	const uint8_t *q;
	int num = 0;

	if ((size_t)(end - p) < al + kl + 1 + bl || memcmp(p, a, al) || memcmp(p + al, kind, kl))
		return -1;
	q = p + al + kl;
	if (q >= end || *q < '0' || *q > '9')
		return -1;
	while (q < end && *q >= '0' && *q <= '9')
	{
		if (num < 1000)
			num = num * 10 + (*q - '0');
		q++;
	}
	return (size_t)(end - q) >= bl && !memcmp(q, b, bl) ? num : -1;
}

typedef struct
{
	long id;
	int num;
} name_t;

/* the name table's <kind>N/linkkey entries: the record that names one carries (string offset - 5 - 0x10) as its id */
static int names_of(const uint8_t *reg, size_t n, const char *kind, name_t *nm)
{
	size_t p, lim = n < NAMES_END ? n : NAMES_END;
	int k = 0, num;

	for (p = 0; p < lim && k < MAX_NAMES; p++)
		if (reg[p] == '/' && (num = is_linkkey(reg + p, reg + lim, kind)) >= 0)
		{
			nm[k].id = (long)p - 5 - 0x10;
			nm[k].num = num;
			k++;
		}
	return k;
}

/* every data record whose id is in nm: cb(ctx, num, value, len). The data area: 8-byte header (flags, id, ?, len),
 * 1 byte, the value (len), 1 byte; it ends at flags 0xAABB or an all-zero header. Only values wholly inside the file */
static void walk(const uint8_t *reg, size_t n, const name_t *nm, int nn, void (*cb)(void *, int, const uint8_t *, int), void *ctx)
{
	size_t p;
	int i;

	for (p = DATA_START; nn && p + 8 < n; )
	{
		const uint16_t flags = be16(reg + p), id = be16(reg + p + 2), len = be16(reg + p + 6);

		if (flags == 0xAABB || (flags == 0 && id == 0 && len == 0))
			break;
		if (p + 9 + (size_t)len <= n)
			for (i = 0; i < nn; i++)
				if (nm[i].id == (long)id)
				{
					cb(ctx, nm[i].num, reg + p + 9, len);
					break;
				}
		p += 9 + (size_t)len + 1;
	}
}

/* a paired key: in use (+12 == 1), key length 0x10 (+13), key bytes +14..+29 not all zero */
static int has_key(const uint8_t *v, int len)
{
	int i, any = 0;

	if (len < 30 || v[12] != 1 || v[13] != 0x10)
		return 0;
	for (i = 14; i < 30; i++)
		any |= v[i];
	return any;
}

typedef struct
{
	uint8_t *out;
	size_t on;
	int k, found, bad;
} key_ctx;

static void key_cb(void *c, int num, const uint8_t *v, int len)
{
	key_ctx *x = c;

	(void)num;
	if (!has_key(v, len))
		return;
	if (x->k < BT_KEY_MAX)
	{
		if (x->on < (size_t)(12 + 24 * (x->k + 1)))
		{
			x->bad = 1;
			return;
		}
		memcpy(x->out + 12 + 24 * x->k, v + 4, 8);		/* BD_ADDR_T */
		memcpy(x->out + 12 + 24 * x->k + 8, v + 14, 16);	/* the key */
		x->k++;
	}
	x->found++;
}

int bt_key_make(const uint8_t *reg, size_t n, uint8_t *out, size_t on, int *found)
{
	name_t nm[MAX_NAMES];
	key_ctx x;
	int nn;

	if (found)
		*found = 0;
	if (!reg || !out || on < 12)
		return -1;
	memset(&x, 0, sizeof x);
	x.out = out;
	x.on = on;
	nn = names_of(reg, n, "hid", nm);
	walk(reg, n, nm, nn, key_cb, &x);
	if (x.bad)
		return -1;
	if (found)
		*found = x.found;
	if (!x.k)
	{
		memset(out, 0, on < (size_t)BT_KEY_BYTES ? on : (size_t)BT_KEY_BYTES);
		return 0;
	}
	memcpy(out, "PRISMBT1", 8);
	out[8] = 0;
	out[9] = 0;
	out[10] = 0;
	out[11] = (uint8_t)x.k;	/* min(found, 4): the PC script wrote all it found here but stored only 4 */
	return 12 + 24 * x.k;
}

static const uint8_t zero8[8];

static void ctl_cb(void *c, int num, const uint8_t *v, int len)
{
	uint8_t *list = c;

	/* controllerN -> slot N-1, as in the XMB's own PS2 start block (checked 12-13 against the E01's capture: slots 0-9 =
	 * controller1..10's +4..+11). An empty record (len 0) leaves its slot empty */
	if (num < 1 || num > BT_CTL_SLOTS || len < 12 || !memcmp(v + 4, zero8, 8))
		return;
	memcpy(list + 8 * (num - 1), v + 4, 8);
}

static void hid_cb(void *c, int num, const uint8_t *v, int len)
{
	uint8_t *list = c;
	int i, free_at = -1;

	(void)num;
	if (!has_key(v, len) || !memcmp(v + 4, zero8, 8))
		return;
	for (i = 0; i < BT_CTL_SLOTS; i++)
	{
		if (!memcmp(list + 8 * i, v + 4, 8))
			return;		/* listed already */
		if (free_at < 0 && !memcmp(list + 8 * i, zero8, 8))
			free_at = i;
	}
	if (free_at >= 0)
		memcpy(list + 8 * free_at, v + 4, 8);
}

int bt_ctl_list(const uint8_t *reg, size_t n, uint8_t list[BT_CTL_BYTES])
{
	name_t nm[MAX_NAMES];
	int nn, i, used = 0;

	if (!reg || !list)
		return -1;
	memset(list, 0, BT_CTL_BYTES);
	nn = names_of(reg, n, "controller", nm);
	walk(reg, n, nm, nn, ctl_cb, list);
	nn = names_of(reg, n, "hid", nm);
	walk(reg, n, nm, nn, hid_cb, list);
	for (i = 0; i < BT_CTL_SLOTS; i++)
		used += memcmp(list + 8 * i, zero8, 8) != 0;
	return used;
}
