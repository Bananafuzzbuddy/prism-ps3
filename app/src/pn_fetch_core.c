/* Which patch file belongs to a game (serial and program checksum), and whether what is there is a patch file. */
#if defined(PRISM_PATCH_APPLY)
/* See pn_fetch_core.h. a session, 2026-12-17. GPL-3.0-or-later like the rest of Prism. Written from the ISO9660 spec,
 * PCSX2's GetCRC rule (Elfheader.cpp, read 12-17; the rule only, no code copied) and the fetched files' own text. */
#include <stdio.h>
#include <string.h>
#include "pn_fetch_core.h"

#define ELF_MAX	(64u * 1024 * 1024)

static uint32_t le32(const unsigned char *p)
{
	return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void trim(char *s)
{
	char *b = s, *e;

	while (*b == ' ' || *b == '\t')
		b++;
	if (b != s)
		memmove(s, b, strlen(b) + 1);
	e = s + strlen(s);
	while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r'))
		*--e = 0;
}

int pn_src_parse(const char *text, pn_src *out, int max)
{
	int n = 0;

	while (text && *text && n < max)
	{
		char ln[400], *bar, *url, *slash;
		int len = (int)strcspn(text, "\n");
		pn_src s;

		memset(&s, 0, sizeof s);
		if (len >= (int)sizeof ln)
		{
			text += len + (text[len] == '\n');
			continue;	/* an over-long line is dropped whole, never cut */
		}
		memcpy(ln, text, (size_t)len);
		ln[len] = 0;
		text += len + (text[len] == '\n');
		trim(ln);
		if (!ln[0] || ln[0] == '#' || !(bar = strchr(ln, '|')))
			continue;
		*bar = 0;
		url = bar + 1;
		trim(ln);
		trim(url);
		if (!ln[0] || strlen(ln) >= sizeof s.name || strncmp(url, "https://", 8))
			continue;
		url += 8;
		if (!(slash = strchr(url, '/')) || slash == url || (size_t)(slash - url) >= sizeof s.host)
			continue;
		if (strlen(slash) >= sizeof s.prefix || slash[strlen(slash) - 1] != '/' || strpbrk(slash, " ?#\\"))
			continue;
		memcpy(s.host, url, (size_t)(slash - url));
		if (strpbrk(s.host, " :@"))
			continue;	/* no port, no user: the app speaks to port 443 of a plain host name */
		strcpy(s.name, ln);
		strcpy(s.prefix, slash);
		out[n++] = s;
	}
	return n;
}

static int serial_ok(const char *s)
{
	int i;

	if (!s || strlen(s) != 11)
		return 0;
	for (i = 0; i < 4; i++)
		if (s[i] < 'A' || s[i] > 'Z')
			return 0;
	if (s[4] != '_' || s[8] != '.')
		return 0;
	for (i = 5; i < 11; i++)
		if (i != 8 && (s[i] < '0' || s[i] > '9'))
			return 0;
	return 1;
}

int pn_path(const pn_src *s, const char *serial, uint32_t crc, char *out, int n)
{
	static const char hx[] = "0123456789ABCDEF";
	char file[32];
	int i, k;

	if (!s || !serial_ok(serial))
		return -1;
	memcpy(file, serial, 4);	/* SLUS_213.59 -> SLUS-21359 */
	file[4] = '-';
	memcpy(file + 5, serial + 5, 3);
	memcpy(file + 8, serial + 9, 2);
	file[10] = '_';
	for (i = 0; i < 8; i++)
		file[11 + i] = hx[crc >> (28 - 4 * i) & 0xF];
	strcpy(file + 19, ".pnach");
	k = (int)strlen(s->prefix) + (int)strlen(file);
	if (!out || k >= n)
		return -2;
	strcpy(out, s->prefix);
	strcat(out, file);
	return k;
}

static int name_is(const unsigned char *rec, const char *boot)
{
	int nl = rec[32], bl = (int)strlen(boot), i;

	if (nl < bl || (nl > bl && rec[33 + bl] != ';'))
		return 0;
	for (i = 0; i < bl; i++)
	{
		int c = rec[33 + i], d = (unsigned char)boot[i];

		if (c >= 'a' && c <= 'z')
			c -= 32;
		if (d >= 'a' && d <= 'z')
			d -= 32;
		if (c != d)
			return 0;
	}
	return 1;
}

int pn_elf_crc(void *ctx, pn_rd rd, int sec, int data, const char *boot, uint32_t *crc, uint32_t *size)
{
	unsigned char b[2048];
	uint32_t root, rlen, lba = 0, len = 0, x = 0, done, s, i;
	int found = 0;

	if (!boot || !boot[0] || strlen(boot) > 30)
		return -3;
	if (rd(ctx, 16ull * sec + data, b, 2048) || b[0] != 1 || memcmp(b + 1, "CD001", 5))
		return -1;
	root = le32(b + 156 + 2);	/* the root directory record in the volume descriptor: extent, data length */
	rlen = le32(b + 156 + 10);
	if (!rlen || rlen > 64u * 2048)
		return -2;
	for (s = 0; s * 2048 < rlen && !found; s++)
	{
		if (rd(ctx, (unsigned long long)(root + s) * sec + data, b, 2048))
			return -2;
		for (i = 0; i + 33 < 2048 && b[i]; i += b[i])	/* a record never crosses a sector; 0 = the rest is padding */
		{
			if (b[i] < 34 || i + b[i] > 2048 || 33 + b[i + 32] > b[i])
				break;	/* a broken record: stop reading this sector */
			if (!(b[i + 25] & 2) && name_is(b + i, boot))	/* not a directory */
			{
				lba = le32(b + i + 2);
				len = le32(b + i + 10);
				found = 1;
				break;
			}
		}
	}
	if (!found)
		return -3;
	if (len <= 52 || len > ELF_MAX)
		return -5;
	for (done = 0; done < len; done += 2048)
	{
		uint32_t take = len - done < 2048 ? len - done : 2048, w = take / 4;	/* 2048 = 512 words: only the file's last 1-3 bytes drop out, as in PCSX2 */

		if (rd(ctx, (unsigned long long)(lba + done / 2048) * sec + data, b, 2048))
			return -4;
		for (i = 0; i < w; i++)
			x ^= le32(b + 4 * i);
	}
	*crc = x;
	if (size)
		*size = len;
	return 0;
}

int pn_accept(const char *body, int len)
{
	int i, start = 1;

	if (!body || len <= 0 || len > PN_BODY_MAX)
		return -1;
	for (i = 0; i < len; i++)
	{
		unsigned char c = (unsigned char)body[i];

		if (c == 0 || (c < 32 && c != '\n' && c != '\r' && c != '\t'))
			return -2;
	}
	for (i = 0; i < len && (body[i] == ' ' || body[i] == '\t' || body[i] == '\r' || body[i] == '\n'); i++)
		;
	if (i < len && body[i] == '<')
		return -3;
	if (len - i >= 3 && !memcmp(body + i, "404", 3))
		return -3;
	for (i = 0; i < len; i++)
	{
		if (start)
		{
			int j = i;

			while (j < len && (body[j] == ' ' || body[j] == '\t'))
				j++;
			if (len - j >= 6 && !memcmp(body + j, "patch=", 6))
				return 0;
		}
		start = body[i] == '\n';
	}
	return -4;
}

/* append "name - author\n" to out (n bytes, always ended) */
static void add_line(char *out, int n, int *used, const char *name, int nl, const char *auth, int al)
{
	char ln[200];
	int k;

	if (nl > 90)
		nl = 90;
	if (al > 90)
		al = 90;
	if (al > 0)
		k = snprintf(ln, sizeof ln, "%.*s - %.*s\n", nl, name, al, auth);
	else
		k = snprintf(ln, sizeof ln, "%.*s - author not named\n", nl, name);
	if (k < 0)
		return;
	if (*used + k >= n)
		k = n - 1 - *used;
	if (k <= 0)
		return;
	memcpy(out + *used, ln, (size_t)k);
	*used += k;
	out[*used] = 0;
}

int pn_credits(const char *body, int len, char *out, int n)
{
	const char *name = NULL, *auth = NULL;
	int nl = 0, al = 0, count = 0, used = 0, i = 0;

	if (!out || n <= 0)
		return 0;
	out[0] = 0;
	while (body && i < len)
	{
		int e = i, s = i, t;

		while (e < len && body[e] != '\n')
			e++;
		while (s < e && (body[s] == ' ' || body[s] == '\t'))
			s++;
		t = e;
		while (t > s && (body[t - 1] == '\r' || body[t - 1] == ' ' || body[t - 1] == '\t'))
			t--;
		if (t > s && body[s] == '[')
		{
			int c = s + 1;

			while (c < t && body[c] != ']')
				c++;
			if (c < t)
			{
				if (name)
					add_line(out, n, &used, name, nl, auth, al);
				name = body + s + 1;
				nl = c - s - 1;
				auth = NULL;
				al = 0;
				count++;
			}
		}
		else if (name && t - s > 7 && !memcmp(body + s, "author=", 7))
		{
			auth = body + s + 7;
			al = t - s - 7;
		}
		i = e + 1;
	}
	if (name)
		add_line(out, n, &used, name, nl, auth, al);
	return count;
}
#endif
