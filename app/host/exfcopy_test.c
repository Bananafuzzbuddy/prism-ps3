/* 0.99: src/exfcopy_core.c on the PC (host/exfcopy_test.sh builds and runs it in WSL).
 *   exfcopy_test unit                               the rules against a stand-in source and target held in memory,
 *                                                   with every kind of failure planted in turn
 *   exfcopy_test copy <image> <plat> <path> <dir>   the game at <path> ("/dev_sd/PS3ISO/x.iso"; plat 1 PS1, 2 PSP,
 *                                                   3 PS3) read from the card image by the app's own reader
 *                                                   (lr_fs.c: lr_fs_open_exfat, lr_file_read) into the folder <dir>
 * A line "PASS ..." or "FAIL ..." per rule; exit 0 only when none failed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/stat.h>
#include <unistd.h>
#include "exfcopy_core.h"

static int n_pass, n_fail;
static void check(int ok, const char *what)
{
	printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
	if (ok)
		n_pass++;
	else
		n_fail++;
}

/* ------------------------------------------------------------------ the stand-ins */
typedef struct
{
	char path[340];
	unsigned char *d;
	uint64_t n;
	int old;	/* target: it was there before the copy began */
} ffile;

static ffile src[200], dst[260];
static int nsrc, ndst, cur = -1, wr = -1;
/* planted failures (0 / -1 = none) */
static int f_open_k, f_create_k, f_close_k, f_rename_k, f_tick_k, f_read_file = -1, f_unlink;	/* f_unlink: no unlink works */
static int64_t f_read_off = -1, f_write_after = -1;
/* what happened */
static int c_open, c_create, c_close, c_rename, c_unlink, c_tick, c_touch_old;
static uint64_t c_written, last_done;
static int tick_back;
static char renames[400][340];

static int up(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static int same(const char *a, const char *b)
{
	for (; *a && *b; a++, b++)
		if (up((unsigned char)*a) != up((unsigned char)*b))
			return 0;
	return !*a && !*b;
}

static void put_src(const char *rel, uint64_t n, unsigned seed)
{
	ffile *f = &src[nsrc++];
	uint64_t i;

	snprintf(f->path, sizeof f->path, "%s", rel);
	f->n = n;
	f->d = (unsigned char *)malloc(n ? n : 1);
	for (i = 0; i < n; i++)
	{
		seed = seed * 1103515245u + 12345u;
		f->d[i] = (unsigned char)(seed >> 16);
	}
}

static void put_src_text(const char *rel, const char *text)
{
	ffile *f = &src[nsrc++];

	snprintf(f->path, sizeof f->path, "%s", rel);
	f->n = strlen(text);
	f->d = (unsigned char *)malloc(f->n + 1);
	memcpy(f->d, text, f->n + 1);
}

static int find_dst(const char *p)
{
	int i;

	for (i = 0; i < ndst; i++)
		if (same(dst[i].path, p))	/* FAT32 names are caseless too */
			return i;
	return -1;
}

static void put_dst(const char *p, const char *text)
{
	ffile *f = &dst[ndst++];

	snprintf(f->path, sizeof f->path, "%s", p);
	f->n = strlen(text);
	f->d = (unsigned char *)malloc(f->n + 1);
	memcpy(f->d, text, f->n + 1);
	f->old = 1;
}

static int s_open(void *c, const char *rel, uint64_t *size)
{
	int i;

	(void)c;
	c_open++;
	cur = -1;
	if (f_open_k && c_open == f_open_k)
		return -5;
	for (i = 0; i < nsrc; i++)
		if (same(src[i].path, rel))
		{
			cur = i;
			*size = src[i].n;
			return 0;
		}
	return -2;
}

static int s_read(void *c, uint64_t off, void *buf, uint32_t n)
{
	(void)c;
	if (cur < 0 || off + n > src[cur].n)
		return -1;
	if (cur == f_read_file && f_read_off >= 0 && off + n > (uint64_t)f_read_off)
		return -6;
	memcpy(buf, src[cur].d + off, n);
	return 0;
}

static int d_exists(void *c, const char *p) { (void)c; return find_dst(p) >= 0; }

static int d_create(void *c, const char *p)
{
	int i = find_dst(p);

	(void)c;
	c_create++;
	if (f_create_k && c_create == f_create_k)
		return -1;
	if (i >= 0)
	{
		if (dst[i].old)
			c_touch_old++;
		dst[i].n = 0;
	}
	else
	{
		i = ndst++;
		memset(&dst[i], 0, sizeof dst[i]);
		snprintf(dst[i].path, sizeof dst[i].path, "%s", p);
		dst[i].d = (unsigned char *)malloc(1);
	}
	wr = i;
	return 0;
}

static int d_write(void *c, const void *buf, uint32_t n)
{
	(void)c;
	if (wr < 0)
		return -1;
	if (f_write_after >= 0 && c_written + n > (uint64_t)f_write_after)
		return -3;
	dst[wr].d = (unsigned char *)realloc(dst[wr].d, dst[wr].n + n + 1);
	memcpy(dst[wr].d + dst[wr].n, buf, n);
	dst[wr].n += n;
	c_written += n;
	return 0;
}

static int d_close(void *c)
{
	(void)c;
	c_close++;
	wr = -1;
	return f_close_k && c_close == f_close_k ? -1 : 0;
}

static void drop(int i)
{
	free(dst[i].d);
	dst[i] = dst[--ndst];
}

static int d_rename(void *c, const char *from, const char *to)
{
	int a = find_dst(from), b = find_dst(to);

	(void)c;
	c_rename++;
	if (f_rename_k && c_rename == f_rename_k)
		return -1;
	if (a < 0)
		return -2;
	if (b >= 0)
	{
		if (dst[b].old)
			c_touch_old++;
		return -3;	/* the console's rename does not replace */
	}
	snprintf(renames[c_rename], sizeof renames[0], "%s", to);
	snprintf(dst[a].path, sizeof dst[a].path, "%s", to);
	return 0;
}

static void d_unlink(void *c, const char *p)
{
	int i = find_dst(p);

	(void)c;
	c_unlink++;
	if (i < 0 || f_unlink)
		return;
	if (dst[i].old)
		c_touch_old++;
	drop(i);
}

static int d_tick(void *c, const char *name, uint64_t done, uint64_t total)
{
	(void)c; (void)name;
	c_tick++;
	if (done < last_done || done > total)
		tick_back = 1;
	last_done = done;
	return f_tick_k && c_tick == f_tick_k;
}

static int c_log_over, c_log_away, c_log_stay;
static void d_log(void *c, const char *l)
{
	(void)c;
	c_log_over += strstr(l, "written over: ") != NULL;
	c_log_away += strstr(l, "taken away: ") != NULL;
	c_log_stay += strstr(l, "could not be deleted: ") != NULL;
}

static const exfc_io fio = { NULL, s_open, s_read, d_exists, d_create, d_write, d_close, d_rename, d_unlink, d_tick, d_log };

static void reset(void)
{
	int i;

	for (i = 0; i < nsrc; i++)
		free(src[i].d);
	for (i = 0; i < ndst; i++)
		free(dst[i].d);
	nsrc = ndst = 0;
	cur = wr = -1;
	f_open_k = f_create_k = f_close_k = f_rename_k = f_tick_k = 0;
	f_read_file = -1;
	f_read_off = f_write_after = -1;
	c_open = c_create = c_close = c_rename = c_unlink = c_tick = c_touch_old = 0;
	c_written = last_done = 0;
	tick_back = 0;
	c_log_over = c_log_away = c_log_stay = 0;
}

static void clear_counts(void)
{
	c_open = c_create = c_close = c_rename = c_unlink = c_tick = c_touch_old = 0;
	c_written = last_done = 0;
	tick_back = 0;
	c_log_over = c_log_away = c_log_stay = 0;
}

/* 1 = the two games ps1_world() put on the target are there, as they were */
static int kept(void)
{
	int a = find_dst("/t/PSXISO/Keep.bin"), b = find_dst("/t/PSXISO/Keep.cue");

	return a >= 0 && b >= 0 && dst[a].old && dst[b].old && !strcmp((char *)dst[a].d, "a game that was there")
		&& !strcmp((char *)dst[b].d, "its cue");
}

static uint64_t sum_files(const ffile *f, int n)
{
	uint64_t h = 0xCBF29CE484222325ull, i;
	int k;

	for (k = 0; k < n; k++)
	{
		const char *p;

		for (p = f[k].path; *p; p++)
			h = (h ^ (unsigned char)up(*p)) * 0x100000001B3ull;
		for (i = 0; i < f[k].n; i++)
			h = (h ^ f[k].d[i]) * 0x100000001B3ull;
		h = (h ^ 0xFF) * 0x100000001B3ull;
	}
	return h;
}

/* the target as a set of (name, bytes), whatever order the entries are in */
static uint64_t sum_dst(void)
{
	uint64_t x = 0;
	int k;

	for (k = 0; k < ndst; k++)
		x += sum_files(&dst[k], 1) * 31 + dst[k].n;
	return x + (uint64_t)ndst * 1000003u;
}

static int dst_is(const char *p, const char *rel)
{
	int a = find_dst(p), i;

	for (i = 0; i < nsrc; i++)
		if (same(src[i].path, rel))
			break;
	return a >= 0 && i < nsrc && dst[a].n == src[i].n && !memcmp(dst[a].d, src[i].d, src[i].n);
}

static int any_part(void)
{
	int i;

	for (i = 0; i < ndst; i++)
	{
		size_t l = strlen(dst[i].path);

		if (l > 5 && !strcmp(dst[i].path + l - 5, ".part"))
			return 1;
	}
	return 0;
}

/* the PS1 game every failure is planted in: an image, its .cue, two more tracks, one named file missing */
#define CUE	"FILE \"Game (Track 1).bin\" BINARY\r\n  TRACK 01 MODE2/2352\r\n    INDEX 01 00:00:00\r\n" \
		"FILE \"Game (Track 2).bin\" BINARY\r\n  TRACK 02 AUDIO\r\nFILE \"Game (Track 3).bin\" BINARY\r\n" \
		"FILE \"Game (Track 4).bin\" BINARY\r\n"
static void ps1_world(void)
{
	reset();
	put_src("/PSXISO/Game (Track 1).bin", 5000, 1);
	put_src_text("/PSXISO/Game (Track 1).cue", CUE);
	put_src("/PSXISO/Game (Track 2).bin", 3001, 2);
	put_src("/PSXISO/Game (Track 3).bin", 777, 3);
	put_src("/PSXISO/Other.bin", 900, 4);
	put_src("/PS3ISO/Game (Track 2).bin", 55, 5);	/* the same name in another folder is another file */
	put_dst("/t/PSXISO/Keep.bin", "a game that was there");
	put_dst("/t/PSXISO/Keep.cue", "its cue");
}
#define PS1_PATH "/dev_sd/PSXISO/Game (Track 1).bin"

static void fail_case(const char *what, int want)
{
	static exfc_set s;
	unsigned char buf[512];
	uint64_t done = 0, before, srcsum;
	char bad[EXFC_NAME], ln[200];
	int r, r2;

	/* the caller has built ps1_world() and planted one failure */
	{
		int ko = f_open_k;

		f_open_k = 0;
		r = exfc_plan(&fio, EXFC_PS1, PS1_PATH, &s);
		f_open_k = ko;
	}
	clear_counts();
	before = sum_dst();
	srcsum = sum_files(src, nsrc);
	r2 = exfc_copy(&fio, &s, "/t/PSXISO", buf, sizeof buf, &done, bad, sizeof bad);
	snprintf(ln, sizeof ln, "%s: ends %d, the target is exactly as before, no .part, nothing old touched, source unread-only (got %d, plan %d)",
		what, want, r2, r);
	check(r == 0 && r2 == want && sum_dst() == before && !any_part() && !c_touch_old && sum_files(src, nsrc) == srcsum && bad[0], ln);
}

static int unit(void)
{
	static exfc_set s;
	static char names[EXFC_MAX][EXFC_NAME];
	char dir[16], name[EXFC_NAME], bad[EXFC_NAME];
	unsigned char buf[512];
	uint64_t done;
	int r, n, sk, i, k;

	/* ---- paths ---- */
	check(exfc_split("/dev_sd/PS3ISO/Borderlands.iso", dir, sizeof dir, name, sizeof name) == 0 && !strcmp(dir, "/PS3ISO")
		&& !strcmp(name, "Borderlands.iso"), "path: a card's game taken apart into its folder and its name");
	check(exfc_split("/dev_usb003/PSXISO/A Game (USA).bin", dir, sizeof dir, name, sizeof name) == 0 && !strcmp(dir, "/PSXISO")
		&& !strcmp(name, "A Game (USA).bin"), "path: a USB drive's game");
	check(exfc_split("PS3ISO/x.iso", dir, sizeof dir, name, sizeof name) == EXFC_E_PATH
		&& exfc_split("/PS3ISO/x.iso", dir, sizeof dir, name, sizeof name) == EXFC_E_PATH
		&& exfc_split("/dev_sd/PS3ISO/sub/x.iso", dir, sizeof dir, name, sizeof name) == EXFC_E_PATH
		&& exfc_split("/dev_sd/PS3ISO/", dir, sizeof dir, name, sizeof name) == EXFC_E_PATH
		&& exfc_split("/dev_sd//x.iso", dir, sizeof dir, name, sizeof name) == EXFC_E_PATH
		&& exfc_split("//PS3ISO/x.iso", dir, sizeof dir, name, sizeof name) == EXFC_E_PATH
		&& exfc_split("/dev_sd/PS3ISO/..", dir, sizeof dir, name, sizeof name) == EXFC_E_PATH
		&& exfc_split("/dev_sd/../x.iso", dir, sizeof dir, name, sizeof name) == EXFC_E_PATH
		&& exfc_split("/dev_sd/A_FOLDER_NAME_TOO_LONG/x.iso", dir, sizeof dir, name, sizeof name) == EXFC_E_PATH
		&& exfc_split(NULL, dir, sizeof dir, name, sizeof name) == EXFC_E_PATH,
		"path: refused without a device, with a deeper folder, an empty part, '..', or a folder name too long");
	{
		char big[400];

		memset(big, 'n', sizeof big);
		memcpy(big, "/dev_sd/PS3ISO/", 15);
		big[15 + EXFC_NAME] = 0;	/* a name of exactly EXFC_NAME bytes: one too many */
		r = exfc_split(big, dir, sizeof dir, name, sizeof name);
		big[15 + EXFC_NAME - 1] = 0;
		check(r == EXFC_E_PATH && exfc_split(big, dir, sizeof dir, name, sizeof name) == 0 && strlen(name) == EXFC_NAME - 1,
			"path: the longest name that fits is taken whole, one byte more is refused (never cut)");
	}
	check(!strcmp(exfc_sub(EXFC_PS1), "PSXISO") && !strcmp(exfc_sub(EXFC_PSP), "PSPISO") && !strcmp(exfc_sub(EXFC_PS3), "PS3ISO")
		&& !exfc_sub(0) && !exfc_sub(4), "folders: PSXISO, PSPISO, PS3ISO; none for another platform");

	/* ---- the .cue ---- */
	{
		static const char t[] = "REM PROFILE \"not a file.bin\"\nTITLE \"FILE fake.bin\"\n"
			"FILE \"Track 01.bin\" BINARY\n\tfile Track02.bin BINARY\r\n  FILE \"track 01.BIN\" BINARY\n"
			"FILE \"sub/Track 03.bin\" BINARY\nFILE \"..up.bin\" BINARY\nFILE \"\" BINARY\nFILE\nFILE \"dir\\x.bin\" BINARY\n"
			"FILE \"Last one.bin\" WAVE";

		n = exfc_cue_names(t, (uint32_t)strlen(t), names, EXFC_MAX, &sk);
		check(n == 3 && !strcmp(names[0], "Track 01.bin") && !strcmp(names[1], "Track02.bin") && !strcmp(names[2], "Last one.bin")
			&& sk == 4, "cue: FILE lines only (first word of a line, any case), quoted or bare, each name once, the last line "
			"without a line end; a name with a folder ('/' or '\\'), '..' or nothing in it left out and counted");
		n = exfc_cue_names(t, (uint32_t)(strstr(t, "\tfile") - t), names, EXFC_MAX, &sk);
		check(n == 1 && !strcmp(names[0], "Track 01.bin") && sk == 0, "cue: only the bytes given are read (the text need not end in 0)");
		n = exfc_cue_names(t, (uint32_t)strlen(t), names, 2, &sk);
		check(n == 2, "cue: never more names than there is room for");
	}
	{
		char t[600];

		memset(t, 'x', sizeof t);
		memcpy(t, "FILE \"", 6);
		t[6 + EXFC_NAME - 1] = '"';
		t[6 + EXFC_NAME] = 0;
		n = exfc_cue_names(t, (uint32_t)strlen(t), names, EXFC_MAX, &sk);
		r = n == 1 && strlen(names[0]) == EXFC_NAME - 1 && sk == 0;
		t[6 + EXFC_NAME - 1] = 'x';
		t[6 + EXFC_NAME] = '"';
		t[6 + EXFC_NAME + 1] = 0;
		n = exfc_cue_names(t, (uint32_t)strlen(t), names, EXFC_MAX, &sk);
		check(r && n == 0 && sk == 1, "cue: the longest name that fits is taken, a longer one is left out (never cut)");
	}

	/* ---- what a game is ---- */
	reset();
	put_src("/PS3ISO/Borderlands.iso", 9000, 7);
	put_src("/PS3ISO/Borderlands.png", 100, 8);
	put_src("/PS3ISO/Borderlands.cue", 100, 9);
	r = exfc_plan(&fio, EXFC_PS3, "/dev_sd/PS3ISO/Borderlands.iso", &s);
	check(r == 0 && s.n == 1 && s.total == 9000 && s.biggest == 9000 && !strcmp(s.sub, "PS3ISO") && !strcmp(s.f[0].name, "Borderlands.iso"),
		"PS3: the image alone");
	check(exfc_plan(&fio, EXFC_PS3, "/dev_sd/PS3ISO/Nothing.iso", &s) == EXFC_E_OPEN, "an image that is not there: refused");
	check(exfc_plan(&fio, EXFC_PSP, "/dev_sd/PS3ISO/Borderlands.iso", &s) == EXFC_E_PATH
		&& exfc_plan(&fio, 0, "/dev_sd/PS3ISO/Borderlands.iso", &s) == EXFC_E_PATH,
		"a game outside its platform's folder, or of another platform: refused");
	r = exfc_plan(&fio, EXFC_PS3, "/dev_sd/ps3iso/BORDERLANDS.ISO", &s);
	check(r == 0 && s.n == 1 && !strcmp(s.sub, "PS3ISO") && !strcmp(s.dir, "/ps3iso"), "a folder written in small letters is the same folder; the target's is PS3ISO");
	put_src("/PS3ISO/Empty.iso", 0, 1);
	check(exfc_plan(&fio, EXFC_PS3, "/dev_sd/PS3ISO/Empty.iso", &s) == EXFC_E_OPEN, "an empty image: refused");

	reset();
	put_src("/PSPISO/Lumines.iso", 4000, 1);
	put_src("/PSPISO/LUMINES.PNG", 300, 2);
	put_src("/PSPISO/Lumines.txt", 10, 3);
	r = exfc_plan(&fio, EXFC_PSP, "/dev_usb001/PSPISO/Lumines.iso", &s);
	check(r == 0 && s.n == 2 && s.total == 4300 && s.biggest == 4000 && !strcmp(s.f[1].name, "Lumines.png"),
		"PSP: the image and its picture; no other file of that name");

	ps1_world();
	r = exfc_plan(&fio, EXFC_PS1, PS1_PATH, &s);
	check(r == 0 && s.n == 4 && s.total == 5000 + strlen(CUE) + 3001 + 777 && s.biggest == 5000 && s.n_missing == 1
		&& !strcmp(s.missing, "Game (Track 4).bin") && !strcmp(s.f[0].name, "Game (Track 1).bin")
		&& !strcmp(s.f[1].name, "Game (Track 1).cue"),
		"PS1: the image first, its .cue, every track the .cue names that is there (the image once); a named file that is "
		"not there is counted, not an error; a file the .cue does not name is not taken");
	reset();
	put_src("/PSXISO/Solo.bin", 1234, 1);
	r = exfc_plan(&fio, EXFC_PS1, "/dev_cf/PSXISO/Solo.bin", &s);
	check(r == 0 && s.n == 1 && s.n_missing == 0, "PS1 without a .cue: the image alone");
	{
		static char big[EXFC_CUE_MAX + 200];

		reset();
		put_src("/PSXISO/Big.bin", 100, 1);
		memset(big, ' ', sizeof big - 1);
		memcpy(big, "FILE \"Other.bin\" BINARY\n", 24);
		put_src_text("/PSXISO/Big.cue", big);
		put_src("/PSXISO/Other.bin", 50, 2);
		r = exfc_plan(&fio, EXFC_PS1, "/dev_sd/PSXISO/Big.bin", &s);
		check(r == 0 && s.n == 2, "PS1: a .cue over 64 KB is copied but not read for names");
	}
	{
		static char many[8000];
		char one[64];
		int k = 0;

		reset();
		put_src("/PSXISO/M.bin", 10, 1);
		for (i = 0; i < 110; i++)
		{
			snprintf(one, sizeof one, "/PSXISO/t%03d.bin", i);
			put_src(one, 4, (unsigned)i);
			k += snprintf(many + k, sizeof many - k, "FILE \"t%03d.bin\" BINARY\n", i);
		}
		put_src_text("/PSXISO/M.cue", many);
		r = exfc_plan(&fio, EXFC_PS1, "/dev_sd/PSXISO/M.bin", &s);
		check(r == EXFC_E_MANY, "PS1: more files than the set holds: refused whole (never a part of the game)");
	}
	{
		reset();
		put_src("/PSXISO/R.bin", 100, 1);
		put_src_text("/PSXISO/R.cue", "FILE \"R.bin\" BINARY\n");
		f_read_file = 1;
		f_read_off = 0;
		check(exfc_plan(&fio, EXFC_PS1, "/dev_sd/PSXISO/R.bin", &s) == EXFC_E_READ, "PS1: a .cue that cannot be read: refused");
	}

	/* ---- the copy ---- */
	ps1_world();
	r = exfc_plan(&fio, EXFC_PS1, PS1_PATH, &s);
	clear_counts();
	done = 0;
	r = exfc_copy(&fio, &s, "/t/PSXISO", buf, sizeof buf, &done, bad, sizeof bad);
	check(r == 0 && done == s.total && dst_is("/t/PSXISO/Game (Track 1).bin", "/PSXISO/Game (Track 1).bin")
		&& dst_is("/t/PSXISO/Game (Track 1).cue", "/PSXISO/Game (Track 1).cue")
		&& dst_is("/t/PSXISO/Game (Track 2).bin", "/PSXISO/Game (Track 2).bin")
		&& dst_is("/t/PSXISO/Game (Track 3).bin", "/PSXISO/Game (Track 3).bin")
		&& ndst == 6 && !any_part() && !c_touch_old && !tick_back && last_done == s.total,
		"copy: the four files byte for byte under their own names (the track of the same name in another folder is not "
		"the one taken), nothing else made, the two games that were there untouched, the count never backwards");
	check(c_rename == 4 && !strcmp(renames[4], "/t/PSXISO/Game (Track 1).bin") && c_create == 4 && c_unlink == 0,
		"copy: every file written under a .part name first; the image gets its name last");
	clear_counts();
	i = (int)sum_dst();
	r = exfc_copy(&fio, &s, "/t/PSXISO", buf, sizeof buf, &done, bad, sizeof bad);
	check(r == EXFC_THERE && c_create + c_rename + c_unlink + (int)c_written == 0 && (int)sum_dst() == i && exfc_there(&fio, &s, "/t/PSXISO") == 1,
		"copy: the image is there already: said so, nothing written, renamed or deleted");

	ps1_world();
	put_dst("/t/PSXISO/game (track 1).CUE", "an older cue of that name");
	r = exfc_plan(&fio, EXFC_PS1, PS1_PATH, &s);
	clear_counts();
	r = exfc_copy(&fio, &s, "/t/PSXISO", buf, sizeof buf, &done, bad, sizeof bad);
	i = find_dst("/t/PSXISO/Game (Track 1).cue");
	check(r == 0 && i >= 0 && dst[i].old && !strcmp((char *)dst[i].d, "an older cue of that name") && !c_touch_old && done == s.total
		&& dst_is("/t/PSXISO/Game (Track 1).bin", "/PSXISO/Game (Track 1).bin") && c_create == 3,
		"copy: a side file that was on the target before stays as it is (any case of its name); the rest is copied");

	/* one byte at a time, and a buffer larger than every file */
	ps1_world();
	r = exfc_plan(&fio, EXFC_PS1, PS1_PATH, &s);
	r = exfc_copy(&fio, &s, "/t/PSXISO", buf, 1, &done, bad, sizeof bad);
	check(r == 0 && done == s.total && dst_is("/t/PSXISO/Game (Track 2).bin", "/PSXISO/Game (Track 2).bin"), "copy: right with a one-byte buffer");
	{
		static unsigned char big[8192];

		ps1_world();
		r = exfc_plan(&fio, EXFC_PS1, PS1_PATH, &s);
		r = exfc_copy(&fio, &s, "/t/PSXISO", big, sizeof big, &done, bad, sizeof bad);
		check(r == 0 && done == s.total && dst_is("/t/PSXISO/Game (Track 1).bin", "/PSXISO/Game (Track 1).bin"), "copy: right with a buffer larger than the files");
	}
	{
		char longdir[320];

		ps1_world();
		r = exfc_plan(&fio, EXFC_PS1, PS1_PATH, &s);
		memset(longdir, 'd', sizeof longdir);
		longdir[0] = '/';
		longdir[285] = 0;
		clear_counts();
		i = (int)sum_dst();
		r = exfc_copy(&fio, &s, longdir, buf, sizeof buf, &done, bad, sizeof bad);
		check(r == EXFC_E_PATH && c_create == 0 && (int)sum_dst() == i, "copy: a target path that would not fit: refused before anything is made");
	}

	/* ---- a .part that is there already: what a power cut left of an earlier copy (the one exception, exfcopy_core.h) ---- */
#define OLD_IMG	"/t/PSXISO/Game (Track 1).bin.part"
#define OLD_TRK	"/t/PSXISO/game (track 2).BIN.PART"
#define OLD_ELSE	"/t/PSXISO/Other.bin.part"
#define OLD_TEXT	"half of an earlier copy, longer than nothing and not the game's bytes"
	ps1_world();
	put_dst(OLD_IMG, OLD_TEXT);
	put_dst(OLD_TRK, OLD_TEXT);
	put_dst(OLD_ELSE, OLD_TEXT);
	r = exfc_plan(&fio, EXFC_PS1, PS1_PATH, &s);
	clear_counts();
	r = exfc_copy(&fio, &s, "/t/PSXISO", buf, sizeof buf, &done, bad, sizeof bad);
	i = find_dst(OLD_ELSE);
	check(r == 0 && done == s.total && dst_is("/t/PSXISO/Game (Track 1).bin", "/PSXISO/Game (Track 1).bin")
		&& dst_is("/t/PSXISO/Game (Track 2).bin", "/PSXISO/Game (Track 2).bin") && dst_is("/t/PSXISO/Game (Track 3).bin", "/PSXISO/Game (Track 3).bin")
		&& dst_is("/t/PSXISO/Game (Track 1).cue", "/PSXISO/Game (Track 1).cue") && ndst == 7 && kept()
		&& i >= 0 && dst[i].old && !strcmp((char *)dst[i].d, OLD_TEXT) && c_touch_old == 2 && c_unlink == 0,
		"a .part left by a cut-off copy (two of the game's files, one in another case): written over, the game whole byte for byte, "
		"the two games that were there and another game's .part untouched");
	check(c_log_over == 2 && c_log_away == 0, "a .part written over: one log line for each, none for a file that had none");

	ps1_world();
	put_dst(OLD_IMG, OLD_TEXT);
	put_dst(OLD_ELSE, OLD_TEXT);
	r = exfc_plan(&fio, EXFC_PS1, PS1_PATH, &s);
	clear_counts();
	f_write_after = 5000 + (int64_t)strlen(CUE) + 100;
	r = exfc_copy(&fio, &s, "/t/PSXISO", buf, sizeof buf, &done, bad, sizeof bad);
	i = find_dst(OLD_ELSE);
	check(r == EXFC_E_WRITE && ndst == 3 && kept() && find_dst(OLD_IMG) < 0 && i >= 0 && dst[i].old && !strcmp((char *)dst[i].d, OLD_TEXT),
		"a .part left by a cut-off copy, and the new copy fails: that .part goes with what the copy made; the games that were there and "
		"another game's .part stay");

	ps1_world();
	put_dst(OLD_IMG, OLD_TEXT);
	put_dst(OLD_TRK, OLD_TEXT);
	put_dst(OLD_ELSE, OLD_TEXT);
	put_dst("/t/PSXISO/Game (Track 3).bin", "a track of that name, whole, from before");
	put_dst("/t/PS3ISO/Game (Track 1).bin.part", OLD_TEXT);	/* the same name in another folder */
	r = exfc_plan(&fio, EXFC_PS1, PS1_PATH, &s);
	clear_counts();
	f_unlink = 1;
	i = exfc_sweep(&fio, &s, "/t/PSXISO");
	f_unlink = 0;
	check(i == 0 && c_unlink == 2 && c_log_away == 0 && c_log_stay == 2 && ndst == 7 && find_dst(OLD_IMG) >= 0 && find_dst(OLD_TRK) >= 0,
		"sweep, and nothing can be deleted: none counted, none called taken away, a line for each that it is still there");
	clear_counts();
	i = exfc_sweep(&fio, &s, "/t/PSXISO");
	check(r == 0 && i == 2 && ndst == 5 && kept() && find_dst(OLD_IMG) < 0 && find_dst(OLD_TRK) < 0 && find_dst(OLD_ELSE) >= 0
		&& find_dst("/t/PS3ISO/Game (Track 1).bin.part") >= 0 && find_dst("/t/PSXISO/Game (Track 3).bin") >= 0
		&& c_unlink == 2 && c_create + c_rename + (int)c_written == 0 && c_log_away == 2,
		"sweep: the game's own .part files in that folder deleted and counted, a line for each; another game's .part, the same name in "
		"another folder, a whole file of the game and the games that were there all stay; nothing made");
	clear_counts();
	i = exfc_sweep(&fio, &s, "/t/PSXISO");
	k = exfc_sweep(&fio, &s, "/t/NOWHERE");
	check(i == 0 && k == 0 && c_unlink == 0 && c_log_away == 0 && ndst == 5, "sweep: nothing to take away (or no such folder): nothing deleted, no line");
	clear_counts();
	r = exfc_copy(&fio, &s, "/t/PSXISO", buf, sizeof buf, &done, bad, sizeof bad);
	check(r == 0 && dst_is("/t/PSXISO/Game (Track 1).bin", "/PSXISO/Game (Track 1).bin") && c_log_over == 0 && kept() && c_create == 3,
		"sweep, then the copy: whole, no .part written over, the track that was there left as it is");

	/* ---- every failure, planted in turn ---- */
	ps1_world(); f_read_file = 0; f_read_off = 2600; fail_case("the card stops giving the image half way", EXFC_E_READ);
	ps1_world(); f_read_file = 3; f_read_off = 0; fail_case("the card stops at the last track, the image and the .cue already whole", EXFC_E_READ);
	ps1_world(); f_write_after = 100; fail_case("the target takes no more after 100 bytes", EXFC_E_WRITE);
	ps1_world(); f_write_after = 5000 + (int64_t)strlen(CUE) + 3001 + 700; fail_case("the target is full in the last file", EXFC_E_WRITE);
	ps1_world(); f_create_k = 1; fail_case("the first file cannot be made", EXFC_E_MAKE);
	ps1_world(); f_create_k = 3; fail_case("the third file cannot be made", EXFC_E_MAKE);
	ps1_world(); f_close_k = 2; fail_case("the second file does not close", EXFC_E_WRITE);
	ps1_world(); f_rename_k = 1; fail_case("the first rename fails", EXFC_E_RENAME);
	ps1_world(); f_rename_k = 3; fail_case("the third rename fails, two files already under their names", EXFC_E_RENAME);
	ps1_world(); f_rename_k = 4; fail_case("the image's own rename fails, every other file under its name", EXFC_E_RENAME);
	ps1_world(); f_tick_k = 1; fail_case("Circle after the first piece", EXFC_E_STOP);
	ps1_world(); f_tick_k = 14; fail_case("Circle in the third file", EXFC_E_STOP);
	ps1_world(); f_open_k = 3; fail_case("a track no longer opens when its turn comes", EXFC_E_OPEN);
	{
		ps1_world();
		r = exfc_plan(&fio, EXFC_PS1, PS1_PATH, &s);
		src[2].n -= 1;		/* changed on the card since it was measured */
		clear_counts();
		i = (int)sum_dst();
		r = exfc_copy(&fio, &s, "/t/PSXISO", buf, sizeof buf, &done, bad, sizeof bad);
		check(r == EXFC_E_SIZE && (int)sum_dst() == i && !any_part() && !c_touch_old && !strcmp(bad, "Game (Track 2).bin"),
			"a file that is not the size it was measured at: stopped, the target as before, the file named");
	}
	printf("exfcopy unit: %d passed, %d failed\n", n_pass, n_fail);
	return n_fail ? 1 : 0;
}

/* ------------------------------------------------------------------ the real reader, a real folder */
#ifdef EXFC_REAL
typedef uint64_t u64;
typedef uint8_t u8;
typedef uint32_t u32;
int fsport_attach_file(const char *path);
int lr_fs_mount(void);
int lr_fs_open_exfat(const char *path, u64 *size);
int lr_file_read(u64 off, u8 *dst, u32 len);
static FILE *out;

static int r_open(void *c, const char *rel, uint64_t *size) { u64 z = 0; int r = lr_fs_open_exfat(rel, &z); (void)c; *size = z; return r; }
static int r_read(void *c, uint64_t off, void *buf, uint32_t n) { (void)c; return lr_file_read(off, (u8 *)buf, n); }
static int p_exists(void *c, const char *p) { struct stat st; (void)c; return stat(p, &st) == 0; }
static int p_create(void *c, const char *p) { (void)c; out = fopen(p, "wb"); return out ? 0 : -1; }
static int p_write(void *c, const void *b, uint32_t n) { (void)c; return fwrite(b, 1, n, out) == n ? 0 : -1; }
static int p_close(void *c) { int r = out ? fclose(out) : 0; (void)c; out = NULL; return r; }
static int p_rename(void *c, const char *a, const char *b) { (void)c; return rename(a, b); }
static void p_unlink(void *c, const char *p) { (void)c; unlink(p); }
static void p_log(void *c, const char *l) { (void)c; fprintf(stderr, "%s\n", l); }
static const exfc_io rio = { NULL, r_open, r_read, p_exists, p_create, p_write, p_close, p_rename, p_unlink, NULL, p_log };

static int real(const char *img, int plat, const char *path, const char *dir)
{
	static exfc_set s;
	static unsigned char buf[1 << 20];
	uint64_t done = 0;
	char bad[EXFC_NAME];
	int r;

	if (fsport_attach_file(img) || lr_fs_mount())
	{
		printf("rc -100 (the image or its partitions)\n");
		return 3;
	}
	r = exfc_plan(&rio, plat, path, &s);
	if (r == 0)
		r = exfc_copy(&rio, &s, dir, buf, sizeof buf, &done, bad, sizeof bad);
	printf("rc %d files %d total %llu done %llu missing %d\n", r, s.n, (unsigned long long)s.total, (unsigned long long)done, s.n_missing);
	return r == 0 ? 0 : 1;
}
#endif

int main(int argc, char **argv)
{
	if (argc == 2 && !strcmp(argv[1], "unit"))
		return unit();
#ifdef EXFC_REAL
	if (argc == 6 && !strcmp(argv[1], "copy"))
		return real(argv[2], atoi(argv[3]), argv[4], argv[5]);
#endif
	fprintf(stderr, "usage: unit | copy <image> <plat> <path> <dir>\n");
	return 2;
}
