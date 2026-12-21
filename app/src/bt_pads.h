/* 0.97 RC2 (Bananafuzzbuddy 12-20, via the manager): Bluetooth pads in PS2 games under netemu. The netemu module (ne65bt's loader,
 * in ne72hs) registers every pad listed in /dev_hdd0/tmp/prism_pads.bin; with no file it does exactly what stock does
 * (lr/netemu_pad/MODULE_SPEC.md B4, B5). This file is the app's writer of that file: a port of
 * lr/netemu_pad/pctool/mk_padfile.py (make) + lr/netemu_pad/padfile.py (fix_hat, build, parse), which wrote the file for
 * the 12-17 slim runs. host/bt_pads_test.c holds it to those two, byte for byte.
 * LOCAL ONLY: the file holds the console's own link keys, read from its own /dev_flash2/etc/xRegistry.sys. They are never
 * logged, shown, copied anywhere else or shipped. Plain C with no console calls. */
#ifndef PRISM_APP_BT_PADS_H
#define PRISM_APP_BT_PADS_H
#include <stddef.h>
#include <stdint.h>

#define BT_PADS_FILE	"/dev_hdd0/tmp/prism_pads.bin"
#define BT_PADS_MAX	4
#define BT_PADS_HDR	12
#define BT_PADS_KEY	0x68
#define BT_PADS_REC	0x27C
#define BT_PADS_ENTRY	(BT_PADS_KEY + BT_PADS_REC)
#define BT_PADS_BYTES	(BT_PADS_HDR + BT_PADS_MAX * BT_PADS_ENTRY)

/* reg = the xRegistry.sys bytes (n). out gets the pad file of every paired DS4 v1 / v2, DualSense and DualSense Edge
 * (hid1..hid4), each record with the hat fix. Returns the file's size, 0 = no such pad (write nothing, delete the file),
 * -1 = refused (the registry or the pads are not as expected: mk_padfile.py stops there too), -2 = bad arguments.
 * *pads (if not NULL) = the pads in the file. */
int bt_pads_make(const uint8_t *reg, size_t n, uint8_t *out, size_t on, int *pads);

/* padfile.parse: 0 = a valid file, otherwise a reason code (BT_PADS_E_*), safe to log */
enum { BT_PADS_OK, BT_PADS_E_SHORT, BT_PADS_E_MAGIC, BT_PADS_E_RESERVED, BT_PADS_E_COUNT, BT_PADS_E_LENGTH, BT_PADS_E_CRC,
	BT_PADS_E_ADDR_MISMATCH, BT_PADS_E_ADDR_ZERO, BT_PADS_E_DUP, BT_PADS_E_KEY_UNUSED, BT_PADS_E_NATIVE_ID, BT_PADS_E_DESC_LEN };
int bt_pads_check(const uint8_t *d, size_t n);

/* padfile.fix_hat on one record blob (BT_PADS_REC bytes), in place. 1 = changed, 0 = left as it was, -1 = padfile.py
 * would give a blob of another size (then build() refuses it) */
int bt_pads_fix_hat(uint8_t rec[BT_PADS_REC]);

uint32_t bt_pads_crc32(const uint8_t *p, size_t n);	/* zlib.crc32 */
#endif
