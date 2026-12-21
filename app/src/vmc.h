/* The PS3's virtual memory cards (/dev_hdd0/savedata/vmc): PS2 cards (.VM2, the PS2 card
 * filesystem in 512-byte pages, each followed by 16 spare bytes) and PS1 cards (.VM1, the raw
 * 128 KB card). Read into memory whole; saves listed with their titles and icons. */
#ifndef PRISM_APP_VMC_H
#define PRISM_APP_VMC_H
#include <ppu-types.h>
#include "ui.h"

#define VMC_DIR		"/dev_hdd0/savedata/vmc"
#define MC_CARDS	256	/* 0.97 test: every card file is LISTED (was 8, loaded); only the one on screen is read whole */
#define MC_SAVES	48
#define MC_VERTS	3000
#define ICON_PX		128

typedef struct
{
	char dir[33];		/* PS2: the save's folder; PS1: the save's file name */
	char title[72];		/* from icon.sys / the PS1 header, in the font's characters */
	char when[20];		/* "YYYY-MM-DD" or "" */
	u32 bytes;
	int nfiles;
	int first;		/* PS1: first block; PS2: the folder's first cluster */
	int blocks;		/* PS1: blocks used */
	int slot;		/* PS2: its entry's index in the root directory */
	int dirlen;		/* PS2: the folder's entry count, from the ROOT entry (its own "." holds 0) */
	/* the icon */
	int icon;		/* 1 = drawable */
	tex_t tex;		/* PS2: 128 x 128; PS1: 16 x 16 per frame */
	u8 *px;
	short *v;		/* PS2: nv x (x, y, z, nx, ny, nz, u, v) */
	int nv;
	float cx, cy, cz, k;
	int frames;		/* PS1: 1..3 */
	/* v0.27: the icon drawn once, at canvas size, for when it is not the chosen save (mcard.c) */
	u32 *still;		/* sw x sh, key-coloured where the icon is not */
	short sw, sh, sox, soy;	/* size; top left relative to the icon's centre, canvas pixels */
} save_t;

typedef struct
{
	char path[160];
	char name[64];		/* the file's name without .VM2 / .VM1 */
	int ps1;
	int ok;			/* 1 = formatted and readable */
	u8 *raw;
	long len;
	/* PS2 geometry */
	int page, ppc, cl, spare;
	u32 alloc_offset, alloc_end, rootdir, ifc[32];
	int free_kb;
	int n;
	save_t saves[MC_SAVES];
	/* 0.97 test: the list (vmc_load_all) and the 32 MB card (vmcbank.h) */
	int loaded;		/* 1 = read whole (vmc_focus); 0 = only path, name and ps1 are known */
	unsigned used;		/* 0.97 test 2: when it was last asked for (vmc_focus keeps the newest VMC_KEEP read) */
	int bank, head;		/* a part of a complete 32 MB card: 1..4 and the index of its part 1; else 0, -1 */
} card_t;

extern card_t *cards;	/* 0.97 test: n_cards entries, A-Z */
extern int n_cards;

int  vmc_load_all(void);		/* LISTS every card in VMC_DIR (nothing read); returns how many */
/* 0.97 test: read cards[a] (and cards[b], b >= 0) whole; every other card's memory is given back. 0 = a was read */
int  vmc_focus(int a, int b);
/* 0.97 test 2: cards read whole are KEPT, up to VMC_KEEP; the one used longest ago is given back first.
 * vmc_prefetch: read k ahead (1 = read now, 0 = already in memory); pin stays. */
#define VMC_KEEP	6
int  vmc_prefetch(int k, int pin);
int  vmc_n_loaded(void);
#ifndef __PPU__
int  vmc_list_dir(const char *dir);	/* the PC tests: vmc_load_all for a folder of theirs */
#endif
int  vmc_load(card_t *c, const char *path);	/* one card file (also used by the PC tests) */
void vmc_free(card_t *c);
/* a whole file of a PS2 save (into a malloc'd buffer the caller frees); length in *len */
u8  *vmc_read_file(card_t *c, const save_t *s, const char *name, u32 *len);

/* vmcw.c: change a card file. Before any change the card file as it was is written to
 * vmc_bak_dir/<file name>. 0 = done; else why[] says why not, and the file is untouched. */
extern const char *vmc_bak_dir;
int vmc_copy(card_t *from, int si, card_t *to, char *why, int why_n);
int vmc_delete(card_t *c, int si, char *why, int why_n);
/* v0.67: a PS2 save as a .psu file (what uLaunchELF, mymc and PCSX2's tools pass around): written from a
 * card, or brought into one. The card is changed only by vmc_import_psu, under the same backup rule. */
int vmc_export_psu(card_t *c, int si, const char *path, char *why, int why_n);
int vmc_import_psu(const char *path, card_t *to, char *why, int why_n);
int vmc_psu_name(const char *path, char *name, unsigned *files);	/* name[33]: the save's folder in the file; 0 = it is a .psu */
/* 12-08 (the network settings page, netcnf.c): a PS2 save's files read whole, and the save written back with a
 * changed set of files (unchanged ones keep their clusters and entries; one backup, one write; the card is reread) */
typedef struct { char name[33]; u8 *data; u32 len; } vmc_file;
int  vmc_ps2_files(card_t *c, int si, vmc_file *f, int max, char *why, int why_n);	/* how many, or -1 */
void vmc_files_free(vmc_file *f, int n);
int  vmc_ps2_rewrite(card_t *c, int si, const vmc_file *f, int n, const u8 stamp[8], char *why, int why_n);	/* stamp: vmc_stamp(now) */
/* vmcnew.c (v0.79): a new, empty card file, and a card's name. Neither touches an existing card's bytes. */
#define VMC_PS2_BYTES	8650752L	/* 16384 pages of 512 + 16 */
#define VMC_PS1_BYTES	131072L
#define VMC_NAME_MAX	28
void vmc_stamp(unsigned long long unix_s, u8 out[8]);		/* the clock as a PS2 card's time (Japan's, as a PS2 keeps it) */
void vmc_new_ps2_image(u8 *img, const u8 stamp[8]);		/* what the PS3's own new card holds (host/vmcnew_test.sh) */
void vmc_new_ps1_image(u8 *img);
int  vmc_name_ok(const char *name, char *why, int why_n);	/* 0 = a card may be called that */
int  vmc_same_name(const char *file, const char *name);
int  vmc_new(const char *dir, const char *name, int ps1, unsigned long long unix_s, char *why, int why_n);
int  vmc_rename(const char *dir, const char *old_file, const char *new_name, char *new_file, int new_file_n, char *why, int why_n);
/* 0.97 test (vmcnew.c): a 32 MB card = four new 8 MB cards (vmcbank.h); a card's file moved to bak (kept[] = where) */
int  vmc_new_bank(const char *dir, const char *base, unsigned long long unix_s, char *why, int why_n);
int  vmc_delete_card(const char *dir, const char *file, const char *bak, char *kept, int kept_n, char *why, int why_n);
int  vmc_xmb_note(const char *file);	/* 12-12: put the card on the XMB's list when it is next in front (vmcxmb.c) */
/* the ECC the PS2 card keeps for each 128 bytes (checked against every written page of the
 * owner's three cards, 6327 of 6327) */
void vmc_ecc128(const u8 *chunk, u8 out[3]);

#endif
