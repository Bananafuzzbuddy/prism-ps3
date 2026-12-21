/* 0.97 test 4: the per-game settings file (gameset.h). Plain C: host/gameset_test.c runs it on the PC. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "gameset.h"

unsigned gs_fnv(const char *s)
{
	unsigned h = 2166136261u;

	while (s && *s)
	{
		h ^= (unsigned char)*s++;
		h *= 16777619u;
	}
	return h;
}

static int safe_ch(char c)
{
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
}

void gs_key(const char *id, const char *name, int opl, char *out, int n)
{
	int i;

	if (n <= 0)
		return;
	if (opl || !id || !id[0])
	{
		snprintf(out, (size_t)n, "%s%08X", opl ? "OPL_" : "N_", gs_fnv(name ? name : ""));
		return;
	}
	for (i = 0; id[i] && i < n - 1 && i < GS_KEY_MAX - 1; i++)
		out[i] = safe_ch(id[i]) ? id[i] : '_';
	out[i] = 0;
	if (out[0] == '.')
		out[0] = '_';	/* never a hidden file, never ".." */
}

static int hashed(const char *key)
{
	return !strncmp(key, "N_", 2) || !strncmp(key, "OPL_", 4);
}

static void path_of(char *p, int n, const char *dir, const char *key, const char *ext)
{
	snprintf(p, (size_t)n, "%s/%s.txt%s", dir ? dir : GS_DIR, key, ext);
}

static int line_ok(const char *k, const char *v)
{
	size_t kl = strlen(k);

	if (!kl || kl >= GS_KMAX || strchr(k, '=') || strpbrk(k, "\r\n") || strlen(v) >= GS_VMAX || strpbrk(v, "\r\n"))
		return 0;
	return 1;
}

const char *gs_get(const gs_t *s, const char *k)
{
	int i;

	for (i = 0; i < s->n; i++)
		if (!strcmp(s->k[i], k))
			return s->v[i];
	return NULL;
}

int gs_set(gs_t *s, const char *k, const char *v)
{
	int i;

	if (!k || !line_ok(k, v ? v : "") || !strcmp(k, "ver") || !strcmp(k, "name"))
		return -1;
	for (i = 0; i < s->n; i++)
		if (!strcmp(s->k[i], k))
			break;
	if (!v || !v[0])
	{
		if (i < s->n)
		{
			for (; i < s->n - 1; i++)
			{
				memcpy(s->k[i], s->k[i + 1], GS_KMAX);
				memcpy(s->v[i], s->v[i + 1], GS_VMAX);
			}
			s->n--;
		}
		return 0;
	}
	if (i == s->n)
	{
		if (s->n >= GS_LINES)
			return -1;
		snprintf(s->k[i], GS_KMAX, "%s", k);
		s->n++;
	}
	snprintf(s->v[i], GS_VMAX, "%s", v);
	return 0;
}

/* the whole file into buf; its length, or -1 */
static int slurp(const char *p, char *buf, int cap)
{
	FILE *f = fopen(p, "rb");
	int n;

	if (!f)
		return -1;
	n = (int)fread(buf, 1, (size_t)cap, f);
	if (n == cap && fgetc(f) != EOF)
		n = -2;	/* too big */
	fclose(f);
	return n;
}

int gs_load(const char *dir, const char *key, const char *name, gs_t *s)
{
	char p[300], buf[GS_FILE_MAX + 1], *ln, *nx;
	int len, ver = 0, name_ok = !hashed(key);
	FILE *f;

	memset(s, 0, sizeof *s);
	path_of(p, sizeof p, dir, key, "");
	f = fopen(p, "rb");
	if (!f)
		return 1;
	fclose(f);
	len = slurp(p, buf, GS_FILE_MAX);
	if (len < 0)
		return -1;
	buf[len] = 0;
	for (ln = buf; ln && *ln; ln = nx)
	{
		char *eq;

		nx = strchr(ln, '\n');
		if (nx)
			*nx++ = 0;
		ln[strcspn(ln, "\r")] = 0;
		if (!ln[0] || ln[0] == '#')
			continue;
		eq = strchr(ln, '=');
		if (!eq)
			continue;
		*eq = 0;
		if (!strcmp(ln, "ver"))
			ver = atoi(eq + 1);
		else if (!strcmp(ln, "name"))
			name_ok = name_ok || (name && !strcmp(eq + 1, name));
		else
			(void)gs_set(s, ln, eq + 1);	/* a line that cannot be kept is passed over */
	}
	if (ver != 1 || !name_ok)
	{
		memset(s, 0, sizeof *s);
		return -1;
	}
	return 0;
}

static int render(char *buf, int cap, const char *name, const gs_t *s)
{
	int k, i;

	k = snprintf(buf, (size_t)cap, "ver=1\nname=%s\n", name ? name : "");
	for (i = 0; i < s->n && k < cap; i++)
		k += snprintf(buf + k, (size_t)(cap - k), "%s=%s\n", s->k[i], s->v[i]);
	return k < cap ? k : -1;
}

int gs_save(const gs_ops *o, const char *dir, const char *key, const char *name, const gs_t *s)
{
	char p[300], tmp[300], buf[GS_FILE_MAX + 1], back[GS_FILE_MAX + 1];
	int len, got;
	FILE *f;

	if (!key || !key[0] || (name && strpbrk(name, "\r\n")))
		return -1;
	path_of(p, sizeof p, dir, key, "");
	if (!s->n)
		return o->unlink(p);
	if (o->mkdir(dir ? dir : GS_DIR))
		return -1;
	len = render(buf, sizeof buf, name, s);
	if (len < 0 || len > GS_FILE_MAX)
		return -1;
	path_of(tmp, sizeof tmp, dir, key, ".new");
	f = fopen(tmp, "wb");
	if (!f)
		return -1;
	if ((int)fwrite(buf, 1, (size_t)len, f) != len)
	{
		fclose(f);
		o->unlink(tmp);
		return -1;
	}
	if (fclose(f) != 0)
	{
		o->unlink(tmp);
		return -1;
	}
	if (o->written)
		o->written(tmp);
	got = slurp(tmp, back, GS_FILE_MAX);
	if (got != len || memcmp(back, buf, (size_t)len))
	{
		o->unlink(tmp);
		return -1;
	}
	if (o->unlink(p) || o->rename(tmp, p))
	{
		o->unlink(tmp);
		return -1;
	}
	return 0;
}

int gs_reset(const gs_ops *o, const char *dir, const char *key)
{
	char p[300];

	path_of(p, sizeof p, dir, key, "");
	return o->unlink(p);
}

int gs_get_one(const char *dir, const char *key, const char *name, const char *k, char *out, int n)
{
	gs_t s;
	const char *v;

	if (n > 0)
		out[0] = 0;
	if (gs_load(dir, key, name, &s) != 0 || !(v = gs_get(&s, k)))
		return 0;
	snprintf(out, (size_t)n, "%s", v);
	return 1;
}

int gs_set_one(const gs_ops *o, const char *dir, const char *key, const char *name, const char *k, const char *v)
{
	gs_t s;

	if (gs_load(dir, key, name, &s) < 0)
		memset(&s, 0, sizeof s);	/* a broken file is replaced by a good one, not added to */
	if (gs_set(&s, k, v))
		return -1;
	return gs_save(o, dir, key, name, &s);
}

int gs_looks_like_id(const char *s)
{
	int i, len = (int)strlen(s), digits = 0;

	if (len < 9 || len > 11)
		return 0;
	for (i = 0; i < 4; i++)
		if (s[i] < 'A' || s[i] > 'Z')
			return 0;
	for (; i < len; i++)
	{
		if (s[i] >= '0' && s[i] <= '9')
			digits++;
		else if (s[i] != '_' && s[i] != '-' && s[i] != '.')
			return 0;
	}
	return digits >= 5;
}

/* one old line into the new file: only when the new file does not have that setting yet */
static int fill(const gs_ops *o, const char *dir, const char *oldkey, int opl, const char *k, const char *v)
{
	char key[GS_KEY_MAX];
	const char *name;
	gs_t s;
	int r;

	if (!v[0] || !line_ok(k, v))
		return 0;
	if (opl)
		gs_key(NULL, oldkey, 1, key, sizeof key);
	else if (gs_looks_like_id(oldkey))
		gs_key(oldkey, NULL, 0, key, sizeof key);
	else
		gs_key(NULL, oldkey, 0, key, sizeof key);
	name = hashed(key) ? oldkey : NULL;
	r = gs_load(dir, key, name, &s);
	if (r < 0 || gs_get(&s, k))
		return 0;	/* set already (or a file that is not this game's): the new file wins */
	if (gs_set(&s, k, v) || gs_save(o, dir, key, name, &s))
		return -1;
	return 1;
}

int gs_migrate(const gs_ops *o, const char *dir, const char *cp_file, const char *pspl_file)
{
	char mark[300], ln[400];
	FILE *f;
	int done = 0, bad = 0, r;

	if (!dir)
		dir = GS_DIR;
	snprintf(mark, sizeof mark, "%s/%s", dir, GS_MIGRATED);
	f = fopen(mark, "rb");
	if (f)
	{
		fclose(f);
		return 0;
	}
	if (o->mkdir(dir))
		return -1;
	f = cp_file ? fopen(cp_file, "rb") : NULL;
	if (f)
	{
		while (fgets(ln, sizeof ln, f))
		{
			char *t = strchr(ln, '\t');

			ln[strcspn(ln, "\r\n")] = 0;
			if (!t || t == ln)
				continue;
			*t = 0;
			if (!strncmp(ln, "OPL:", 4))
				r = fill(o, dir, ln + 4, 1, "card", t + 1);
			else
				r = fill(o, dir, ln, 0, "card", t + 1);
			if (r < 0)
				bad++;
			else
				done += r;
		}
		fclose(f);
	}
	f = pspl_file ? fopen(pspl_file, "rb") : NULL;
	if (f)
	{
		while (fgets(ln, sizeof ln, f))
		{
			char *eq;

			ln[strcspn(ln, "\r\n")] = 0;
			eq = strrchr(ln, '=');	/* as launch.c pl_read splits it */
			if (!eq || eq == ln)
				continue;
			*eq = 0;
			if (!strcmp(ln, "default"))
				continue;	/* the Settings default stays where Settings keeps it */
			if (strcmp(eq + 1, "remaster") && strcmp(eq + 1, "minis") && strcmp(eq + 1, "ppsspp"))
				continue;
			r = fill(o, dir, ln, 0, "pspl", eq + 1);
			if (r < 0)
				bad++;
			else
				done += r;
		}
		fclose(f);
	}
	if (bad)
		return -1;	/* not marked: tried again at the next start (filled lines are not written twice) */
	f = fopen(mark, "wb");
	if (!f)
		return -1;
	fputs("1\n", f);
	fclose(f);
	return done;
}
