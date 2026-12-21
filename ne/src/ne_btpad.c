/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 The Prism authors */
/* ne65bt (MODULE_SPEC part B, B2a): register Bluetooth pads that Prism's app wrote to /dev_hdd0/tmp/prism_pads.bin, so a DS4 / DualSense
 * that is paired with the PS3 works without a cable.
 *
 * Called by the loader's ne_tr_padreg at netemu's `bl 0xBB6B8` (site 0xBAAA0, thread BL2LNK, before the "pads ready" byte at 0xBAAB4). That is BEFORE
 * the module is loaded (load() copies .data and zeroes .bss on another thread at an unknown moment), so this file has:
 *   no .data, no .bss, no static variable, no ne_log, no call into the rest of the module. Const tables are fine (the image is read-only flash).
 * The pad file's buffer is the loader's (buf, NE_BTP_BUF bytes, 8-aligned) and the report goes to the slots (s). Gate 11 checks the object.
 *
 * 0xBB6B8 is netemu's start-list loop: it registers every start-list record whose ID is a DS3 (054C:0268 / 042F), so a DS4 of ours would become a DS3.
 *   1. no /tmp/prism_pads.bin (open fails): the stock call and nothing else (state 1).
 *   2. fstat, read the whole file, close it (on EVERY path after a good open). The size must be 12 + n * 0x2E4 for n = 0..4.
 *   3. check it exactly as padfile.py parse() does, same reasons in the same order. One bad pad refuses the whole file; a refused file gets the stock
 *      call and nothing else (state 2, the reason in the slots).
 *   4. scrub BEFORE the stock call, for every pad of the file: the start list's 16 records (obj + 0x20 + 32 * i): a record with the pad's address (bytes
 *      0-4, 6, 7; byte 5 is padding) gets its 4 ID bytes at +8 zeroed, so the stock loop skips it; and the 16 addresses of netemu's quit hand-back list
 *      (0xB48360 + 8 * i, 8 bytes): a match is zeroed, so the XMB does not get the pad back as a false DS3. A pad whose compared bytes are all zero never
 *      matches anything (padfile.py refuses such a file anyway).
 *   5. the stock call, r3 kept.
 *   6. for each pad in file order: key store 0xA75A0; only if it returned 0, the record store 0xA7834.
 *   7. wipe the buffer (it holds keys), state 3, return the stock call's r3.
 * One flow for every outcome: no file and a refused file are "n = 0 pads", so steps 4 and 6 do nothing and the stock call is made once.
 * Results go to the slots, the module logs them later (mod_main.c). An address or a key goes nowhere but into the two stores. */
#include "ne.h"
#include "ne_entry.h"

#define NE_BT_KEY	0xA75A0ULL	/* (store, 8-byte address *, key blob + 0xA) -> 0 stored, 45 table full */
#define NE_BT_REC	0xA7834ULL	/* (store, address *, record blob + 8, flag, class of device) -> the same */
#define NE_BT_STORE	0x24463C8ULL	/* r3 of both stores */
#define NE_BT_QUIT_LIST	0xB48360ULL	/* 0xB46100 + 0x2260: 16 addresses of 8 bytes, handed back at quit */

#define PD_HDR		12
#define PD_ENT		0x2E4		/* key blob 0x68 + record blob 0x27C */
#define PD_CAP		(PD_HDR + 4 * PD_ENT)	/* 2972: a file of 4 pads */
enum { PD_OK, PD_SHORT, PD_MAGIC, PD_RESERVED, PD_COUNT, PD_LENGTH, PD_CRC, PD_ADDR_MISMATCH, PD_ADDR_ZERO, PD_DUP, PD_KEY_UNUSED,
	PD_NATIVE_ID, PD_DESC_LEN, PD_FSTAT, PD_READ, PD_NOFILE = -1 };

_Static_assert(NE_BTP_BUF >= PD_CAP && (NE_BTP_BUF & 7) == 0, "the loader's buffer holds a 4-pad file");
_Static_assert(sizeof(ne_slots) == 0xB0 && sizeof(ne_slots) <= 0x100, "ne_slots must end before the loader's bss (NE_LDR_DATA)");

static const char pd_path[] = "/tmp/prism_pads.bin";
static const ne_fdesc d_open = { NE_UFS_OPEN, NE_TOC }, d_fstat = { NE_UFS_FSTAT, NE_TOC }, d_read = { NE_UFS_READ, NE_TOC },
	d_close = { NE_UFS_CLOSE, NE_TOC }, d_setup = { NE_BT_SETUP, NE_TOC }, d_key = { NE_BT_KEY, NE_TOC }, d_rec = { NE_BT_REC, NE_TOC };

typedef int (*f_open)(int, const char *);
typedef int (*f_fstat)(int, void *);
typedef s64 (*f_read)(int, u64, void *, u64);
typedef int (*f_close)(int);
typedef u64 (*f_setup)(u64);
typedef int (*f_key)(u64, const void *, const u8 *);
typedef int (*f_rec)(u64, const void *, const u8 *, u64, u64);

#define A8(p)		((u64)*(const u32 *)(p) << 32 | *(const u32 *)((const u8 *)(p) + 4))	/* 8 bytes, 4-aligned is enough */
#define NOPAD		(~0x0000000000FF0000ULL)	/* byte 5 of an address is padding */

static u32 pd_crc(const u8 *p, u32 n)
{
	u32 c = 0xFFFFFFFFu, i;
	int k;

	for (i = 0; i < n; i++)
	{
		c ^= p[i];
		for (k = 0; k < 8; k++)
			c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
	}
	return ~c;
}

/* padfile.py parse() on buf; size is the file's real size. -> PD_OK or the reason, the checks in parse()'s order */
static int pd_check(const u8 *h, u64 size)
{
	u32 n = h[4], i, j;

	if (size < PD_HDR)
		return PD_SHORT;
	if (*(const u32 *)h != 0x50445031u)				/* "PDP1" */
		return PD_MAGIC;
	if (h[5] | h[6] | h[7])
		return PD_RESERVED;
	if (n > 4)
		return PD_COUNT;
	if (size != PD_HDR + (u64)n * PD_ENT)
		return PD_LENGTH;
	if (pd_crc(h + PD_HDR, (u32)size - PD_HDR) != *(const u32 *)(h + 8))
		return PD_CRC;
	for (i = 0; i < n; i++)
	{
		const u8 *k = h + PD_HDR + i * PD_ENT, *r = k + 0x68;
		u32 vp = (u32)*(const u16 *)(r + 10) << 16 | *(const u16 *)(r + 12), dl = *(const u16 *)(r + 0x7E);

		if (A8(k) != A8(r))
			return PD_ADDR_MISMATCH;
		if (!A8(k))
			return PD_ADDR_ZERO;
		for (j = 0; j < i; j++)
			if (A8(k) == A8(h + PD_HDR + j * PD_ENT))
				return PD_DUP;
		if (!k[8])
			return PD_KEY_UNUSED;
		if (vp == 0x054C0268 || vp == 0x054C042F || vp == 0x054C03D5 || vp == 0x054C05AF || vp == 0x0F0D004A)
			return PD_NATIVE_ID;
		if (!dl || dl > 0x1F6)
			return PD_DESC_LEN;
	}
	return PD_OK;
}

/* open, fstat, read, check, close (on EVERY path after a good open). -> PD_OK (buf holds the file), a reason, or PD_NOFILE */
static int pd_read(u8 *buf)
{
	int fd = ((f_open)(void *)&d_open)(0, pd_path), why = PD_FSTAT;

	if (fd < 0)
		return PD_NOFILE;
	if (((f_fstat)(void *)&d_fstat)(fd, buf) >= 0)			/* the stat struct lands in buf (the read overwrites it) */
	{
		u64 sz = *(u64 *)(buf + NE_STAT_SIZE_OFF);
		u64 want = sz < PD_CAP ? sz : PD_CAP;			/* a longer file is refused by its length below, whatever follows */

		why = (u64)((f_read)(void *)&d_read)(fd, 0, buf, want) == want ? pd_check(buf, sz) : PD_READ;
	}
	((f_close)(void *)&d_close)(fd);
	return why;
}

/* 16 slots from a0, stride apart: each slot whose address matches the pad's (bytes 0-4, 6, 7) gets len bytes at +off zeroed. -> how many */
static u32 pd_zap(u64 a0, u32 stride, const u8 *k, u32 off, u32 len)
{
	u32 j, t, c = 0;

	for (j = 0; j < 16; j++, a0 += stride)
		if (((A8(a0) ^ A8(k)) & NOPAD) == 0)
		{
			for (t = 0; t < len; t++)
				((volatile u8 *)a0)[off + t] = 0;
			c++;
		}
	return c;
}

u64 ne_btpad_run(u64 obj, u8 *buf, ne_slots *slots)
{
	volatile ne_slots *s = slots;
	int why = pd_read(buf);
	u32 n = why ? 0 : buf[4], i, nrec = 0, nlist = 0;
	u64 r;

	for (i = 0; i < n; i++)
	{
		const u8 *k = buf + PD_HDR + i * PD_ENT;

		if (A8(k) & NOPAD)			/* nothing but padding set: it would match every empty slot */
		{
			nrec += pd_zap(obj + 0x20, 32, k, 8, 4);
			nlist += pd_zap(NE_BT_QUIT_LIST, 8, k, 0, 8);
		}
	}
	s->pscrub = (nlist << 16) | nrec;
	r = ((f_setup)(void *)&d_setup)(obj);
	for (i = 0; i < n; i++)
	{
		const u8 *k = buf + PD_HDR + i * PD_ENT, *rec = k + 0x68;
		u64 adr = A8(k);			/* 8-aligned copy: the stores take a pointer */
		int kr = ((f_key)(void *)&d_key)(NE_BT_STORE, &adr, k + 0xA), rr = NE_PAD_NOCALL;

		if (kr == 0)
			rr = ((f_rec)(void *)&d_rec)(NE_BT_STORE, &adr, rec + 8, rec[0x276] != 0, *(const u32 *)(rec + 0x278));
		s->pkey[i] = kr;
		s->prec[i] = rr;
	}
	for (i = 0; i < NE_BTP_BUF / 8; i++)
		((volatile u64 *)buf)[i] = 0;
	s->ppads = n;
	s->preason = why > 0 ? why : 0;
	s->pst = why < 0 ? 1 : why ? 2 : 3;
	return r;
}
