/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Prism on non-BC consoles, option A: patch this console's own netemu (ne_own.h). The calling pattern is the one
 * a session proved on the real files (lr/netemu/selfkit_cr_harness/skc_real.c, 8/8, 12-05). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ne_own.h"
#include "selfkit.h"
#include "sk_crypto.h"

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/* "NEPATCH2" = NEPATCH1 + a copy table after the records: u32 n, n x (u32 to, u32 from, u32 len). Bytes of Sony's that
 * Prism needs a second time (the Wi-Fi chip's 32) are not in the patch: it only says where the console's own netemu has them. */
#define PATCH2_MAGIC	"NEPATCH2"
#define COPY_N_MAX	16
#define COPY_LEN_MAX	4096

static int overlap(uint32_t a, uint32_t an, uint32_t b, uint32_t bn) { return a < b + bn && b < a + an; }

/* 1 = a record or a copy writes into [off, off + len): what is copied must be the console's own bytes. ct = the copy table */
static int written(const uint8_t *p, size_t ct, uint32_t off, uint32_t len)
{
	uint32_t count = be32(p + 52), n = be32(p + ct), i, l;
	size_t at = 56;

	for (i = 0; i < count; i++, at += 6 + l)
	{
		l = (uint32_t)p[at + 4] << 8 | p[at + 5];
		if (overlap(off, len, be32(p + at), l))
			return 1;
	}
	for (i = 0; i < n; i++)
		if (overlap(off, len, be32(p + ct + 4 + 12 * i), be32(p + ct + 12 + 12 * i)))
			return 1;
	return 0;
}

int ne_own_patch_check(const uint8_t *p, size_t pn, uint8_t base[20], uint8_t target[20], uint32_t *size)
{
	uint32_t count, i, off, len, esz, to, n;
	size_t at = 56, ct;
	int v2;

	if (pn < 56)
		return -1;
	v2 = !memcmp(p, PATCH2_MAGIC, 8);
	if (!v2 && memcmp(p, NE_OWN_PATCH_MAGIC, 8))
		return -1;
	esz = be32(p + 48);
	count = be32(p + 52);
	for (i = 0; i < count; i++)
	{
		if (at + 6 > pn)
			return -1;
		off = be32(p + at);
		len = (uint32_t)p[at + 4] << 8 | p[at + 5];
		if (len == 0 || at + 6 + len > pn || off > esz || len > esz - off)
			return -1;
		at += 6 + len;
	}
	if (v2)
	{
		ct = at;
		if (pn - ct < 4)
			return -1;
		n = be32(p + ct);
		if (n == 0 || n > COPY_N_MAX || pn - ct != 4 + 12 * (size_t)n)
			return -1;
		for (i = 0; i < n; i++)		/* all bounds first: written() reads the whole table */
		{
			to = be32(p + ct + 4 + 12 * i);
			off = be32(p + ct + 8 + 12 * i);
			len = be32(p + ct + 12 + 12 * i);
			if (len == 0 || len > COPY_LEN_MAX || to > esz || len > esz - to || off > esz || len > esz - off)
				return -1;
		}
		for (i = 0; i < n; i++)
			if (written(p, ct, be32(p + ct + 8 + 12 * i), be32(p + ct + 12 + 12 * i)))
				return -1;
		at = pn;
	}
	if (at != pn)
		return -1;
	if (base)
		memcpy(base, p + 8, 20);
	if (target)
		memcpy(target, p + 28, 20);
	if (size)
		*size = esz;
	return 0;
}

static void apply(uint8_t *elf, const uint8_t *p)
{
	uint32_t count = be32(p + 52), i, off, len;
	size_t at = 56;

	for (i = 0; i < count; i++)
	{
		off = be32(p + at);
		len = (uint32_t)p[at + 4] << 8 | p[at + 5];
		memcpy(elf + off, p + at + 6, len);
		at += 6 + len;
	}
	if (!memcmp(p, PATCH2_MAGIC, 8))	/* the check saw to it that nothing above wrote where these are read */
	{
		count = be32(p + at);
		for (i = 0; i < count; i++)
			memcpy(elf + be32(p + at + 4 + 12 * i), elf + be32(p + at + 8 + 12 * i), be32(p + at + 12 + 12 * i));
	}
}

#define SAY(...) snprintf(msg, (size_t)mn, __VA_ARGS__)

int ne_own_prepare(const uint8_t *stock, size_t n, const char *keys, size_t kn, const uint8_t *curves, size_t cn,
		   const uint8_t *patch, size_t pn, uint8_t **out, size_t *on, char *msg, int mn)
{
	uint8_t base[20], target[20], d[20];
	uint32_t esz;
	struct sk_keys k;
	struct skc_ctx *c = NULL;
	struct sk_crypto p;
	uint8_t *elf = NULL, *hdr = NULL, *sec = NULL, *cand = NULL, *chk = NULL;
	size_t ecap, scap, ccap, w = 0, ow = 0;
	char why[160] = "";
	int r, rc;

	*out = NULL;
	*on = 0;
	msg[0] = 0;
	memset(&k, 0, sizeof k);
	if (ne_own_patch_check(patch, pn, base, target, &esz))
	{
		SAY("Prism's netemu patch file is damaged: reinstall the Prism .pkg. Nothing changed");
		return NEO_PATCH;
	}
	c = calloc(1, sizeof *c);
	ecap = (size_t)esz + 65536;
	scap = n + ecap;
	ccap = n + ecap;
	elf = malloc(ecap);
	chk = malloc(ecap);
	hdr = malloc(65536);
	sec = malloc(scap);
	cand = malloc(ccap);
	if (!c || !elf || !chk || !hdr || !sec || !cand)
	{
		SAY("Not enough memory to patch netemu (about 50 MB): close other things and try again. Nothing changed");
		r = NEO_MEMORY;
		goto done;
	}
	if ((rc = skc_load(keys, kn, curves, cn, &k, c, why, sizeof why)) != 0)
	{
		SAY("The keys on the USB stick could not be used (%s). Nothing changed", why);
		r = NEO_KEYS;
		goto done;
	}
	skc_provider(&p, c);
	if ((rc = skc_selftest(c)) != 0)
	{
		SAY("Prism's crypto self-test failed (check %d). Nothing changed", rc);
		r = NEO_SELFTEST;
		goto done;
	}
	{
		struct sk_buffer H = { hdr, 65536 }, S = { sec, scap }, E = { elf, ecap };

		rc = sk_decrypt(stock, n, &k, &p, H, S, E, &w);
	}
	if (rc != SK_OK)
	{
		SAY("This console's netemu could not be read with these keys (selfkit %d). Nothing changed", rc);
		r = NEO_DECRYPT;
		goto done;
	}
	p.sha1(p.ctx, elf, w, d);
	if (w != esz || memcmp(d, base, 20))
	{
		SAY("This console's netemu (ELF sha1 %02x%02x%02x%02x) is not the one Prism's patch is for "
		    "(%02x%02x%02x%02x, Evilnat 4.93). Nothing changed", d[0], d[1], d[2], d[3], base[0], base[1], base[2], base[3]);
		r = NEO_BASE;
		goto done;
	}
	apply(elf, patch);
	p.sha1(p.ctx, elf, w, d);
	if (memcmp(d, target, 20))
	{
		SAY("The patched netemu is not the tested build. Nothing changed");
		r = NEO_TARGET;
		goto done;
	}
	{
		struct sk_buffer C = { cand, ccap };

		rc = sk_rewrap(stock, n, &k, &p, elf, w, C, &ow);
	}
	if (rc != SK_OK || ow == 0)
	{
		SAY("Could not build the new netemu file (selfkit %d). Nothing changed", rc);
		r = NEO_REWRAP;
		goto done;
	}
	{
		/* the candidate must decrypt, with a good signature and section hashes, to exactly the patched ELF */
		struct sk_buffer H = { hdr, 65536 }, S = { sec, scap }, E = { chk, ecap };

		rc = sk_verify(stock, n, cand, ow, &k, &p, elf, w, H, S, E);
	}
	if (rc != SK_OK)
	{
		SAY("The new netemu file did not check out (selfkit %d). Nothing changed", rc);
		r = NEO_VERIFY;
		goto done;
	}
	*out = cand;
	*on = ow;
	cand = NULL;
	SAY("netemu patched and signed (%u bytes)", (unsigned)ow);
	r = NEO_OK;
done:
	if (c)
		skc_wipe(c, &k);
	else
		sk_wipe(&k, sizeof k);
	if (elf)
		sk_wipe(elf, ecap);
	if (chk)
		sk_wipe(chk, ecap);
	if (sec)
		sk_wipe(sec, scap);
	if (hdr)
		sk_wipe(hdr, 65536);
	free(c);
	free(elf);
	free(chk);
	free(hdr);
	free(sec);
	free(cand);
	return r;
}

static int hex64(const char *s)
{
	int i;

	for (i = 0; i < 64; i++)
		if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f')))
			return 0;
	return 1;
}

int ne_own_record_parse(const char *t, size_t n, char stock[65], char current[65])
{
	char buf[256];
	const char *a, *b;

	if (n == 0 || n >= sizeof buf)
		return -1;
	memcpy(buf, t, n);
	buf[n] = 0;
	a = strstr(buf, "stock=");
	b = strstr(buf, "current=");
	if (!a || !b || !hex64(a + 6) || !hex64(b + 8))
		return -1;
	memcpy(stock, a + 6, 64);
	stock[64] = 0;
	memcpy(current, b + 8, 64);
	current[64] = 0;
	return strcmp(stock, current) ? 0 : -1;
}

int ne_own_record_format(char *buf, int bn, const char *stock, const char *current, const char *target)
{
	int k = snprintf(buf, (size_t)bn, "stock=%s\ncurrent=%s\n%s%s%s", stock, current,
			 target ? "target=" : "", target ? target : "", target ? "\n" : "");

	return k > 0 && k < bn ? 0 : -1;
}

static int hex40(const char *s)
{
	int i;

	for (i = 0; i < 40; i++)
		if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f')))
			return 0;
	return s[40] == 0 || s[40] == '\n' || s[40] == '\r';
}

int ne_own_record_target(const char *t, size_t n, char target[41])
{
	char buf[256];
	const char *a;

	target[0] = 0;
	if (n == 0 || n >= sizeof buf)
		return -1;
	memcpy(buf, t, n);
	buf[n] = 0;
	a = strstr(buf, "target=");
	if (!a || (a != buf && a[-1] != '\n') || !hex40(a + 7))
		return -1;
	memcpy(target, a + 7, 40);
	target[40] = 0;
	return 0;
}

int ne_own_patch_target_hex(const uint8_t *patch, size_t pn, char hex[41])
{
	uint8_t t[20];
	int i;

	hex[0] = 0;
	if (ne_own_patch_check(patch, pn, NULL, t, NULL))
		return -1;
	for (i = 0; i < 20; i++)
		snprintf(hex + 2 * i, 3, "%02x", t[i]);
	return 0;
}
