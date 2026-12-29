/* PlayStation Prism NE: PS2 games from USB storage under ps2_netemu (lr/netemu/DESIGN.md).
 *
 * Every address below belongs to ONE binary: the mule's flash ps2_netemu.elf, sha1 e92af025
 * (kozarovv's fan-control netemu with Evilnat Cobra 8.5's payload). ne_patch.py refuses any
 * other input. Sources: lr/re_notes/netemu_usb_storage_2026-11-28.md and the 2026-11-29 static
 * read recorded in DESIGN.md "Static facts". */
#ifndef PRISM_NE_H
#define PRISM_NE_H

#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int64_t  s64;

/* ---------------------------------------------------------------- netemu itself */
#define NE_TOC			0x751280ULL

/* netemu's own UFS driver for the internal HDD ("/tmp/x" = /dev_hdd0/tmp/x) */
#define NE_UFS_OPEN		0x1ECC5CULL	/* int  (int unk, const char *path) */
#define NE_UFS_CLOSE		0x1ECB10ULL	/* int  (int fd) */
#define NE_UFS_READ		0x1ED5CCULL	/* s64  (int fd, u64 off, void *buf, u64 len) */
#define NE_UFS_WRITE		0x1ED458ULL	/* s64  (int fd, u64 off, const void *buf, u64 len) */
#define NE_UFS_FSTAT		0x1EC760ULL	/* int  (int fd, ufs_stat *st); st_size: u64 at +0x28 (Cobra's netemu ufs_stat) */
#define NE_STAT_SIZE_OFF	0x28
#define NE_STAT_BUF		256		/* our stat buffers are this big: Cobra's struct is 48 bytes, netemu's own unknown */

/* netemu's sleep: arms a timer and waits in its kernel (sc 7) until the timebase passes
 * now + us; 90 callers. 0xb8f8c -> 0xba198. */
#define NE_USLEEP		0xB8F8CULL	/* int  (u64 us) */
#define NE_PM_DISPATCH		0x2795B8ULL	/* ne34: PS-button menu key dispatcher (listener, mgr, press, repeat) */
#define NE_PM_DRAW_ID		0x27E538ULL	/* ne34: draw text id (textmgr, id, ...) -> handle */
#define NE_PM_DRAW_STR		0x27E4A8ULL	/* ne34: draw a string (textmgr, char *) -> handle */
#define NE_PM_TOP_VT		0x949178ULL	/* ne34: the top page listener's vtable */

/* Sony cellUsbd, linked whole into netemu. The wrappers load the usbd context from
 * toc[0x74ab58] themselves. Request fields are HOST order (big-endian), as the HID driver
 * fills them (0x623c0: bRequest 9 = SET_CONFIGURATION, sth wValue). Descriptors from
 * ScanStaticDescriptor are the raw USB bytes (little-endian fields; the HID probe swaps VID). */
#define NE_USBD_REGISTER_LDD	0x84F74ULL	/* int  (const ne_ldd_ops *) -> core 0x80df0 */
#define NE_USBD_REGISTER_XLDD	0x85684ULL	/* int  (const ne_ldd_ops *) -> core 0x83e60: 12-09 the "extra" (per-interface) LDD
					 * that netemu's HidUsb (ops 0x9367d0) and kgbt use. probe(int dev, u64 *itf_desc) -> 0 and an
					 * interface descriptor; usbd claims that interface (dev+96[bInterfaceNumber], dev+56 = config
					 * value), SET_CONFIGURATION only on the first claim (0x83ad4), then attach(dev). Offered devices:
					 * unclaimed, or claimed only by other extra LDDs (flag 4 at ldd+80; 0x8405c). */
#define NE_USBD_UNREGISTER_LDD	0x84F40ULL	/* int  (const ne_ldd_ops *) -> core 0x80b04 */
#define NE_USBD_SCAN_DESC	0x855A8ULL	/* u8 * (int dev, const u8 *prev, int type) */
#define NE_USBD_OPEN_PIPE	0x85618ULL	/* int  (int dev, const u8 *ep_desc or NULL = control) */
#define NE_USBD_CTRL_XFER	0x85538ULL	/* int  (int pipe, const ne_usb_req *, void *buf, cb, arg) */
#define NE_USBD_INTR_XFER	0x85428ULL	/* int  (int pipe, void *buf, int len, cb, arg); <= 4 KB: core 0x83060 TYPE 3 (12-08,
						 * read from the stock ELF: same shape as BULK below) */
#define NE_USBD_ISO_XFER	0x853DCULL	/* int  (int pipe, ne_iso_req *, iso cb, arg): 12-09, usbd's own iso entry 0x82c1c
						 * (re_notes/netemu_iso_hcd_2026-12-09.md "12-09 later"); netemu itself calls it
						 * (0xcaf08). The pipe's endpoint must be iso (ep+72 == 1) or 0x80011008. */
#define NE_USBD_BULK_XFER	0x854E0ULL	/* int  (int pipe, void *buf, int len, cb, arg); <= 64 KB */
#define NE_USBD_CLOSE_PIPE	0x855E4ULL	/* int  (int pipe) -> core 0x834f0: pipe table lookup (<= 0x3f),
						 * endpoint removed from the controller (0x7a964), its request
						 * list walked. Read 2026-11-29, 6 callers; used only in recovery. */

/* Cobra 8.5's netemu payload as it sits in the mule's file (entry table at 0x3940) */
#define COBRA_OPEN_ISO		0x3960ULL	/* called from 0x135F70 and 0x136FF4 */
#define COBRA_FSTAT_ISO		0x39B0ULL	/* from 0x135FAC */
#define COBRA_READ_ISO_SIZE	0x3A00ULL	/* from 0x1360B8 */
#define COBRA_OPEN_CONFIG	0x3A50ULL	/* from 0x12E520 */
#define COBRA_READ_CONFIG_SIZE	0x3AA0ULL	/* from 0x12E544 */
#define COBRA_DECRYPT_CONFIG	0x3AF0ULL	/* from 0x12E578 */
#define COBRA_CDVD_READ		0x3B40ULL	/* long jump at 0x1377C4 (lis/ori/mtctr/bctr) */

/* ---------------------------------------------------------------- the NE loader (in flash) */
/* netemu's own boot memory map (records at 0x930FE8, mapper 0x16790; lr-f7 11-30) decides where NE may live:
 *   ra_text     EA 0..0x300000          read-only (PP=3), executable  <- ALL our code, in the flash image
 *   ra_data_ro  EA 0x300000..0x800000   read-only, no-exec
 *   ra_data_rw  EA 0x800000..0x3200000  read/write, no-exec, RA = EA  <- ALL our mutable data
 * A store below 0x800000 is a fatal DSI (lv1_panic): the 11-30 power-off was the v1 loader's first store, to its
 * slots at 0x291F00. So v2+ puts code (loader AND module) in the gap kozarovv opened in ra_text, as part of the
 * flash file, and data in ra_data_rw above netemu's _end (0x3175480), a range nothing in netemu uses (0x3175480
 * ..0x3200000, lr-f7). netemu's own boot clear (0x154/0x158, real mode) is patched to zero it every boot. */
#define NE_LDR_BASE		0x290400ULL	/* the loader's code, rodata and toc (read-only) */
#define NE_LDR_END		0x291F00ULL
#define NE_MOD_BASE		0x292000ULL	/* the module image, in the flash file (read-only, executable) */
#define NE_MOD_END		0x2FF000ULL	/* image must end by here */
#define NE_MOD_MAX		(NE_MOD_END - NE_MOD_BASE)
#define NE_DATA_BASE		0x3176000ULL	/* our mutable data, zeroed by netemu's patched boot clear */
#define NE_DATA_END		0x31D0000ULL	/* = the patched clear end; <= 0x3200000 keeps netemu's mapping as it is */
#define NE_SLOTS		NE_DATA_BASE	/* ne_slots: what the loader found */
#define NE_LDR_DATA		(NE_DATA_BASE + 0x100)	/* the loader's bss (ldr.ld) */
#define NE_MOD_DATA		(NE_DATA_BASE + 0x1000)	/* the module's .data / .bss (mod.ld) */
#define NE_BOOT_CLEAR_END_HI	0x154ULL	/* lis r3,hi ; ori r3,r3,lo: the end of netemu's boot bss clear */
#define NE_MOD_MAGIC		0x50524E454D4F4431ULL	/* "PRNEMOD1" */
#define NE_SLOT_MAGIC		0x50524E45534C4F54ULL	/* "PRNESLOT" */
#define NE_ABI			6	/* 6 (ne65bt): + btp, the Bluetooth pad registration body (src/ne_btpad.c) the loader's ne_tr_padreg calls
					 * 5 (ne34): + pmk / pml, netemu's PS-button menu (keys, footer label)
					 * 2: the module is in flash; .data copied, .bss zeroed in NE_MOD_DATA..
					 * 3 (ne16): + hdr.jit / slots.jit, netemu's JIT translator calls the module
					 * 4 (ne17): + hdr.usl / slots.usl, netemu's USB code's sleeps call the module */

/* Hook numbers: one per Cobra entry point the loader fronts */
#define NE_H_OPEN_ISO		0
#define NE_H_FSTAT_ISO		1
#define NE_H_READ_ISO_SIZE	2
#define NE_H_OPEN_CONFIG	3
#define NE_H_READ_CONFIG_SIZE	4
#define NE_H_DECRYPT_CONFIG	5
#define NE_H_CDVD_READ		6
#define NE_HOOKS		7

/* The module image starts with this header; it is linked at NE_MOD_BASE (code) and NE_MOD_DATA (data).
 * Fields after version[] are ABI 2; the ones before keep their ABI 1 offsets. */
typedef struct
{
	u64 magic;		/* NE_MOD_MAGIC */
	u32 abi;		/* NE_ABI */
	u32 size;		/* bytes of image in flash from NE_MOD_BASE (code, rodata, toc, opd, .data's load copy) */
	u32 crc;		/* CRC-32 (IEEE) of the image with this field read as 0 */
	u32 bss;		/* bytes of .bss at bss_vma to zero */
	u64 init;		/* descriptor: int init(const ne_ldr_info *) ; 0 = ok */
	u64 hook[NE_HOOKS];	/* descriptors, 0 = leave Cobra's */
	char version[32];	/* the module's version string */
	u64 data_lma;		/* .data's initial bytes, inside the image */
	u64 data_vma;		/* where .data lives (NE_MOD_DATA..) */
	u64 data_size;
	u64 bss_vma;
	u64 jit;		/* ABI 3: descriptor void jit(u64 ee_pc), 0 = none; the loader's ne_tr_jit calls it right
				 * before netemu's own EE patcher 0x122a4c (translator 0x17f0d4, site 0x17f148) */
	u64 usl;		/* ABI 4: descriptor u64 usl(u64 us, u64 lr) -> the us to sleep, 0 = none; the loader's
				 * ne_tr_usleep calls it before netemu's usleep 0xb8f8c (62 sites in its USB code) */
	u64 pmk;		/* ABI 5: descriptor void pmk(u64 listener, u64 mgr, u64 press, u64 repeat): the PS-button
				 * menu's key dispatch 0x2795b8 (site 0x275a88) calls it first */
	u64 pml;		/* ABI 5: descriptor u64 pml(u64 textmgr, u64 id) -> text handle, or ~0 = draw id as
				 * stock: the footer's 7 `bl 0x27e538` sites (ids 15/16/17/19) */
	u64 btp;		/* ABI 6 (ne65bt): descriptor u64 btp(u64 obj, u8 *buf, ne_slots *s): the pad registration, steps 1..7 of
				 * MODULE_SPEC B3 with the stock call 0xBB6B8 inside. NO .data, NO .bss: it runs before load() */
} ne_mod_hdr;

/* What the loader tells the module: Cobra's functions as callable descriptors. */
typedef struct
{
	u32 abi;
	u32 ldr_version;
	u64 cobra[NE_HOOKS];	/* descriptor addresses (in the loader's data) */
	u64 tries;		/* how many open_iso calls the loader has seen */
	/* ldr_version >= 4 (11-30 diag): at the FIRST open_iso, before ensure(): G+472 (u64 at 0x934158), ra_text's
	 * record +0 (u64 at 0x931798), the boot map count (u32 at 0x930f04). Who zeroes 0x900000..0x9FFFFF? */
	u64 diag[3];
} ne_ldr_info;

typedef struct
{
	u64 magic;		/* NE_SLOT_MAGIC once a module was taken */
	s64 state;		/* 0 not tried, 1 loaded, < 0 why not (NE_LDR_E_*) */
	u64 hook[NE_HOOKS];
	u64 file_size;
	u32 crc_found, crc_want;
	u64 jit;		/* ABI 3: hdr.jit once loaded */
	u64 usl;		/* ABI 4: hdr.usl once loaded */
	u64 pmk, pml;		/* ABI 5 */
	/* ne65bt (MODULE_SPEC B4): what ne_tr_padreg found. state is written LAST. The loader has no log; the module reads this. */
	u32 pst;		/* 0 never ran, 1 no pad file, 2 refused, 3 done */
	u32 preason;		/* with state 2: 1 short 2 magic 3 reserved 4 count 5 length 6 crc 7 addr_mismatch 8 addr_zero 9 dup 10 key_unused
				 * 11 native_id 12 desc_len (the order of padfile.py parse()), 13 fstat error, 14 read error */
	u32 ppads;		/* pads in the file (state 3) */
	u32 pscrub;		/* low half: start-list records zeroed, high half: places of the quit hand-back list zeroed */
	int pkey[4];		/* per pad: result of the key store 0xA75A0 */
	int prec[4];		/* per pad: result of the record store 0xA7834, NE_PAD_NOCALL if the key failed */
	u32 plog;		/* written by the MODULE only: 1 once its one "pads:" line was logged (no static: the module's data window has 32 bytes left) */
	u32 plog_pad;
} ne_slots;

/* ne75mc: what ne_card.c did with the memory cards. Its code has no log (it may run before the module is set up), ne_card_report() reads this. In the
 * rest of the ne_slots page: nobody but the boot clear touches it otherwise. Not part of ne_slots, so the loader stays as it is */
typedef struct
{
	u32 kind;		/* the card in the slot: 0 none yet, 1 8 MB, 2 32 MB, 3 32 MB but its upper part could not be read (slot left empty) */
	u32 load_ms;		/* reading the upper part and copying it to video memory */
	u32 loads;		/* cards loaded */
	u32 saves;		/* saves with something to write in the upper part, */
	u32 blocks;		/* 16 KB blocks written by them, */
	u32 save_ms;		/* time of the last one, without the lower part */
	u32 fails;		/* blocks that could not be written */
	u32 logged;		/* ne_card_report's: loads + saves + fails in its last line */
} ne_card_stat;

typedef struct
{
	ne_card_stat card[2];
	u32 lines;		/* ne_card_report's: lines so far */
	/* ne77vo, not the cards': the picture size for the TV (ne_vout.c). In this page because netemu may ask before the module is set up */
	u32 vout;		/* cfg video=: 0 as before, 1 native, 2 720p, 3 1080i, 4 1080p */
	u32 vseen;		/* 1 the display thread has seen the choice, 2 used it (or the PS3 does not allow it), 3 logged */
	u32 lat;		/* ne78lat, not the cards': the address of the list events go into, 0 = off (ne_lat.c) */
} ne_card_log;
#define NE_CARD_LOG		((volatile ne_card_log *)(NE_SLOTS + sizeof(ne_slots)))
_Static_assert(sizeof(ne_slots) + sizeof(ne_card_log) <= NE_LDR_DATA - NE_SLOTS, "the cards' numbers must end before the loader's bss");

#define NE_BT_SETUP		0xBB6B8ULL	/* netemu: register the PS3's own pads; the stock call at 0xBAAA0 */
#define NE_BTP_BUF		2976		/* the loader's bss buffer for the pad file (4 pads = 2972 bytes, rounded to 8) */
#define NE_PAD_NOCALL		0x7FFFFFFF


#define NE_LDR_E_BUSY		(-1)	/* set while loading: a re-entry finds Cobra */
#define NE_LDR_E_NOFILE		(-2)	/* ABI 1 only: no module file */
#define NE_LDR_E_SIZE		(-3)
#define NE_LDR_E_READ		(-4)
#define NE_LDR_E_MAGIC		(-5)	/* ABI 2: no module in the flash image: stock behaviour */
#define NE_LDR_E_HDR		(-6)
#define NE_LDR_E_CRC		(-7)
#define NE_LDR_E_BSS		(-8)
#define NE_LDR_E_INIT		(-9)

/* ---------------------------------------------------------------- cellUsbd shapes */
typedef struct
{
	u64 name;		/* const char * */
	u64 probe;		/* descriptor: int probe(int dev)   0 = mine, -1 = not */
	u64 attach;		/* descriptor: int attach(int dev)  0 = ok */
	u64 detach;		/* descriptor: int detach(int dev)  0 = ok */
} ne_ldd_ops;

typedef struct
{
	u8  bmRequestType;
	u8  bRequest;
	u16 wValue;		/* host order */
	u16 wIndex;
	u16 wLength;
} ne_usb_req;

typedef void (*ne_usb_cb)(int result, int count, void *arg);

#define USB_DT_DEVICE		1
#define USB_DT_CONFIG		2
#define USB_DT_INTERFACE	4
#define USB_DT_ENDPOINT		5

#endif
