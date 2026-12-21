#ifndef USBHS_H
#define USBHS_H
/* 0.97 test 13 (Bananafuzzbuddy 12-19; lr/netemu_usbhs/uhs1/SHIP_PLAN.md): Settings' "PS2 USB 2.0 speed (experimental)". Default
 * OFF: the file USBHS_FILE there = on. On, a PS2 game started from a USB drive under netemu gets usbhs=2 in its cfg
 * (ne_cfg.c); the module (ne70uhs and later) then reads the stick at USB 2.0, and falls back to 1.1 by itself when it
 * cannot. An HDD or network game never gets the key; a module without usbhs support ignores it. */
#define USBHS_FILE	"/dev_hdd0/game/PRSM00001/USRDIR/usbhs.txt"
int usbhs_on(void);
int usbhs_set(int on);	/* 0 = saved; the choice holds until Prism closes either way */
#endif
