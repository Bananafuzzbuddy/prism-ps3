/* See filesrc_core.h. */
#ifdef PRISM_FILE_FETCH
#include <stdio.h>
#include <string.h>
#include "filesrc_core.h"
#include "pn_fetch_core.h"	/* pn_path */
#include "cht_core.h"

static int serial_ok(const char *s)	/* SLUS_212.43 and nothing else: it goes into an address and a file name */
{
	int i;

	if (strlen(s) != 11)
		return 0;
	for (i = 0; i < 11; i++)
		if (i < 4 ? s[i] < 'A' || s[i] > 'Z' : i == 4 ? s[i] != '_' : i == 8 ? s[i] != '.' : s[i] < '0' || s[i] > '9')
			return 0;
	return 1;
}

int fs_file_name(int kind, const char *serial, unsigned crc, char *out, int n)
{
	pn_src s;
	char tmp[96];
	int k;

	if (!serial_ok(serial))
		return -1;
	if (kind == FS_CHEAT)
		k = snprintf(tmp, sizeof tmp, "%s.cht", serial);
	else
	{
		memset(&s, 0, sizeof s);
		strcpy(s.prefix, "/");
		k = pn_path(&s, serial, (uint32_t)crc, tmp, sizeof tmp);	/* "/SLUS-21243_01B2FA7F.pnach" */
		if (k < 2)
			return -1;
		memmove(tmp, tmp + 1, (size_t)k);
		k--;
	}
	if (k >= n)
		return -2;
	memcpy(out, tmp, (size_t)k + 1);
	return k;
}

int fs_request(const cs_addr *a, const char *file, char *out, int n)
{
	int k = snprintf(out, (size_t)n, "%s%s", a->path, file);

	return k < n ? k : -1;
}

int fs_accept(int kind, const char *b, int len)
{
	static cht_file f;
	int i, start = 1;

	if (!b || len <= 0)
		return FS_BLANK;
	if (len > FS_BODY_MAX)
		return FS_BIG;
	for (i = 0; i < len; i++)
	{
		unsigned char c = (unsigned char)b[i];

		if (c == 0 || (c < 32 && c != '\n' && c != '\r' && c != '\t'))
			return FS_NOT;
	}
	for (i = 0; i < len && (b[i] == ' ' || b[i] == '\t' || b[i] == '\r' || b[i] == '\n'); i++)
		;
	if (i < len && (b[i] == '<' || (len - i >= 3 && !memcmp(b + i, "404", 3))))
		return FS_NOT;
	if (kind == FS_CHEAT)
	{
		if (cht_parse(&f, b, len) < 1)	/* a cheat is a name with a code line under it: one at least */
			return FS_EMPTY;
		return f.encrypted ? FS_ENCRYPTED : FS_OK;
	}
	for (i = 0; i < len; i++)
	{
		if (start)
		{
			int j = i;

			while (j < len && (b[j] == ' ' || b[j] == '\t'))
				j++;
			if (len - j >= 6 && !memcmp(b + j, "patch=", 6))
				return FS_OK;
		}
		start = b[i] == '\n';
	}
	return FS_EMPTY;
}

const char *fs_why(int kind, int code)
{
	switch (code)
	{
	case FS_OK:
		return NULL;
	case FS_BLANK:
		return "The site sent an empty answer.";
	case FS_BIG:
		return "The site's file is too big for Prism (240 KB or more).";
	case FS_EMPTY:
		return kind == FS_PATCH ? "The site's file has no patch line in it, so there is nothing Prism can use."
			: "The site's file has no cheat code in it that Prism can read.";
	case FS_ENCRYPTED:
		return "The cheat file's codes are encrypted. Prism reads raw codes only.";
	default:
		return kind == FS_PATCH ? "The site sent something that is not a patch file." : "The site sent something that is not a cheat file.";
	}
}
#endif
