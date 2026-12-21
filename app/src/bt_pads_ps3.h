/* 0.97 RC2: Settings' "Bluetooth pad support" on consoles with the netemu patch (bt_pads.h has the file and its rules).
 * Default OFF: the file BT_PADS_ON_FILE there = on. On, Prism writes /dev_hdd0/tmp/prism_pads.bin from this console's
 * own pairing when it is turned on and again at every Prism start (a pad paired since then is picked up), and the
 * netemu module (ne65bt's loader, in ne72hs) registers those pads at every PS2 start: from Prism, webMAN or the XMB.
 * Off deletes the pad file. The keys stay on the console; nothing here logs them. */
#ifndef PRISM_APP_BT_PADS_PS3_H
#define PRISM_APP_BT_PADS_PS3_H

#define BT_PADS_ON_FILE	"/dev_hdd0/game/PRSM00001/USRDIR/btpads.txt"
#define BT_PADS_REG	"/dev_flash2/etc/xRegistry.sys"

int bt_pads_on(void);
/* on: save the setting, then bt_pads_refresh(). Returns its answer; -3 = the setting could not be saved.
 * off: delete the setting and the pad file. 0 = both gone, -1 = not */
int bt_pads_set(int on);
/* the pad file from the registry now: > 0 = pads written and read back, 0 = no DS4 / DualSense paired (no file),
 * -1 = the registry could not be read or was refused (no file), -2 = the write or the read-back failed (no file) */
int bt_pads_refresh(void);
/* RC3: no pad file (Prism start with the option off). 0 = none there afterwards */
int bt_pads_clear(void);
#endif
