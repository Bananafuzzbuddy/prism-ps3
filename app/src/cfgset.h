#ifndef PRISM_CFGSET_H
#define PRISM_CFGSET_H
/* 0.99 (Bananafuzzbuddy 12-25, "both in 0.99"): Settings' "PS2 game configs". Default ON: the file CFGSET_OFF there = off. On, a PS2
 * game started under netemu gets its config from the player's own installed PS2 config pack beside the image Prism
 * mounts (cfg_place.h); off, Prism places none and takes its last one away. A config the player put there stays, on or off. */
#define CFGSET_OFF	"/dev_hdd0/game/PRSM00001/USRDIR/config_off.txt"
#define CFGSET_PACK	"/dev_hdd0/game/PS2CONFIG/USRDIR/CONFIG"
int cfg_apply_on(void);
int cfg_pack_there(void);	/* the pack's folder is on this console */
int cfg_apply_set(int on);	/* 0 = saved; the choice holds until Prism closes either way */
#endif
