/* The netemu cheats/patches launch file: /dev_hdd0/tmp/prism_cheats.cht (the module reads /tmp/prism_cheats.cht).
 * This header is the I/O-discipline CORE only: given the already-emitted .cht body (from cht_emit_ne), it places the
 * file safely. The gather+convert layer (reads the game's picked patch + the player's own .pnach/.cht, runs
 * pnach.c / cht_core.c) sits above and hands the body here; it is added once the pick-storage contract is pinned.
 * Plain C, no console calls: host/cht_launch_test.c runs this on the PC with planted faults.
 *
 * Discipline (all enforced here):
 *   - ALWAYS remove the old launch file first, even when nothing is picked, so a stale file never applies.
 *   - write whole to "<path>.new", read it back, compare, then rename into place (never a half-written live file).
 *   - record (size, hash) of exactly what Prism placed, so a later start removes/replaces only Prism's own file.
 *   - never draw, ask or block; bounded; the caller logs one line from the return code. */
#ifndef PRISM_CHT_LAUNCH_H
#define PRISM_CHT_LAUNCH_H

#define CL_FILE   "/dev_hdd0/tmp/prism_cheats.cht"
#define CL_MAX    (240 * 1024)	/* bound: well over the largest cht_emit_ne output */

/* file operations that differ between the PS3 and a PC come in here (host tests plant faults) */
typedef struct
{
	int  (*unlink)(const char *path);			/* 0 = gone (or never there); nonzero = failed */
	int  (*rename)(const char *from, const char *to);	/* 0 = done */
	void (*written)(const char *tmp);			/* PC tests only (NULL on console): between write and read-back */
} cl_ops;

typedef struct { int wrote; int size; unsigned hash; } cl_rec;	/* what Prism placed (wrote 0 = no file) */

/* Place/refresh the launch file. body/len: the emitted .cht text; len 0 = nothing picked (file only removed).
 * rec may be NULL. Returns 1 = written and verified, 0 = nothing wanted (old removed), < 0 = CL_E_*. */
int cht_launch_place(const cl_ops *o, const char *path, const char *body, int len, cl_rec *rec);

/* FNV-1a 32, exposed for the "remove only our own file" check above the core. */
unsigned cl_hash(const char *p, int n);

#define CL_E_RM		-1	/* could not remove the old file */
#define CL_E_SIZE	-2	/* body negative or over CL_MAX */
#define CL_E_WRITE	-3	/* write failed */
#define CL_E_BACK	-4	/* read-back did not match what was written */
#define CL_E_RENAME	-5	/* rename into place failed */

#endif
