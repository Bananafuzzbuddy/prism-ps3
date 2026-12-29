/* 0.99: a PS1, PSP or PS3 image on an exFAT part (a card's, or a USB drive's) copied to a device the system mounts
 * (the hard disk, a FAT32 part or drive). Until now only PS2 images were copied from an exFAT part (rip.c
 * copy_card_ps2); the others ended in "Could not find the game's files" (Bananafuzzbuddy, 12-25, a PS3 image on the SD card).
 *
 * This file is the copy's rules, with no console call in it: what files a game is (exfc_plan), and how they are
 * written (exfc_copy). rip.c gives it the card reader and the file system through exfc_io; the PC test gives it
 * stand-ins (host/exfcopy_test.c). The source is only ever opened and read: exfc_io has no call that writes to,
 * renames or deletes anything on the source, so nothing here can change the original.
 *
 * What a failed or stopped copy leaves on the target: nothing it made. Every file is written as "<name>.part"; only
 * when all of them are whole are they renamed, the image last, so the game shows up in a list only when its other
 * files are already in place. On any error every ".part" and every file renamed in this run is taken away again. A
 * file that was on the target before the copy began is never written, renamed or deleted, with one exception: a
 * "<name>.part" of one of the game's own files. That name is Prism's own for a file that is not whole yet (rip.c's
 * other copies use it too), so one found there is what a power cut left of an earlier copy of that game. It is
 * written over (exfc_copy), or taken away before the room is measured (exfc_sweep); when the copy then fails it is
 * gone with the rest. Nothing else removes such a file: after a power cut it stays, and holds its room, until that
 * game is copied to that place again. */
#ifndef PRISM_EXFCOPY_CORE_H
#define PRISM_EXFCOPY_CORE_H
#include <stdint.h>

#define EXFC_PS1	1
#define EXFC_PSP	2
#define EXFC_PS3	3

#define EXFC_MAX	104		/* files of one game: the image, its .cue, up to 99 tracks, pictures */
#define EXFC_NAME	200
#define EXFC_CUE_MAX	(64u << 10)	/* a larger .cue is copied, but not read for names */

#define EXFC_E_PATH	-1	/* not "/<device>/<the platform's folder>/<one name>", or a path too long */
#define EXFC_E_OPEN	-2	/* a file of the game could not be opened on the source (or is empty) */
#define EXFC_E_WRITE	-3
#define EXFC_E_RENAME	-4
#define EXFC_E_SIZE	-5	/* a file is not the size it was when the game was measured */
#define EXFC_E_READ	-6
#define EXFC_E_MANY	-8	/* more than EXFC_MAX files */
#define EXFC_E_STOP	-9	/* the player stopped it */
#define EXFC_E_MAKE	-10	/* the new file could not be made on the target */
#define EXFC_THERE	2	/* the image is on the target already: nothing was done */

typedef struct
{
	char name[EXFC_NAME];
	uint64_t size;
	int made;		/* exfc_copy: 0 not made by this run, 1 its .part is there, 2 renamed to its name */
} exfc_file;

typedef struct
{
	int plat;
	char sub[8];		/* the folder on the target: PSXISO, PSPISO, PS3ISO */
	char dir[16];		/* the folder on the source, as the path has it: "/PS3ISO" */
	exfc_file f[EXFC_MAX];	/* f[0] is the image */
	int n;
	uint64_t total, biggest;
	int n_missing;		/* files a .cue names that are not on the source */
	char missing[EXFC_NAME];	/* the first of them */
} exfc_set;

typedef struct
{
	void *ctx;
	/* the source: open a file by its place on the exFAT part ("/PS3ISO/x.iso"), read the open file. 0 = done */
	int (*src_open)(void *ctx, const char *rel, uint64_t *size);
	int (*src_read)(void *ctx, uint64_t off, void *buf, uint32_t n);
	/* the target, by full path */
	int (*dst_exists)(void *ctx, const char *path);			/* 1 = something of that name is there */
	int (*dst_create)(void *ctx, const char *path);			/* 0 = open for writing, empty */
	int (*dst_write)(void *ctx, const void *buf, uint32_t n);	/* 0 = all n written */
	int (*dst_close)(void *ctx);
	int (*dst_rename)(void *ctx, const char *from, const char *to);
	void (*dst_unlink)(void *ctx, const char *path);
	/* after every piece written: nonzero stops the copy */
	int (*tick)(void *ctx, const char *name, uint64_t done, uint64_t total);
	void (*log)(void *ctx, const char *line);
} exfc_io;

/* the folder of a platform's images ("PS3ISO"); NULL for any other number */
const char *exfc_sub(int plat);

/* "/<device>/<folder>/<name>" taken apart: dir = "/<folder>", name = the file. EXFC_E_PATH when the path is not
 * exactly that (no device, a deeper folder, an empty or too long part, ".." anywhere). */
int exfc_split(const char *gpath, char *dir, int dn, char *name, int nn);

/* The names after FILE in a .cue's text (len bytes, need not end in 0), in order, each once (ASCII letters caseless).
 * A FILE line counts only when FILE is the first word of its line. A name with '/', '\' or ".." in it, an empty one,
 * or one too long is left out and counted in *skipped. Returns how many were put in out (at most max). */
int exfc_cue_names(const char *text, uint32_t len, char (*out)[EXFC_NAME], int max, int *skipped);

/* What the game at gpath is made of, measured on the source. PS3: the image. PSP: the image, and a picture of the
 * same name (.png, .jpg) when there. PS1: the image, the .cue of the same name when there, and every file that .cue
 * names that is there (one that is not is counted in n_missing; the copy goes on without it, as the game does today).
 * 0, or an EXFC_E_ code: nothing is half-filled then that the caller may use. */
int exfc_plan(const exfc_io *io, int plat, const char *gpath, exfc_set *s);

/* 1 = the image of the set is in dst_dir already */
int exfc_there(const exfc_io *io, const exfc_set *s, const char *dst_dir);

/* Every "<name>.part" of the set's files that is in dst_dir is deleted (the one exception at the top of this file).
 * For the caller to run before it measures the room, so that what a cut-off copy left does not count as used.
 * Returns how many were deleted; 0 when dst_dir is not there. */
int exfc_sweep(const exfc_io *io, const exfc_set *s, const char *dst_dir);

/* The set into dst_dir (which exists), through buf. *done counts the bytes written. On an error bad[] names the file.
 * 0 = every file is there under its own name; EXFC_THERE = the image was there already, nothing done; an EXFC_E_
 * code = nothing this run made is left (see the top of this file). */
int exfc_copy(const exfc_io *io, exfc_set *s, const char *dst_dir, void *buf, uint32_t buf_n, uint64_t *done,
	char *bad, int bad_n);

#endif
