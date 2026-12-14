/* ne34: headset levels from netemu's PS-button menu (ne_pm.c) */
#ifndef NE_PM_H
#define NE_PM_H

#include "ne.h"

#define NE_PM_MIC	0
#define NE_PM_CHAT	1
#define NE_PM_GAME	2
#define NE_PM_N		3

extern volatile int ne_pm_q12[NE_PM_N];	/* Q12 gains, 4096 = 1.0 */
extern u32 ne_pm_keys, ne_pm_labels, ne_pm_calls, ne_pm_last_press, ne_pm_last_rep, ne_pm_or_press;
extern u64 ne_pm_last_vt, ne_pm_last_l;
void h_pmk(u64 listener, u64 mgr, u64 press, u64 repeat);
u64 h_pml(u64 tm, u64 id);
void ne_pm_levels(int *lvl);
void ne_pm_load(void);
void ne_pm_save(void);
extern u32 ne_pm_saves, ne_pm_loaded;

#endif
