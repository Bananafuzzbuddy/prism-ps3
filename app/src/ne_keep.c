/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The player's keys for the netemu Install: from the stick, or the copy kept on the console (ne_keep.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ne_keep.h"

#define NEW_KEYS	NE_KEEP_KEYS ".new"
#define NEW_CURVES	NE_KEEP_CURVES ".new"
#define OLD_KEYS	NE_KEEP_KEYS ".old"	/* a kept keys file on its way out: no longer "kept" from the rename on */

static void wipe(unsigned char **d, unsigned long long n)
{
	if (*d)
		memset(*d, 0, (size_t)n);
	free(*d);
	*d = NULL;
}

void ne_keys_wipe(ne_keys_t *K)
{
	wipe(&K->k, K->kn);
	wipe(&K->c, K->cn);
	K->kn = K->cn = 0;
	K->from = NE_KEYS_NONE;
}

int ne_keep_have(const ne_ops_t *o)
{
	return o->exists(NE_KEEP_KEYS) && o->exists(NE_KEEP_CURVES);
}

/* both files of one place, or nothing held. 0 = read */
static int pair_read(const ne_ops_t *o, const char *kp, const char *cp, ne_keys_t *K)
{
	if (!o->read(kp, &K->k, &K->kn) && !o->read(cp, &K->c, &K->cn) && K->kn && K->cn)
		return 0;
	ne_keys_wipe(K);
	return -1;
}

int ne_keys_get(const ne_ops_t *o, ne_keys_t *K)
{
	char a[64], b[64];
	int i;

	memset(K, 0, sizeof *K);
	for (i = 0; i < 8; i++)
	{
		snprintf(a, sizeof a, "/dev_usb%03d/PRISM_KEYS/keys", i);
		snprintf(b, sizeof b, "/dev_usb%03d/PRISM_KEYS/ldr_curves", i);
		if (!o->exists(a) || !o->exists(b))
			continue;
		if (!pair_read(o, a, b, K))
		{
			K->from = NE_KEYS_STICK;
			return K->from;
		}
		o->log("keys: a PRISM_KEYS stick is in a port but could not be read");
		break;	/* as before 12-24: the first drive that has both files is the one; no other drive is tried */
	}
	if (ne_keep_have(o) && !pair_read(o, NE_KEEP_KEYS, NE_KEEP_CURVES, K))
	{
		K->from = NE_KEYS_KEPT;
		return K->from;
	}
	return NE_KEYS_NONE;
}

/* 1 = the file at path holds exactly d (the read-back copy is wiped: it is key material) */
static int holds(const ne_ops_t *o, const char *path, const unsigned char *d, unsigned long long n)
{
	unsigned char *b = NULL;
	unsigned long long bn = 0;
	int same = !o->read(path, &b, &bn) && bn == n && !memcmp(b, d, (size_t)n);

	wipe(&b, bn);
	return same;
}

/* zeros over the file's bytes, then the file gone */
static void shred(const ne_ops_t *o, const char *path)
{
	unsigned char *b = NULL;
	unsigned long long bn = 0;

	if (!o->exists(path))
		return;
	if (!o->read(path, &b, &bn) && b)
	{
		memset(b, 0, (size_t)bn);
		o->write(path, b, bn);
	}
	free(b);
	o->unlink(path);
}

/* The kept pair stops being "kept" in ONE step (the keys file is renamed away), and only then are the bytes zeroed and
 * the files deleted. A stop in the middle so never leaves two files that look like a pair and are not (host K2). */
static void retire(const ne_ops_t *o)
{
	shred(o, OLD_KEYS);	/* one left by an earlier stop */
	if (o->exists(NE_KEEP_KEYS) && o->rename(NE_KEEP_KEYS, OLD_KEYS))
		shred(o, NE_KEEP_KEYS);	/* the rename failed: in place then */
	shred(o, OLD_KEYS);
	shred(o, NE_KEEP_CURVES);
}

/* any of the five names a key byte can lie under */
static int any_left(const ne_ops_t *o)
{
	return o->exists(NE_KEEP_KEYS) || o->exists(NE_KEEP_CURVES) || o->exists(OLD_KEYS) || o->exists(NEW_KEYS)
	       || o->exists(NEW_CURVES);
}

int ne_keep_forget(const ne_ops_t *o)
{
	const int had = any_left(o);

	shred(o, NEW_KEYS);
	shred(o, NEW_CURVES);
	retire(o);
	if (any_left(o))	/* looked at, not assumed: "deleted" is only said when nothing is left */
	{
		o->log("keys: a file of the kept copy could not be deleted (" NE_KEEP_DIR ")");
		return -1;
	}
	return had;
}

int ne_keep_store(const ne_ops_t *o, const ne_keys_t *K)
{
	if (!K->k || !K->c || !K->kn || !K->cn || K->kn > NE_KEEP_MAX || K->cn > NE_KEEP_MAX)
		return -1;
	if (ne_keep_have(o) && holds(o, NE_KEEP_KEYS, K->k, K->kn) && holds(o, NE_KEEP_CURVES, K->c, K->cn))
		return 0;	/* already kept, byte for byte: nothing is written */
	if (o->mkdir(NE_BACKUP_DIR) || o->mkdir(NE_KEEP_DIR)
	    || o->write(NEW_KEYS, K->k, K->kn) || o->write(NEW_CURVES, K->c, K->cn)
	    || !holds(o, NEW_KEYS, K->k, K->kn) || !holds(o, NEW_CURVES, K->c, K->cn))
	{
		shred(o, NEW_KEYS);
		shred(o, NEW_CURVES);
		return -1;	/* the pair kept before (if any) is untouched */
	}
	/* the old pair goes first, so that a stop between the two renames leaves ONE file = "not kept", never a mixed pair */
	retire(o);
	if (o->exists(NE_KEEP_KEYS) || o->exists(NE_KEEP_CURVES)
	    || o->rename(NEW_CURVES, NE_KEEP_CURVES) || o->rename(NEW_KEYS, NE_KEEP_KEYS)
	    || !holds(o, NE_KEEP_KEYS, K->k, K->kn) || !holds(o, NE_KEEP_CURVES, K->c, K->cn))
	{
		ne_keep_forget(o);
		return -1;
	}
	return 0;
}

int ne_keep_after(const ne_ops_t *o, const ne_keys_t *K, int keep)
{
	if (!keep)
	{
		const int f = ne_keep_forget(o);

		if (f > 0)
			o->log("keys: the copy kept on this console was deleted (the player's choice)");
		return f > 0 ? 2 : f < 0 ? -2 : 0;
	}
	if (K->from == NE_KEYS_KEPT)
		return 1;	/* they came from the kept copy: it stays as it is */
	if (K->from != NE_KEYS_STICK)
		return 0;
	if (ne_keep_store(o, K))
	{
		o->log("keys: could not be kept on this console (the stick is needed for the next Update)");
		return -1;
	}
	o->log("keys: kept on this console for later Updates (" NE_KEEP_DIR "; not copied anywhere else, not logged)");
	return 1;
}

const char *ne_keep_line(int kept, int keep)
{
	if (kept)
		return keep ? "Keys: kept on this console (Triangle: delete after)"
			: "Keys: used once more, then deleted (Triangle: keep)";
	return keep ? "Keys: PRISM_KEYS stick, then kept here (Triangle: no)"
		: "Keys: PRISM_KEYS stick, not kept here (Triangle: keep)";
}
