/* 12-08: net_render.sh only. ne_render.sh's stubs predate these (settings.c's 12-05 rows); the network settings
 * shots never reach them. */
int ne_ship_own(void) { return 1; }
int xmb_face_auto_on(void) { return 0; }
int xmb_face_combo_on(void) { return 0; }
int xmb_face_setting_toggle(int combo) { (void)combo; return 0; }
