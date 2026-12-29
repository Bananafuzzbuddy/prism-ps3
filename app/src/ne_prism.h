/* Prism on non-BC consoles (lr/netemu/PRISM_SLIM_DESIGN.md): the console side of the NE netemu. ne_install.c on
 * sysFs and webMAN, the online switch, and what Install / Remove do around the swap (the stand-in disc, the patches). */
#ifndef PRISM_APP_NE_PRISM_H
#define PRISM_APP_NE_PRISM_H

#define NE_APP_SETUP	"/dev_hdd0/game/PRSM00001/USRDIR/setup"
#define NE_SRC_SELF	NE_APP_SETUP "/ps2_netemu_ne.self"	/* the ne19 release build (lr/out/ne19.tested) */
#define NE_SRC_PATCH	NE_APP_SETUP "/ne82fix.nepatch"	/* option A: our bytes only; 0.99 ne82fix (lr/netemu_lat82/rel_ne82fix, target ELF 10fa8e36) = ne72hs + cheats / patches + 32 MB cards + the picture size line + the PS menu at its right size at 1080 + less input delay (the fix= line) + the empty slot of a DS3 on its cable (test 7 was ne81fix, target ELF c31c1ab2, without that last one; test 6 was ne80vo, target ELF 997267a1; to test 5 it was ne77vo, target ELF 2a284370); 0.97 ne72hs (target ELF 88b6a509) was: ne64dns + network games + BT pads + USB 2.0 + headset fix */
#define NE_SRC_CHT	NE_APP_SETUP "/prism_ne.cht"		/* SaveMGO's codes (lr/netemu/cheats/prism_ne.cht) */
#define NE_SRC_CARRIER	NE_APP_SETUP "/carrier.iso"		/* setup.c SRC_CARRIER */
#define NE_CHT		"/dev_hdd0/tmp/prism_ne.cht"		/* where the module reads the patches */
#define NE_ONLINE_OFF	"/dev_hdd0/game/PRSM00001/USRDIR/ps2_online_off.txt"	/* the switch: there = online off */

int ne_prism_state(void);			/* ne_install.h NE_*: what is in flash now (reads, never writes) */
/* 0.99: 1 = as of the last ne_prism_state(): the flash file matches Prism's install record (parsed, its own pins), this
 * package's patch file reads and is good, and the record's target IS that patch's target. Anything missing, unreadable
 * or damaged, a bench or build pin, no record, an older Prism's netemu: 0. What only THIS emulator can do (a 32 MB card,
 * the picture size) asks this. ne_prism_state alone is not enough: it also says Installed when the package's patch
 * cannot be read, and for a flash file the build's own pin names. Never asked on a console with PS2 hardware: 0 there. */
int ne_prism_exact(void);
int ne_ship_own(void);				/* 12-05: 1 = option A (this Prism patches the console's own netemu) */
int ne_prism_shipped(void);			/* 1 = this Prism carries its netemu file */
extern int ne_ship_seen;			/* 0.90: ne_prism_shipped() as check_console last saw it (the home tile reads it) */
int ne_prism_install(char *msg, int n);		/* setup.c setup_install on non-BC: 1 / 0 / < 0 as ne_install */
void ne_prism_refresh_patches(void);	/* main.c at start on non-BC: this Prism's patch file replaces an older one */
int ne_prism_remove(char *msg, int n);		/* setup.c setup_remove on non-BC */
/* the next update (Bananafuzzbuddy 12-24, ne_keep.h): the keys may be kept on the console after an Install that worked */
int ne_prism_keys_kept(void);			/* 1 = Prism holds a copy of the keys on the hard disk (option A only) */
void ne_prism_keep_set(int keep);		/* the Install box's choice for the NEXT ne_prism_install only; 1 again after it */
int ne_prism_keys_forget(char *msg, int n);	/* the kept keys alone, no flash write: 1 deleted, 0 none, -1 something is left */
int ne_prism_recover(char *msg, int n);		/* main.c at start on non-BC: 0 nothing, 1 repaired, < 0 not */
int ne_online_on(void);				/* the PS2 network adapter for netemu starts (default on) */
int ne_online_set(int on);			/* 0 = saved */

#endif
