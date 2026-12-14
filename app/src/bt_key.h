/* Bluetooth DS4 (experimental, 0.95): the link-key file the BT OPL helper reads, /dev_hdd0/tmp/prism_bt.key, made from
 * the console's OWN /dev_flash2/etc/xRegistry.sys (read only). Port of lr/opl/btds4/make_bt_key.py (the BT session's,
 * 12-10..13). The keys never leave the console: never logged, never shown, never copied anywhere else, never shipped.
 * Plain C with no console calls: host/bt_key_test.c runs it on the PC. */
#ifndef PRISM_APP_BT_KEY_H
#define PRISM_APP_BT_KEY_H
#include <stddef.h>
#include <stdint.h>

#define BT_KEY_FILE	"/dev_hdd0/tmp/prism_bt.key"
#define BT_KEY_MAX	4		/* the helper reads at most 4 */
#define BT_KEY_BYTES	(12 + BT_KEY_MAX * 24)

/* reg = the xRegistry.sys bytes (n). out gets "PRISMBT1", u32 BE count, count x { BD_ADDR_T 8, key 16 }.
 * Returns the bytes written (12 + 24 * count), 0 = no paired DS4 key found (nothing to write), < 0 = out too small.
 * *found (if not NULL) = every key record seen, even past BT_KEY_MAX. */
int bt_key_make(const uint8_t *reg, size_t n, uint8_t *out, size_t on, int *found);

/* 12-13 (the E01 gate run's FAIL; BT session's root cause, checked here against the E01's capture): the PS2 start block
 * carries the XMB's Bluetooth controller list, 16 x BD_ADDR_T at block +0x98 (capture file +0xA8). Prism's OPL start
 * sends a CAPTURED block, whose list can predate a newly paired DS4: the emulator then does not know the DS4 and the
 * helper takes the wrong path. bt_ctl_list rebuilds the list from the live registry: /setting/bt/controllerN/linkkey
 * +4..+11 into slot N-1, then every paired DS4 (hidN with a key) not listed yet into the first free slot.
 * Returns the slots used (0..16), -1 = bad arguments. */
#define BT_CTL_SLOTS	16
#define BT_CTL_BYTES	(BT_CTL_SLOTS * 8)
#define BT_CTL_BLK_OFF	0x98	/* in the 0x4F0 gx block (ps2cap_block) */
int bt_ctl_list(const uint8_t *reg, size_t n, uint8_t list[BT_CTL_BYTES]);

#endif
