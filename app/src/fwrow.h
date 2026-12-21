/* 12-19: firmware rows (lr/backport/BUILD_SPEC_fw_rows.md). Which console is this, by the sha256 of its vsh.self, and
 * what the XMB modules may do on it. fwrow_core.c has no console calls (host/fwrow_test.sh runs it on the PC);
 * fwrow.c is the console half. The rows themselves are fw_rows.h, made by lr/backport/tools/fw_rows_gen.py: never edited. */
#ifndef PRISM_APP_FWROW_H
#define PRISM_APP_FWROW_H
#include <stddef.h>
#include <stdint.h>
#if defined(__PPU__) || defined(__CELLOS_LV2__)
#include <ppu-types.h>
#else
typedef uint32_t u32;
typedef uint16_t u16;
#endif

#define FW_FACE		1u
#define FW_BTFIX	2u
#define FW_VMCREG	4u
#define FW_CTLFIX	8u
#define FW_ALL		(FW_FACE | FW_BTFIX | FW_VMCREG | FW_CTLFIX)

typedef struct {
	const char *vsh_sha256; unsigned long long vsh_size; const char *what;	/* "4.92.2 Evilnat CEX, PEX, ..." */
	unsigned allow;			/* FW_FACE | FW_BTFIX | FW_VMCREG | FW_CTLFIX */
	unsigned tested;		/* 1 = run on a console (only the E01 row today) */
	u32 slot_render, mode_at, fade_at, settings_obj, code_hi;	/* face */
	u32 ctl_get, ctl_set, ctl_toc;					/* ctlfix */
	u32 ctl_range[8][2]; u32 ctl_hash[8][8];			/* ctlfix: address, words; sha256 */
	u16 n_guard; const u32 (*guard)[2];				/* [address, word] */
} fw_row_t;

/* SAFETY RULE: the XMB modules still have the 4.93 PEX addresses compiled in and do not read fw_row.bin yet. The app
 * turns btfix / vmcreg / ctlfix on only for a row whose module values equal row 0's (fw_row_compiled). */
const fw_row_t *fw_row_find(unsigned long long size, const char *sha_hex);	/* size first, then sha (any case); NULL = none */
int fw_row_count(void);
const fw_row_t *fw_row_at(int i);
int fw_row_compiled(const fw_row_t *r);			/* 1 = module values identical to row 0's; NULL = 0 */
int fw_allows(const fw_row_t *r, unsigned what);	/* r && compiled && (allow & what) */
unsigned fw_row_mods(const fw_row_t *r);		/* the FW_* bits the app may act on: allow if compiled, else 0 */

/* fw_row.bin: "PRSMFWR1", u32 format (1), sha256 (32 raw bytes), u64 size, slot_render mode_at fade_at settings_obj code_hi
 * ctl_get ctl_set ctl_toc, ctl_range[8][2], ctl_hash[8][8], u32 n_guard, n_guard x (address, word), CRC-32 (IEEE) of all
 * before it. Everything big-endian, as on the PS3. */
#define FW_ROW_MAGIC	"PRSMFWR1"
#define FW_ROW_FORMAT	1
#define FW_GUARD_MAX	256
#define FW_ROW_FILE_MAX	(8 + 4 + 32 + 8 + 8 * 4 + 8 * 2 * 4 + 8 * 8 * 4 + 4 + FW_GUARD_MAX * 8 + 4)

typedef struct {
	unsigned char sha256[32]; unsigned long long size;
	u32 slot_render, mode_at, fade_at, settings_obj, code_hi, ctl_get, ctl_set, ctl_toc;
	u32 ctl_range[8][2]; u32 ctl_hash[8][8];
	unsigned n_guard; u32 guard[FW_GUARD_MAX][2];
} fw_rowfile_t;

int fw_row_file(const fw_row_t *r, unsigned char *out, int n);		/* length, or -1 (NULL row, bad hash, no room) */
int fw_row_parse(const unsigned char *in, int n, fw_rowfile_t *o);	/* 0 = good; <0 = refused (-1 length, -2 magic, -3 version, -4 CRC) */
u32 fw_crc32(const unsigned char *p, size_t n);

/* console half (fwrow.c) */
const fw_row_t *fw_row(void);		/* this console's row, once per run; NULL = unknown or unreadable */
int fw_gate(unsigned what);		/* fw_allows(fw_row(), what) */
int fw_row_write(void);			/* /dev_hdd0/game/PRSM00001/USRDIR/fw_row.bin: 0 written / already right / deleted, <0 failed */
#endif
