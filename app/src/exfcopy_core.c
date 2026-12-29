/* 0.99: the rules of copying a PS1 / PSP / PS3 image from an exFAT part (exfcopy_core.h). No console call here. */
#include <stdio.h>
#include <string.h>
#include "exfcopy_core.h"

#define PATH_MAX_	300

static char cue_text[EXFC_CUE_MAX];

const char *exfc_sub(int plat)
{
	return plat == EXFC_PS1 ? "PSXISO" : plat == EXFC_PSP ? "PSPISO" : plat == EXFC_PS3 ? "PS3ISO" : NULL;
}

static int fold(int c)
{
	return c >= 'a' && c <= 'z' ? c - 32 : c;
}

static int same_name(const char *a, const char *b)
{
	for (; *a && *b; a++, b++)
		if (fold((unsigned char)*a) != fold((unsigned char)*b))
			return 0;
	return !*a && !*b;
}

static int name_ok(const char *nm)
{
	return nm[0] && !strchr(nm, '/') && !strchr(nm, '\\') && !strstr(nm, "..");
}

int exfc_split(const char *gpath, char *dir, int dn, char *name, int nn)
{
	const char *a, *b;

	if (!gpath || gpath[0] != '/' || strstr(gpath, ".."))
		return EXFC_E_PATH;
	a = strchr(gpath + 1, '/');		/* after the device */
	if (!a || a == gpath + 1)
		return EXFC_E_PATH;
	b = strchr(a + 1, '/');			/* after the folder */
	if (!b || b == a + 1 || !b[1] || strchr(b + 1, '/'))
		return EXFC_E_PATH;
	if ((int)(b - a) >= dn || (int)strlen(b + 1) >= nn)
		return EXFC_E_PATH;
	memcpy(dir, a, (size_t)(b - a));
	dir[b - a] = 0;
	strcpy(name, b + 1);
	return name_ok(name) ? 0 : EXFC_E_PATH;
}

int exfc_cue_names(const char *text, uint32_t len, char (*out)[EXFC_NAME], int max, int *skipped)
{
	uint32_t i = 0;
	int n = 0, k;

	if (skipped)
		*skipped = 0;
	while (i < len)
	{
		uint32_t e = i;
		char nm[EXFC_NAME];
		int cut = 0, m = 0;

		while (e < len && text[e] != '\n' && text[e] != '\r')
			e++;
		while (i < e && (text[i] == ' ' || text[i] == '\t'))
			i++;
		if (e - i > 5 && fold((unsigned char)text[i]) == 'F' && fold((unsigned char)text[i + 1]) == 'I'
		    && fold((unsigned char)text[i + 2]) == 'L' && fold((unsigned char)text[i + 3]) == 'E'
		    && (text[i + 4] == ' ' || text[i + 4] == '\t'))
		{
			i += 5;
			while (i < e && (text[i] == ' ' || text[i] == '\t'))
				i++;
			if (i < e && text[i] == '"')
			{
				for (i++; i < e && text[i] != '"'; i++)
				{
					if (m < EXFC_NAME - 1)
						nm[m++] = text[i];
					else
						cut = 1;
				}
			}
			else
				for (; i < e && (unsigned char)text[i] > ' '; i++)
				{
					if (m < EXFC_NAME - 1)
						nm[m++] = text[i];
					else
						cut = 1;
				}
			nm[m] = 0;
			if (cut || !name_ok(nm))
			{
				if (skipped)
					(*skipped)++;
			}
			else
			{
				for (k = 0; k < n; k++)
					if (same_name(out[k], nm))
						break;
				if (k == n && n < max)
					strcpy(out[n++], nm);
			}
		}
		i = e;
		while (i < len && (text[i] == '\n' || text[i] == '\r'))
			i++;
	}
	return n;
}

static void say(const exfc_io *io, const char *a, const char *b, long long v)
{
	char ln[EXFC_NAME + 120];

	if (!io->log)
		return;
	snprintf(ln, sizeof ln, "  %.90s%.199s (%lld)", a, b ? b : "", v);
	io->log(io->ctx, ln);
}

/* the file `name` of the set's folder, opened on the source. 0 and *size, or EXFC_E_PATH / EXFC_E_OPEN */
static int open_src(const exfc_io *io, const exfc_set *s, const char *name, uint64_t *size)
{
	char rel[PATH_MAX_];

	*size = 0;
	if (snprintf(rel, sizeof rel, "%s/%s", s->dir, name) >= (int)sizeof rel)
		return EXFC_E_PATH;
	if (io->src_open(io->ctx, rel, size) != 0 || !*size)
		return EXFC_E_OPEN;
	return 0;
}

/* 1 added, 0 not there (or already in the set), negative an error */
static int add(const exfc_io *io, exfc_set *s, const char *name)
{
	uint64_t size;
	int i, r;

	for (i = 0; i < s->n; i++)
		if (same_name(s->f[i].name, name))
			return 0;
	if (strlen(name) >= EXFC_NAME)
		return EXFC_E_PATH;
	r = open_src(io, s, name, &size);
	if (r == EXFC_E_PATH)
		return r;
	if (r)
		return 0;
	if (s->n >= EXFC_MAX)
		return EXFC_E_MANY;
	strcpy(s->f[s->n].name, name);
	s->f[s->n].size = size;
	s->f[s->n].made = 0;
	s->n++;
	s->total += size;
	if (size > s->biggest)
		s->biggest = size;
	say(io, "file ", name, (long long)size);
	return 1;
}

/* name with its last extension replaced by ext (".cue"); 0 when it does not fit */
static int with_ext(char *out, int n, const char *name, const char *ext)
{
	const char *dot = strrchr(name, '.');
	int k = dot && dot != name ? (int)(dot - name) : (int)strlen(name);

	return snprintf(out, (size_t)n, "%.*s%s", k, name, ext) < n;
}

int exfc_plan(const exfc_io *io, int plat, const char *gpath, exfc_set *s)
{
	char name[EXFC_NAME], other[EXFC_NAME];
	const char *sub = exfc_sub(plat);
	int r;

	memset(s, 0, sizeof *s);
	if (!sub)
		return EXFC_E_PATH;
	r = exfc_split(gpath, s->dir, (int)sizeof s->dir, name, (int)sizeof name);
	if (r)
		return r;
	if (!same_name(s->dir + 1, sub))
		return EXFC_E_PATH;
	s->plat = plat;
	strcpy(s->sub, sub);
	r = add(io, s, name);
	if (r <= 0)
		return r ? r : EXFC_E_OPEN;
	if (plat == EXFC_PSP)
	{
		static const char *const ext[] = { ".png", ".jpg" };
		int i;

		for (i = 0; i < 2; i++)
			if (with_ext(other, sizeof other, name, ext[i]) && (r = add(io, s, other)) < 0)
				return r;
	}
	if (plat == EXFC_PS1 && with_ext(other, sizeof other, name, ".cue"))
	{
		static char names[EXFC_MAX][EXFC_NAME];
		uint64_t size = 0;
		int n, i, skipped = 0;

		r = add(io, s, other);
		if (r < 0)
			return r;
		if (r == 1)
		{
			size = s->f[s->n - 1].size;	/* add() left the .cue open */
			if (size > EXFC_CUE_MAX)
			{
				say(io, "the .cue is too big to be one: copied, not read ", other, (long long)size);
				return 0;
			}
			if (io->src_read(io->ctx, 0, cue_text, (uint32_t)size) != 0)
				return EXFC_E_READ;
			n = exfc_cue_names(cue_text, (uint32_t)size, names, EXFC_MAX, &skipped);
			for (i = 0; i < n; i++)
			{
				int j, have = 0;

				for (j = 0; j < s->n; j++)
					have |= same_name(s->f[j].name, names[i]);
				if (have)
					continue;
				r = add(io, s, names[i]);
				if (r < 0)
					return r;
				if (r == 0)
				{
					if (!s->n_missing)
						strcpy(s->missing, names[i]);
					s->n_missing++;
					say(io, "the .cue names a file that is not there: ", names[i], 0);
				}
			}
			if (skipped)
				say(io, "names in the .cue left out (a folder in them, or too long)", NULL, skipped);
		}
	}
	return 0;
}

static int dst_path(char *out, int n, const char *dir, const char *name, const char *tail)
{
	return snprintf(out, (size_t)n, "%s/%s%s", dir, name, tail) < n ? 0 : EXFC_E_PATH;
}

int exfc_there(const exfc_io *io, const exfc_set *s, const char *dst_dir)
{
	char p[PATH_MAX_];

	if (s->n < 1 || dst_path(p, sizeof p, dst_dir, s->f[0].name, ""))
		return 0;
	return io->dst_exists(io->ctx, p) ? 1 : 0;
}

int exfc_sweep(const exfc_io *io, const exfc_set *s, const char *dst_dir)
{
	char part[PATH_MAX_];
	int i, n = 0;

	for (i = 0; i < s->n; i++)
	{
		if (dst_path(part, sizeof part, dst_dir, s->f[i].name, ".part") || !io->dst_exists(io->ctx, part))
			continue;
		io->dst_unlink(io->ctx, part);
		if (io->dst_exists(io->ctx, part))
		{
			/* the log says what happened, not what was tried; the copy itself writes over it or names it */
			say(io, "a .part left by a copy that was cut off is still there, it could not be deleted: ", s->f[i].name, 0);
			continue;
		}
		say(io, "a .part left by a copy that was cut off, taken away: ", s->f[i].name, 0);
		n++;
	}
	return n;
}

static void undo(const exfc_io *io, exfc_set *s, const char *dst_dir)
{
	char p[PATH_MAX_];
	int i;

	for (i = 0; i < s->n; i++)
	{
		if (s->f[i].made == 1 && !dst_path(p, sizeof p, dst_dir, s->f[i].name, ".part"))
			io->dst_unlink(io->ctx, p);
		else if (s->f[i].made == 2 && !dst_path(p, sizeof p, dst_dir, s->f[i].name, ""))
			io->dst_unlink(io->ctx, p);
		s->f[i].made = 0;
	}
}

int exfc_copy(const exfc_io *io, exfc_set *s, const char *dst_dir, void *buf, uint32_t buf_n, uint64_t *done,
	char *bad, int bad_n)
{
	char p[PATH_MAX_], part[PATH_MAX_];
	int i, k, r = 0;

	*done = 0;
	if (bad_n > 0)
		bad[0] = 0;
	if (s->n < 1 || !buf || !buf_n)
		return EXFC_E_PATH;
	for (i = 0; i < s->n; i++)
	{
		s->f[i].made = 0;
		if (dst_path(part, sizeof part, dst_dir, s->f[i].name, ".part"))
		{
			snprintf(bad, (size_t)bad_n, "%s", s->f[i].name);
			return EXFC_E_PATH;	/* before anything is made */
		}
	}
	if (exfc_there(io, s, dst_dir))
	{
		snprintf(bad, (size_t)bad_n, "%s", s->f[0].name);
		return EXFC_THERE;
	}
	for (i = 0; i < s->n && !r; i++)
	{
		uint64_t size = 0, off;

		dst_path(p, sizeof p, dst_dir, s->f[i].name, "");
		dst_path(part, sizeof part, dst_dir, s->f[i].name, ".part");
		if (i > 0 && io->dst_exists(io->ctx, p))
		{
			/* a file of that name was there before this copy: it stays as it is */
			say(io, "already on the target, left as it is: ", s->f[i].name, 0);
			*done += s->f[i].size;
			continue;
		}
		r = open_src(io, s, s->f[i].name, &size);
		if (!r && size != s->f[i].size)
			r = EXFC_E_SIZE;
		if (!r && io->dst_exists(io->ctx, part))
			say(io, "a .part left by a copy that was cut off, written over: ", s->f[i].name, 0);
		if (!r && io->dst_create(io->ctx, part) != 0)
			r = EXFC_E_MAKE;
		if (r)
		{
			snprintf(bad, (size_t)bad_n, "%s", s->f[i].name);
			break;
		}
		s->f[i].made = 1;
		for (off = 0; off < size && !r; )
		{
			uint32_t n = size - off < buf_n ? (uint32_t)(size - off) : buf_n;

			if (io->src_read(io->ctx, off, buf, n) != 0)
				r = EXFC_E_READ;
			else if (io->dst_write(io->ctx, buf, n) != 0)
				r = EXFC_E_WRITE;
			else
			{
				off += n;
				*done += n;
				if (io->tick && io->tick(io->ctx, s->f[i].name, *done, s->total))
					r = EXFC_E_STOP;
			}
		}
		if (io->dst_close(io->ctx) != 0 && !r)
			r = EXFC_E_WRITE;
		if (r)
			snprintf(bad, (size_t)bad_n, "%s", s->f[i].name);
	}
	/* every file is whole as a .part: the names, the image's last */
	for (k = 1; k <= s->n && !r; k++)
	{
		i = k < s->n ? k : 0;
		if (s->f[i].made != 1)
			continue;
		dst_path(p, sizeof p, dst_dir, s->f[i].name, "");
		dst_path(part, sizeof part, dst_dir, s->f[i].name, ".part");
		if (io->dst_rename(io->ctx, part, p) != 0)
		{
			r = EXFC_E_RENAME;
			snprintf(bad, (size_t)bad_n, "%s", s->f[i].name);
		}
		else
			s->f[i].made = 2;
	}
	if (r)
	{
		say(io, "stopped at ", bad, r);
		undo(io, s, dst_dir);
	}
	return r;
}
