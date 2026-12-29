/* Which patch file belongs to a game (serial and program checksum), and whether what is there is a patch file. */
/* PS2 patch look-up for Prism: which file to ask for, from where, and whether what came back is a patch file.
 * Pure C, no console calls; the app does the request with its existing https_req (net.c) and keeps the file locally.
 * Design: lr/ps2_patches/DESIGN_patch_toggle_dns.md, Part C (a session, 2026-12-17). Not in the app yet.
 * No patch file is bundled or mirrored: the user's console fetches one file from the source on the user's press. */
#ifndef PRISM_PN_FETCH_CORE_H
#define PRISM_PN_FETCH_CORE_H
#include <stdint.h>

#define PN_BODY_MAX	(64 * 1024)	/* one known file is larger (79,392 bytes, counted on a copy of 2026-09): it is refused here */

/* the same shape as discid.h's disc_rd: len bytes at byte off of the image into buf, 0 = read */
typedef int (*pn_rd)(void *ctx, unsigned long long off, unsigned char *buf, unsigned len);

/* A source is one config line, so it can be changed or removed without a new release:
 *     a name | https://a.site/a/folder/
 * '#' starts a comment line. Only https:// is taken. The prefix must end with '/'. */
typedef struct
{
	char name[64];		/* shown on screen: "From <name>" */
	char host[128];
	char prefix[192];	/* the path before the file name, starting and ending with '/' */
} pn_src;

/* the sources in a config text (one per line), at most max. Returns how many were taken. */
int pn_src_parse(const char *text, pn_src *out, int max);

/* "SLUS_213.59" + 0x053D2239 -> "<prefix>SLUS-21359_053D2239.pnach" into out.
 * Returns its length, or -1: the serial is not 4 capitals, '_', 3 digits, '.', 2 digits (nothing else goes into a URL);
 * -2: out too small. */
int pn_path(const pn_src *s, const char *serial, uint32_t crc, char *out, int n);

/* PCSX2's game CRC of the boot file (Elfheader.cpp ElfObject::GetCRC: XOR of the file's size/4 little-endian
 * 32-bit words; a tail of 1-3 bytes is NOT counted), read from the image through rd.
 * sec / data: the layout, as discid.c (2048/0; raw Mode 2 2352/24; raw Mode 1 2352/16). boot: the file name the
 * SYSTEM.CNF names, without ";1" ("SLUS_213.59"); looked up in the ROOT directory, case ignored.
 * 0 = *crc set (and *size if not NULL); -1 no ISO9660 volume; -2 root not readable; -3 no such file in the root;
 * -4 a read failed; -5 the file is not bigger than an ELF header (52 bytes; PCSX2 refuses that too) or is over 64 MB
 * (Prism's own limit: the PS2 has 32 MB of RAM; PCSX2 allows up to 2 GB). Not checked: the ELF magic. */
int pn_elf_crc(void *ctx, pn_rd rd, int sec, int data, const char *boot, uint32_t *crc, uint32_t *size);

/* Is a response body a .pnach? 0 = yes; -1 empty or over PN_BODY_MAX; -2 a NUL or other binary byte; -3 looks like
 * HTML or GitHub's "404: Not Found"; -4 no "patch=" line at all. The app keeps nothing it refused. */
int pn_accept(const char *body, int len);

/* For the Patches screen: one line per [section] with its author, "Widescreen 16:9 - PeterDelta & No.47", or
 * "... - author not named". Lines end in '\n'. Returns the number of sections (out cut to n, always ended). */
int pn_credits(const char *body, int len, char *out, int n);

#endif
