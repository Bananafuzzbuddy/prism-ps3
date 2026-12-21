/* Network source, the pure part: nsrc_core.h */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "nsrc_core.h"

const char *const nsrc_dirs[NSRC_NDIRS] = { "PS2ISO", "DVD", "CD" };

static void be16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void be32(uint8_t *p, uint32_t v) { be16(p, v >> 16); be16(p + 2, v); }
static void be64(uint8_t *p, uint64_t v) { be32(p, (uint32_t)(v >> 32)); be32(p + 4, (uint32_t)v); }

int64_t nsrc_s64(const uint8_t *p)
{
	uint64_t v = 0;
	int i;

	for (i = 0; i < 8; i++)
		v = v << 8 | p[i];
	return (int64_t)v;
}

int32_t nsrc_s32(const uint8_t *p)
{
	return (int32_t)((uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]);
}

int nsrc_parse_server(const char *s, uint32_t *ip, uint16_t *port)
{
	unsigned a[4], p = NSRC_PORT;
	uint32_t v;
	int i, k = 0;
	const char *q = s;

	if (!s)
		return -1;
	for (i = 0; i < 4; i++)
	{
		unsigned x = 0;
		int d = 0;

		while (*q >= '0' && *q <= '9' && d < 4)
			x = x * 10 + (unsigned)(*q++ - '0'), d++;
		if (!d || d > 3 || x > 255)
			return -1;
		a[i] = x;
		if (i < 3 && *q++ != '.')
			return -1;
	}
	if (*q == ':')
	{
		q++;
		p = 0;
		while (*q >= '0' && *q <= '9' && k < 6)
			p = p * 10 + (unsigned)(*q++ - '0'), k++;
		if (!k || k > 5 || p < 1 || p > 65535)
			return -1;
	}
	if (*q)
		return -1;
	v = a[0] << 24 | a[1] << 16 | a[2] << 8 | a[3];
	if (!v || a[0] == 127 || a[0] >= 224 || a[3] == 0 || a[3] == 255)
		return -1;
	*ip = v;
	*port = (uint16_t)p;
	return 0;
}

void nsrc_ip_str(uint32_t ip, char *out, int n)
{
	snprintf(out, (size_t)n, "%u.%u.%u.%u", ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255);
}

static int path_ok(const char *p)
{
	size_t l;

	if (!p || p[0] != '/')
		return 0;
	l = strlen(p);
	return l >= 2 && l <= NSRC_PATH_MAX && !strpbrk(p, "\r\n");
}

static int req_path(uint8_t *out, int n, int op, const char *path)
{
	int l;

	if (!out || !path_ok(path))
		return -1;
	l = (int)strlen(path);
	if (n < NSRC_CMD + l)
		return -1;
	memset(out, 0, NSRC_CMD);
	be16(out, (uint32_t)op);
	be16(out + 2, (uint32_t)l);
	memcpy(out + NSRC_CMD, path, (size_t)l);
	return NSRC_CMD + l;
}

int nsrc_req_open_dir(uint8_t *out, int n, const char *path) { return req_path(out, n, NSRC_OPEN_DIR, path); }
int nsrc_req_open_file(uint8_t *out, int n, const char *path) { return req_path(out, n, NSRC_OPEN_FILE, path); }

int nsrc_req_read_dir(uint8_t *out, int n)
{
	if (!out || n < NSRC_CMD)
		return -1;
	memset(out, 0, NSRC_CMD);
	be16(out, NSRC_READ_DIR);
	return NSRC_CMD;
}

int nsrc_req_read_file(uint8_t *out, int n, uint64_t off, uint32_t len)
{
	if (!out || n < NSRC_CMD || !len || len > NSRC_READ_MAX)
		return -1;
	memset(out, 0, NSRC_CMD);
	be16(out, NSRC_READ_FILE);
	be32(out + 4, len);
	be64(out + 8, off);
	return NSRC_CMD;
}

int nsrc_ent(const uint8_t *p, nsrc_ent_t *e)
{
	const char *nm = (const char *)p + 17;
	const char *z = memchr(nm, 0, 512);
	size_t l;

	if (!z)
		return -1;
	l = (size_t)(z - nm);
	e->size = nsrc_s64(p);
	e->is_dir = p[16] != 0;
	e->name_long = l >= sizeof e->name;
	if (e->name_long)
		l = sizeof e->name - 1;
	memcpy(e->name, nm, l);
	e->name[l] = 0;
	return 0;
}

static int dir_ok(const char *d)
{
	int i;

	for (i = 0; d && i < NSRC_NDIRS; i++)
		if (!strcmp(d, nsrc_dirs[i]))
			return 1;
	return 0;
}

int nsrc_make_path(char *out, int n, const char *dir, const char *name)
{
	int k;

	if (!out || n <= 0 || !dir_ok(dir) || !name || !name[0] || strchr(name, '/') || strpbrk(name, "\r\n"))
		return -1;
	k = snprintf(out, (size_t)n, "/%s/%s", dir, name);
	if (k < 0 || k >= n || k > NSRC_PATH_MAX)
	{
		out[0] = 0;
		return -1;
	}
	return 0;
}

int nsrc_list_ok(const nsrc_ent_t *e, const char *dir)
{
	char p[NSRC_PATH_MAX + 1];
	size_t l;

	if (!e || e->is_dir || e->name_long || e->size <= 0 || !e->name[0] || e->name[0] == '.')
		return 0;
	l = strlen(e->name);
	if (l < 5 || (strcasecmp(e->name + l - 4, ".iso") && strcasecmp(e->name + l - 4, ".bin")))
		return 0;
	return nsrc_make_path(p, sizeof p, dir, e->name) == 0;
}

#define TAG	"net:"

int nsrc_is_net(const char *path)
{
	char r[NSRC_PATH_MAX + 1];

	return nsrc_rel(path, r, sizeof r) == 0;
}

int nsrc_rel(const char *path, char *out, int n)
{
	const char *s, *slash;
	char dir[8];
	size_t dl;

	if (!path || strncmp(path, TAG, 4))
		return -1;
	s = path + 4;
	slash = strchr(s, '/');
	if (!slash || (dl = (size_t)(slash - s)) >= sizeof dir)
		return -1;
	memcpy(dir, s, dl);
	dir[dl] = 0;
	return nsrc_make_path(out, n, dir, slash + 1);
}

int nsrc_tag(char *out, int n, const char *dir, const char *name)
{
	char p[NSRC_PATH_MAX + 1];
	int k;

	if (nsrc_make_path(p, sizeof p, dir, name))
		return -1;
	k = snprintf(out, (size_t)n, TAG "%s", p + 1);
	if (k < 0 || k >= n)
	{
		if (n > 0)
			out[0] = 0;
		return -1;
	}
	return 0;
}

int nsrc_cfg_keys(char *out, int n, uint32_t srv, uint16_t port, const char *rel, uint32_t nsip)
{
	char a[16], b[16];
	int k;

	if (!out || n <= 0)
		return -1;
	out[0] = 0;
	if (!srv || !port || !nsip || nsip == srv || !path_ok(rel))
		return -1;
	nsrc_ip_str(srv, a, sizeof a);
	nsrc_ip_str(nsip, b, sizeof b);
	k = snprintf(out, (size_t)n, "ns=%s:%u\nnsfile=%s\nnsip=%s\n", a, (unsigned)port, rel, b);
	if (k < 0 || k >= n)
	{
		out[0] = 0;
		return -1;
	}
	return k;
}

uint32_t nsrc_pick_nsip(uint32_t fixed, uint32_t own_ip, uint32_t srv)
{
	if (!fixed || fixed == srv || fixed == own_ip)
		return 0;	/* own_ip: the PS2 game uses it once its adapter is on (DNAS_612_NOTE.md) */
	return fixed;
}
