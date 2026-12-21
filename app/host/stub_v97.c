/* 0.97 test 5: stand-ins so the PC renderer (render.sh) links against today's screens; render only */
#include <string.h>
#include "ui.h"
#include "games.h"
#include "ctlfix_core.h"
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
int ne_row(int a, int b, int c) { (void)a; (void)b; (void)c; return 0; }
int ne_online_on(void) { return 1; }
int ne_online_set(int on) { (void)on; return 0; }
int ne_ship_seen;
int ne_ship_own(void) { return 1; }
int ne_prism_shipped(void) { return 1; }
int ne_direct_slots(char a[0x81], char b[0x81]) { a[0] = b[0] = 0; return 0; }
int ps2cap_xmb_slots(char a[0x81], char b[0x81]) { a[0] = b[0] = 0; return 0; }
int opl_emu(void) { return 0; }
int opl_bt_on(void) { return 0; }
int opl_bt_set(int on) { (void)on; return 0; }
int opl_bt_make_key(void) { return 0; }
int psp_launcher_game(const game_t *g) { (void)g; return 0; }
int gs_game_get(const game_t *g, const char *k, char *o, int n) { (void)g; (void)k; if (n) o[0] = 0; return 0; }
void card_row_text(const game_t *g, char *o, int n) { (void)g; if (n) strncpy(o, "Card: Ask at start", n - 1), o[n - 1] = 0; }
int card_have_32(void) { return 1; }
int server_row_text(const game_t *g, char *o, int n) { (void)g; if (n) strncpy(o, "Suggested: PSRewired", n - 1), o[n - 1] = 0; return 0; }
int server_choose(const game_t *g) { (void)g; return -1; }
