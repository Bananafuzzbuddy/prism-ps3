/* 12-15: SETTINGS "Repair a Bluetooth DS4 at the XMB" (ctlfix_core.h: what is wrong and the rule). Prism only reads the
 * registry. The write is made by USRDIR/ctlfix.sprx through the XMB's own call, once, after the user said yes AND left
 * Prism. CECHA / B / C / E on 4.93, and only with a Bluetooth helper that does not make the records again. */
#ifndef PRISM_APP_CTLFIX_H
#define PRISM_APP_CTLFIX_H
#include "ctlfix_core.h"

void ctlfix_refresh(void);		/* reads the registry and the marks: when SETTINGS opens, and once at start-up */
ctlfix_state_t ctlfix_now(void);	/* as of the last refresh: no file access */
int ctlfix_count(void);
/* what to say for the state now, one line (the note line); NULL = nothing */
const char *ctlfix_text(void);
/* after the user's yes. 0 = asked: leave Prism. < 0 = nothing was changed. Say ctlfix_text() either way */
int ctlfix_go(void);
/* a PS2 start must wait (pressed, and not restarted yet): the line to say; NULL = go ahead */
const char *ctlfix_blocks_ps2(void);
/* once at start-up: what the last repair did, after the restart; NULL = nothing to say */
const char *ctlfix_startup(void);

#endif
