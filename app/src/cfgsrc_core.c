/* See cfgsrc_core.h. */
#ifdef PRISM_CONFIG_FETCH
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "cfgsrc_core.h"

#define CS_MAX	4096	/* cfg_place.h CP_MAX */

const char *cs_parse(const char *t, cs_addr *a)
{
	int i, h, n;
	const char *q;

	memset(a, 0, sizeof *a);
	if (!strncasecmp(t, "https://", 8))
		t += 8;
	else if (!strncasecmp(t, "http://", 7))
		return "Prism only uses https. Type the address without http:// in front.";
	else if (strstr(t, "://"))
		return "Prism only uses https addresses.";
	n = (int)strlen(t);
	if (!n)
		return "No address is set.";
	if (n > CS_TEXT)
		return "The address is too long.";
	for (i = 0; i < n; i++)
		if (t[i] <= ' ' || t[i] > '~' || strchr("#\\\"<>", t[i]))
			return "The address has a letter that cannot be used.";
	h = (int)strcspn(t, "/?");
	if (h >= (int)sizeof a->host)
		return "The site's name is too long.";
	for (i = 0; i < h; i++)
	{
		int c = t[i] >= 'A' && t[i] <= 'Z' ? t[i] + 32 : t[i];

		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.'))
			return "The site's name has a letter that cannot be used.";
		a->host[i] = (char)c;
	}
	if (!strchr(a->host, '.') || a->host[0] == '.' || a->host[h - 1] == '.' || strstr(a->host, ".."))
		return "That is not a site's name.";
	if (strstr(t + h, "/.."))
		return "The address may not have \"..\" in it.";
	q = strchr(t + h, '?');
	if (q && t[n - 1] != '=')
		return "An address with a ? must end with =, where the game's serial goes.";
	snprintf(a->path, sizeof a->path, "%s%s%s", t[h] == '/' ? "" : "/", t + h, q || t[n - 1] == '/' || h == n ? "" : "/");
	return NULL;
}

int cs_file_line(const char *t, char *out, int n)
{
	int k, e;

	for (; *t; t += e + (t[e] != 0))
	{
		e = (int)strcspn(t, "\n");
		k = (int)strspn(t, " \t");
		if (k >= e || t[k] == '#' || t[k] == '\r')
			continue;
		snprintf(out, (size_t)n, "%.*s", e - k, t + k);
		for (k = (int)strlen(out); k && strchr(" \t\r", out[k - 1]); k--)
			out[k - 1] = 0;
		return 1;
	}
	out[0] = 0;
	return 0;
}

void cs_request(const cs_addr *a, const char *serial, char *out, int n)
{
	snprintf(out, (size_t)n, "%s%s.CONFIG", a->path, serial);
}

const char *cs_accept(const unsigned char *b, int len)
{
	if (len < 8)
		return "The site sent nothing that can be used.";
	if (len > CS_MAX)
		return "The file is too big for a config.";
	if ((b[0] != 0x3d && b[0] != 0x0a) || b[1] || b[2] || b[3])	/* every file of the public pack starts with one of these */
		return "The site sent something that is not a config file.";
	return NULL;
}
#endif
