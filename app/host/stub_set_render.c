/* 0.98 test 1: stand-ins for the PC renderer of the Settings page (set_render.sh): what settings.c asks that needs the console */
#include <stdio.h>
#include <string.h>
#include "netgames.h"
#include "netg_own.h"
#include "usbhs.h"
#include "bt_pads_ps3.h"
#include <string.h>
#include "ui.h"
#include "games.h"
#include "ctlfix_core.h"
/* from stub_v97.c, minus the netemu rows (the real ne_gate.c and stub_ne_render.c answer those here) */
ctlfix_state_t ctlfix_now(void) { return CF_OFF; }
const char *ctlfix_text(void) { return ""; }
void ctlfix_refresh(void) {}
int ctlfix_go(void) { return 0; }
int xmb_face_on(void) { return 0; }
int xmb_face_gate(void) { return 0; }
int xmb_face_stopped(void) { return 0; }
int xmb_face_combo_on(void) { return 0; }
int xmb_face_auto_on(void) { return 0; }
const char *xmb_face_why(void) { return ""; }
void xmb_face_visit(void) {}
int xmb_face_toggle(char *m, int n) { if (n) m[0] = 0; return 0; }
int xmb_face_setting_toggle(int c) { (void)c; return 0; }
int xmb_face_confirm(char *m, int n) { if (n) m[0] = 0; return 0; }
int ne_ship_own(void) { return 1; }
int ne_direct_slots(char a[0x81], char b[0x81]) { a[0] = b[0] = 0; return 0; }
int ps2cap_xmb_slots(char a[0x81], char b[0x81]) { a[0] = b[0] = 0; return 0; }
int opl_emu(void) { return 0; }
int opl_bt_on(void) { return 0; }
int opl_bt_set(int on) { (void)on; return 0; }
int opl_bt_make_key(void) { return 0; }
int psp_launcher_game(const game_t *g) { (void)g; return 0; }
int gs_game_get(const game_t *g, const char *k, char *o, int n) { (void)g; (void)k; if (n) o[0] = 0; return 0; }
void card_row_text(const game_t *g, char *o, int n) { (void)g; if (n) strncpy(o, "Asked at the first start", n - 1), o[n - 1] = 0; }
int card2_row_text(const game_t *g, char *o, int n) { (void)g; if (n) strncpy(o, "The XMB's card", n - 1), o[n - 1] = 0; return 0; }
int card_have_32(void) { return 1; }
#ifdef UI_SERVER_TEXT	/* host/ui_render.sh: the row's real words from the real table (dnspre.c is linked there) */
#include "dnspre.h"
int server_row_text(const game_t *g, char *o, int n)
{
	const int s = dp_suggest(g->id);

	if (s >= 0)
		snprintf(o, (size_t)n, "Auto: %s", dp_get(s)->name);
	else
		snprintf(o, (size_t)n, "Auto: none known");
	return 0;
}
void server_table_ready(void) { }
#else
int server_row_text(const game_t *g, char *o, int n) { (void)g; if (n) strncpy(o, "Suggested: PSRewired", n - 1), o[n - 1] = 0; return 0; }
#endif
int server_choose(const game_t *g) { (void)g; return -1; }

int stub_ng_state = 1;	/* 1 = a server set, no streaming address; 2 = both, and a long test answer */

int ng_load(ng_cfg *c)
{
	memset(c, 0, sizeof *c);
	snprintf(c->server, sizeof c->server, "192.168.1.76");
	if (stub_ng_state == 2)
		snprintf(c->nsip, sizeof c->nsip, "192.168.1.242");
	return 1;
}

int ng_scan(game_t *l, int *n, int max) { (void)l; (void)n; (void)max; return 0; }

int ng_test(char *msg, int n)
{
	snprintf(msg, (size_t)n, "9 PS2 games found on 192.168.1.76, but they will not start: the streaming module's address must not be the PS3's own (online games would fail: DNAS -612).");
	return -1;
}

int ng_keys(const game_t *g, char *k, int n, char *w, int wn) { (void)g; (void)k; (void)n; (void)w; (void)wn; return -1; }
uint32_t nge_own_ip(void) { return (192u << 24) | (168u << 16) | (1u << 8) | 17u; }
int usbhs_on(void) { return 0; }
int usbhs_set(int on) { (void)on; return 0; }
int bt_pads_on(void) { return 0; }
int bt_pads_set(int on) { (void)on; return 0; }

#ifdef PRISM_PATCH_APPLY	/* the game page's and NETWORK's patch rows: the words only; the popups are host/pick_render.sh's */
int patches_can(const game_t *g) { return g->kind != KIND_OPL && g->kind < 4; }
int patches_pick_text(const game_t *g, char *o, int n) { int on = g->id[0] == 'S' && g->id[2] == 'U'; snprintf(o, (size_t)n, "%s", on ? "2 on" : "Off"); return on; }
void patches_pick(const game_t *g) { (void)g; }
void patches_browse(void) { }
#endif
#ifdef PRISM_CONFIG_APPLY
int ui_cfg_on = 1;	/* host/ui_shots.inc reads both */
int cfg_apply_on(void) { return ui_cfg_on; }
int cfg_apply_set(int on) { ui_cfg_on = on != 0; return 0; }
int ui_cfg_pack = 1;	/* host/ui_shots.inc sets it */
int cfg_pack_there(void) { return ui_cfg_pack; }
#endif
#ifdef PRISM_CONFIG_FETCH	/* the NETWORK row's words only; the screen itself is host/cfgsrc_screen_test.sh's */
int ui_cfgsrc_opened;
void configs_browse(void) { ui_cfgsrc_opened++; }
int configs_row_text(char *o, int n) { snprintf(o, (size_t)n, "%s", "configs.a-long-site-name-of-mine.example.org"); return 1; }
#ifdef PRISM_FILE_FETCH	/* 0.99 test 9: the same row opens three kinds; their screens are host/filesrc_screen_test.sh's */
void files_browse(void) { ui_cfgsrc_opened++; }
int files_row_text(char *o, int n) { snprintf(o, (size_t)n, "%s", "2 of 3 set"); return 1; }
#endif
#endif
