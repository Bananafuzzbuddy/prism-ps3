/* dnsfind_core.h */
#include <stdio.h>
#include <string.h>
#include "dnsfind_core.h"

int df_ip(const char *s, unsigned char out[4])
{
	int k, v, d;

	for (k = 0; k < 4; k++)
	{
		if (*s < '0' || *s > '9')
			return 0;
		for (v = 0, d = 0; *s >= '0' && *s <= '9'; s++, d++)
		{
			v = v * 10 + (*s - '0');
			if (v > 255 || d >= 3)
				return 0;
		}
		out[k] = (unsigned char)v;
		if (k < 3 && *s++ != '.')
			return 0;
	}
	return *s == 0;
}

int df_query(unsigned char *out, int size, unsigned id, const char *name)
{
	int k = 12, len;
	const char *dot;

	if (size < 12 || !name[0])
		return -1;
	memset(out, 0, 12);
	out[0] = (unsigned char)(id >> 8);
	out[1] = (unsigned char)id;
	out[2] = 0x01;	/* a standard question, recursion wanted */
	out[5] = 1;	/* one question */
	while (*name)
	{
		dot = strchr(name, '.');
		len = dot ? (int)(dot - name) : (int)strlen(name);
		if (len < 1 || len > 63 || k + 1 + len > size)
			return -1;	/* an empty label ("a..b", a dot at an end) or one too long */
		out[k++] = (unsigned char)len;
		memcpy(out + k, name, (size_t)len);
		k += len;
		name += len;
		if (*name == '.' && !*++name)
			return -1;
	}
	if (k + 5 > size)
		return -1;
	out[k++] = 0;	/* the root */
	out[k++] = 0;
	out[k++] = 1;	/* type A */
	out[k++] = 0;
	out[k++] = 1;	/* class IN */
	return k;
}

int df_reply(const unsigned char *b, int n, unsigned id)
{
	if (n < 12 || b[0] != (unsigned char)(id >> 8) || b[1] != (unsigned char)id)
		return -1;
	if (!(b[2] & 0x80) || (b[2] & 0x78))
		return -1;	/* a question, or not a standard query's reply */
	return b[3] & 15;
}

void df_state_text(int st, int ms, char *out, int n)
{
	if (st == DF_ST_UP)
		snprintf(out, (size_t)n, "answers, %d ms", ms < 0 ? 0 : ms > 9999 ? 9999 : ms);
	else
		snprintf(out, (size_t)n, "%s", st == DF_ST_BUSY ? "asking..." : st == DF_ST_DOWN ? "no answer" : st == DF_ST_NONET ? "no network"
			: st == DF_ST_BADIP ? "bad address" : "not asked");
}

int df_ask_core(const df_ops *o, void *ctx, const unsigned char ip[4], unsigned id, int *ms, int *code)
{
	unsigned char q[DF_PKT], b[DF_PKT], from[4];
	const int n = df_query(q, sizeof q, id, DF_ASK);
	const unsigned t0 = o->now_ms(ctx);
	int st = DF_ST_DOWN, r, c;

	*ms = 0;
	*code = -1;
	if (n < 0 || o->send(ctx, q, n) != 0)
		return DF_ST_NONET;
	while (o->now_ms(ctx) - t0 < DF_WAIT_MS)
	{
		memset(from, 0, sizeof from);
		r = o->recv(ctx, b, sizeof b, from);
		if (r <= 0)
		{
			o->nap(ctx);
			continue;
		}
		if (memcmp(from, ip, 4))
			continue;	/* somebody else's packet */
		c = df_reply(b, r, id);
		if (c >= 0)
		{
			*code = c;
			st = DF_ST_UP;
			break;
		}
	}
	*ms = (int)(o->now_ms(ctx) - t0);
	return st;
}

int df_lines(df_line *out, int max, const unsigned char *has_dns, int npresets, int ngames)
{
	int n = 0, k;

	for (k = 0; k < npresets && n < max; k++)
		if (has_dns[k])
		{
			out[n].kind = DF_L_SERVER;
			out[n++].ref = (short)k;
		}
	if (n < max)
	{
		out[n].kind = DF_L_HEAD;
		out[n++].ref = (short)(ngames > DF_GAMES ? DF_GAMES : ngames < 0 ? 0 : ngames);	/* how many games follow */
	}
	for (k = 0; k < ngames && k < DF_GAMES && n < max; k++)
	{
		out[n].kind = DF_L_GAME;
		out[n++].ref = (short)k;
	}
	return n;
}

int df_step(const df_line *l, int n, int sel, int dir)
{
	int k, at = sel;

	for (k = 0; k < n; k++)
	{
		at = (at + (dir < 0 ? n - 1 : 1)) % n;
		if (l[at].kind != DF_L_HEAD)
			return at;
	}
	return sel;
}

int df_first(const df_line *l, int n)
{
	int k;

	for (k = 0; k < n; k++)
		if (l[k].kind != DF_L_HEAD)
			return k;
	return 0;
}
