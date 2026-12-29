/* Prism on non-BC consoles (lr/netemu/PRISM_SLIM_DESIGN.md): which way a PS2 start goes. Plain C, no console calls:
 * host/ne_gate_test.c runs it for every model family, game kind and place. */
#ifndef PRISM_APP_NE_GATE_H
#define PRISM_APP_NE_GATE_H

enum
{
	NE_ROUTE_NATIVE = 0,	/* 0.87's own path and answers, untouched (every BC console, every unknown model) */
	NE_ROUTE_NE = 1,	/* netemu with the NE module: ne_cfg + mount + webMAN's press (launch.c ne_launch) */
	NE_ROUTE_REFUSE = 2	/* not started; *why says what to do */
};

/* family: check.c model_family(chk.model) (3 = no PS2 hardware: slims, CECHG and later); installed: the NE netemu
 * is in flash (ne_install.h NE_INSTALLED); kind / where: game_t's (games.h) */
int ne_route(int family, int installed, int kind, int where, const char **why);

/* 0.90 (Bananafuzzbuddy 12-04: "i don't want to convert anyone's netemu's into mine"): what the SETTINGS netemu row offers. ship: this
 * Prism carries the NE netemu (USRDIR/setup/ps2_netemu_ne.self; build_app.sh NE_SHIP, 0 in 0.90). Without it nothing is
 * installed or updated, ever; a console that already has an NE netemu (this Prism's or an older one) is offered Remove,
 * so a tester can go back to the stock file. ne: ne_install.h NE_* */
enum { NE_ROW_NONE = 0, NE_ROW_ABSENT = 1, NE_ROW_INSTALL = 2, NE_ROW_UPDATE = 3, NE_ROW_REMOVE = 4 };
int ne_row(int cobra, int ne, int ship, int hen);	/* 0.98: hen (chk.hen) != 0: NONE, whatever else */

/* 12-16 (Bananafuzzbuddy: "make sure that text is fixed for netemu console play"): what a PS2 game copied to a USB drive can do there,
 * for the copy screen's device line. nonbc: chk.nonbc; installed: chk.ne == NE_INSTALLED. "" = it plays from there */
const char *usb_ps2_note(int nonbc, int installed);

/* 0.98: on HEN (chk.hen) a PS2 disc image does not start on any model: no "install PS2 netemu" there. hen = 0: as usb_ps2_note */
const char *usb_ps2_note_hen(int nonbc, int installed, int hen);
/* the refusal text for a PS2 start on HEN on a non-BC console (route NE or REFUSE); main.c uses it when chk.hen is set */
const char *ne_hen_why(void);
/* the row's words in SETTINGS for ne_row's answer; hen: "PS2 netemu: needs a CFW" (never Install, Update or Remove) */
const char *ne_row_label(int row, int hen);

#endif
