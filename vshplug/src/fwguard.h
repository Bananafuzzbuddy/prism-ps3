/* 0.98: the XMB modules' side of fw_row.bin (fwrow.h writes it; lr/backport/BUILD_SPEC_fw_rows.md section 3).
 * A module reads the file once and calls fwg_check() BEFORE any write or call. The file must be whole (length, magic,
 * format, CRC-32), every guard address must lie in VSH's own window, and the live XMB code must hold exactly the row's
 * word at every guard. Anything else: the module does nothing.
 *
 * No library call, no console call, no call through a pointer: the includer defines u32 and FWG_PEEK(address), how to
 * read one live word, so the same lines run in the modules and in host/fwguard_test.c on the PC. Rules kept here:
 *   - nothing is read from VSH until the whole file has passed (pass 1 looks at the file only);
 *   - the guards must come in rising address order and are read in that order; the first wrong word ends it. A row left
 *     over from other system software fails at one of its first (lowest) words, which every XMB build has mapped;
 *   - a file with no guards is refused (it would prove nothing). */
#ifndef PRISM_FWGUARD_H
#define PRISM_FWGUARD_H

#define FWG_PATH	"/dev_hdd0/game/PRSM00001/USRDIR/fw_row.bin"
#define FWG_FORMAT	1u
#define FWG_GUARD_MAX	256u
#define FWG_HEAD	(8u + 4u + 32u + 8u + 8u * 4u + 8u * 2u * 4u + 8u * 8u * 4u)	/* 404: all before n_guard */
#define FWG_FILE_MAX	(FWG_HEAD + 4u + FWG_GUARD_MAX * 8u + 4u)			/* 2460 */
#define FWG_LO		0x00010000u	/* VSH's text starts here */
#define FWG_HI		0x00800000u	/* nothing at or above this is ever read */

/* fwg_check's answers. 0 = go. The names in the log line are fwg_why()'s. */
#define FWG_OK		0
#define FWG_MISSING	1	/* no file (the caller's: fwg_check is not asked) */
#define FWG_LENGTH	2
#define FWG_MAGIC	3
#define FWG_VERSION	4
#define FWG_CRC		5
#define FWG_EMPTY	6
#define FWG_WINDOW	7
#define FWG_ORDER	8
#define FWG_GUARD	9

static u32 fwg_be32(const unsigned char *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | (u32)p[3]; }

static u32 fwg_crc32(const unsigned char *p, u32 n)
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

/* b[0..n): the file as read. *at: which guard refused (WINDOW, ORDER, GUARD), else 0; *count: how many guards the file has. */
static int fwg_check(const unsigned char *b, u32 n, u32 *at, u32 *count)
{
	static const unsigned char magic[8] = { 'P', 'R', 'S', 'M', 'F', 'W', 'R', '1' };
	const unsigned char *g;
	u32 i, k, a, last = 0;

	*at = 0;
	*count = 0;
	if (n < FWG_HEAD + 4u + 4u || n > FWG_FILE_MAX)
		return FWG_LENGTH;
	for (i = 0; i < 8; i++)
		if (b[i] != magic[i])
			return FWG_MAGIC;
	if (fwg_be32(b + 8) != FWG_FORMAT)
		return FWG_VERSION;
	k = fwg_be32(b + FWG_HEAD);
	if (k > FWG_GUARD_MAX || n != FWG_HEAD + 4u + k * 8u + 4u)
		return FWG_LENGTH;
	if (fwg_be32(b + n - 4) != fwg_crc32(b, n - 4))
		return FWG_CRC;
	if (k == 0)
		return FWG_EMPTY;
	*count = k;
	g = b + FWG_HEAD + 4;
	for (i = 0; i < k; i++)		/* pass 1: the file only */
	{
		a = fwg_be32(g + i * 8);
		if (a < FWG_LO || a > FWG_HI - 4u || (a & 3u))
		{
			*at = i;
			return FWG_WINDOW;
		}
		if (i && a <= last)
		{
			*at = i;
			return FWG_ORDER;
		}
		last = a;
	}
	for (i = 0; i < k; i++)		/* pass 2: the live words, lowest address first */
		if ((u32)FWG_PEEK(fwg_be32(g + i * 8)) != fwg_be32(g + i * 8 + 4))
		{
			*at = i;
			return FWG_GUARD;
		}
	return FWG_OK;
}

static const char *fwg_why(int r)
{
	return r == FWG_MISSING ? "fwrow refused why=missing" : r == FWG_LENGTH ? "fwrow refused why=length"
		: r == FWG_MAGIC ? "fwrow refused why=magic" : r == FWG_VERSION ? "fwrow refused why=version"
		: r == FWG_CRC ? "fwrow refused why=crc" : r == FWG_EMPTY ? "fwrow refused why=empty"
		: r == FWG_WINDOW ? "fwrow refused why=window" : r == FWG_ORDER ? "fwrow refused why=order"
		: r == FWG_GUARD ? "fwrow refused why=guard" : "fwrow ok";
}
#endif
