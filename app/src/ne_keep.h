/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Prism on non-BC consoles, option A (ne_own.h): the player's keys for the netemu Install.
 *
 * Bananafuzzbuddy 2026-12-24: "allow Prism to store the netemu keys on the console after first install, so players don't need the
 * stick for later updates". Until then the keys were read from the USB stick for one Install and written nowhere
 * (ne_own.h, lr/netemu/NETEMU_OWN_PATCH_A.md); that rule is reversed HERE and only here:
 *   - the two files of PRISM_KEYS (scetool's `keys` and `ldr_curves`) may be copied to NE_KEEP_DIR on the hard disk,
 *     as they are, after an Install that worked with them, and only when the player left "keep" on;
 *   - a stick in a port always wins over the kept copy;
 *   - Remove (the player's, not the one inside an Update) deletes the kept copy; so does an Install with "keep" off;
 *   - nothing else reads or copies NE_KEEP_DIR: not the logs to USB (logcopy.c), not a backup, not the package.
 * Prism still ships no key. The kept files are the player's own, on the player's own console.
 *
 * Plain C on ne_install.h's file calls, no console calls: host/ne_keep_test.c runs it on a stand-in disk whose every
 * step can fail. */
#ifndef PRISM_APP_NE_KEEP_H
#define PRISM_APP_NE_KEEP_H
#include "ne_install.h"	/* ne_ops_t, NE_BACKUP_DIR */

#define NE_KEEP_DIR	NE_BACKUP_DIR "/keys"
#define NE_KEEP_KEYS	NE_KEEP_DIR "/keys"
#define NE_KEEP_CURVES	NE_KEEP_DIR "/ldr_curves"
#define NE_KEEP_MAX	(1024ull * 1024ull)	/* a file larger than this is no scetool file: never kept */

enum { NE_KEYS_NONE = 0, NE_KEYS_STICK = 1, NE_KEYS_KEPT = 2 };

typedef struct
{
	unsigned char *k, *c;		/* scetool's keys (text) and ldr_curves, malloc'd */
	unsigned long long kn, cn;
	int from;			/* NE_KEYS_* */
} ne_keys_t;

/* 1 = both kept files are on the hard disk (one alone is "not kept") */
int ne_keep_have(const ne_ops_t *o);

/* The keys for an Install: the first USB drive that has both files and reads, else the kept copy, else none.
 * Returns NE_KEYS_*; with NE_KEYS_NONE nothing is held. The caller ends with ne_keys_wipe on every path. */
int ne_keys_get(const ne_ops_t *o, ne_keys_t *K);

/* every byte zeroed, then freed; K can be used again */
void ne_keys_wipe(ne_keys_t *K);

/* Keep K on the hard disk: written beside the old pair, read back, compared, then put in place. 0 = the kept pair is
 * exactly K. On any failure nothing half-made stays and -1 comes back (an older kept pair may be gone then: the stick is
 * asked for next time, never a mixed pair used). */
int ne_keep_store(const ne_ops_t *o, const ne_keys_t *K);

/* the kept copy and anything half-made: overwritten with zeros, then deleted */
int ne_keep_forget(const ne_ops_t *o);	/* 0 = nothing was there, 1 = deleted (looked at), -1 = something is left */

/* After an Install that WORKED with K. keep = the player's choice in the Install box.
 * 1 = kept now (or already kept, the same bytes), 2 = a kept copy was deleted, 0 = nothing to do, -1 = could not keep,
 * -2 = a kept copy could not be deleted. */
int ne_keep_after(const ne_ops_t *o, const ne_keys_t *K, int keep);

/* the Install box's line about the keys (settings.c). kept: ne_keep_have; keep: the player's choice, 1 at first */
const char *ne_keep_line(int kept, int keep);

#endif
