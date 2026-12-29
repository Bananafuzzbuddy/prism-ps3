/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Prism on non-BC consoles, option A (lr/netemu/NETEMU_OWN_PATCH_A.md, PRISM_OWNPATCH_HANDOVER.md): patch THIS console's
 * own ps2_netemu.self in memory and re-sign it on the console. Prism ships no netemu SELF, only the .nepatch (our own
 * loader/module bytes + patched words, no Sony code) and never any key. The keys are the user's scetool `keys` +
 * `ldr_curves`, read from a USB stick (PRISM_KEYS folder) for an Install. Since the update after 0.98 (Bananafuzzbuddy 12-24) the
 * player may let Prism keep a copy of those two files on the console's hard disk for later Updates: ne_keep.h has the
 * whole rule. Nowhere else are they written, logged or copied.
 *
 * Plain C, no console calls: host/ne_own_test.c runs it on synthetic SELFs. */
#ifndef PRISM_APP_NE_OWN_H
#define PRISM_APP_NE_OWN_H
#include <stddef.h>
#include <stdint.h>

#define NE_OWN_PATCH_MAGIC	"NEPATCH1"
#define NE_OWN_RECORD		"/dev_hdd0/prism_backup/ne_own.rec"	/* "stock=<sha256>\ncurrent=<sha256>\n[target=<sha1>\n]" */

enum { NEO_OK = 0, NEO_PATCH = -1, NEO_KEYS = -2, NEO_SELFTEST = -3, NEO_DECRYPT = -4, NEO_BASE = -5,
	NEO_TARGET = -6, NEO_REWRAP = -7, NEO_VERIFY = -8, NEO_MEMORY = -9 };

/* Check a .nepatch alone: magic, record bounds, exact length. 0 = good; base / target ELF sha1 and ELF size out. */
int ne_own_patch_check(const uint8_t *patch, size_t pn, uint8_t base_sha1[20], uint8_t target_sha1[20], uint32_t *elf_size);

/* stock = the console's own flash file (n bytes). keys / curves = the user's scetool files. patch = the .nepatch.
 * On NEO_OK: *out (malloc'd, the caller frees) holds the new SELF, signed, that decrypts to exactly the patch's target
 * ELF (checked by sk_verify in separate buffers). Every key copy and the decrypted ELF are wiped on every path.
 * msg: one line for the player and the log, never any key byte. */
int ne_own_prepare(const uint8_t *stock, size_t n, const char *keys, size_t kn, const uint8_t *curves, size_t cn,
		   const uint8_t *patch, size_t pn, uint8_t **out, size_t *on, char *msg, int mn);

/* the record of an own-patched install: parse / format (64-hex sha256 each). 0 = good. */
int ne_own_record_parse(const char *text, size_t n, char stock[65], char current[65]);
/* 0.94: target = the .nepatch's target ELF sha1 (40 hex) the install was made from, or NULL to leave the line out (0.91-0.93
 * records have none). ne_own_record_target reads it back: 0 = a good target line, -1 = none or malformed. */
int ne_own_record_format(char *buf, int bn, const char *stock, const char *current, const char *target);
int ne_own_record_target(const char *text, size_t n, char target[41]);
/* the patch's target ELF sha1 as 40 lowercase hex; 0 = a good patch */
int ne_own_patch_target_hex(const uint8_t *patch, size_t pn, char hex[41]);

#endif
