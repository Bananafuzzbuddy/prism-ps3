/* 0.95 (Bananafuzzbuddy 12-13): "Bluetooth DS4 (experimental)" for OPL starts on gxemu consoles (CECHC / CECHE); 0.95.2: hwemu (CECHA / CECHB) too. The setting, and
 * this console's link-key file made from its own xRegistry (bt_key.h). Nothing here runs unless the setting is on. */
#ifndef PRISM_APP_OPL_BT_H
#define PRISM_APP_OPL_BT_H

#define OPL_BT_ON_FILE	"/dev_hdd0/game/PRSM00001/USRDIR/bt_ds4_on.txt"	/* there = on (default off) */
#define OPL_BT_REG	"/dev_flash2/etc/xRegistry.sys"

int opl_bt_on(void);
int opl_bt_set(int on);		/* 0 = saved; turning it off also deletes the key file */
/* the key file from this console's xRegistry, written and read back: the number of paired DS4 keys in it (1..4),
 * 0 = none paired (the file is deleted), < 0 = the registry could not be read or the file not written. The keys are
 * never logged or shown; every buffer that held them is wiped. */
int opl_bt_make_key(void);
/* 12-13: the controller list the last opl_bt_make_key built from the same registry read (bt_key.h bt_ctl_list), to go
 * into the PS2 start block of a Bluetooth OPL start; NULL when the last make_key made no key file */
const unsigned char *opl_bt_ctl(int *used);

#endif
