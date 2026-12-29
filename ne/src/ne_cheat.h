/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The user's cheats (ne65cht): a second code list, run about 60 times a second. See ne_cheat.c. */
#ifndef PRISM_NE_CHEAT_H
#define PRISM_NE_CHEAT_H
#include "ne.h"

#define NE_CHEAT_FILE	"/tmp/prism_cheats.cht"		/* /dev_hdd0/tmp/prism_cheats.cht: Prism writes it for each start */
#define NE_CHEAT_PAIRS	1024
#define NE_CHEAT_HOOKS	8
#define NE_CHEAT_WAITS	4				/* @wait lines */
#define NE_CHEAT_GRACE	60				/* runs the first @wait word must hold if the others do not */
#define NE_CHEAT_FILL	0x4000u				/* a 4-type's word limit; a 5-type's is 4 bytes for each of these */

int  ne_cheat_load(const char *serial);	/* thread context, after ne_cht_load (it takes over that file's text buffer) */
void ne_cheat_report(void);		/* thread context: log the counters */

#endif
