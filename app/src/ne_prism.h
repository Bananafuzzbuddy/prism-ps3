/* Prism on non-BC consoles (lr/netemu/PRISM_SLIM_DESIGN.md): the console side of the NE netemu. ne_install.c on
 * sysFs and webMAN, the online switch, and what Install / Remove do around the swap (the stand-in disc, the patches). */
#ifndef PRISM_APP_NE_PRISM_H
#define PRISM_APP_NE_PRISM_H

#define NE_APP_SETUP	"/dev_hdd0/game/PRSM00001/USRDIR/setup"
#define NE_SRC_SELF	NE_APP_SETUP "/ps2_netemu_ne.self"	/* the ne19 release build (lr/out/ne19.tested) */
#define NE_SRC_PATCH	NE_APP_SETUP "/ne72hs.nepatch"	/* option A: our bytes only; 0.97 ne72hs (lr/netemu_rel_hs72/rel_ne72hs, target ELF 88b6a509): ne64dns + network games + BT pads + USB 2.0 + headset fix */
#define NE_SRC_CHT	NE_APP_SETUP "/prism_ne.cht"		/* SaveMGO's codes (lr/netemu/cheats/prism_ne.cht) */
#define NE_SRC_CARRIER	NE_APP_SETUP "/carrier.iso"		/* setup.c SRC_CARRIER */
#define NE_CHT		"/dev_hdd0/tmp/prism_ne.cht"		/* where the module reads the patches */
#define NE_ONLINE_OFF	"/dev_hdd0/game/PRSM00001/USRDIR/ps2_online_off.txt"	/* the switch: there = online off */

int ne_prism_state(void);			/* ne_install.h NE_*: what is in flash now (reads, never writes) */
int ne_ship_own(void);				/* 12-05: 1 = option A (this Prism patches the console's own netemu) */
int ne_prism_shipped(void);			/* 1 = this Prism carries its netemu file */
extern int ne_ship_seen;			/* 0.90: ne_prism_shipped() as check_console last saw it (the home tile reads it) */
int ne_prism_install(char *msg, int n);		/* setup.c setup_install on non-BC: 1 / 0 / < 0 as ne_install */
void ne_prism_refresh_patches(void);	/* main.c at start on non-BC: this Prism's patch file replaces an older one */
int ne_prism_remove(char *msg, int n);		/* setup.c setup_remove on non-BC */
int ne_prism_recover(char *msg, int n);		/* main.c at start on non-BC: 0 nothing, 1 repaired, < 0 not */
int ne_online_on(void);				/* the PS2 network adapter for netemu starts (default on) */
int ne_online_set(int on);			/* 0 = saved */

#endif
