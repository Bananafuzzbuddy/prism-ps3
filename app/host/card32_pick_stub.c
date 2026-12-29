/* card32_pick_test: everything src/cardpick.c calls that building its list (cp_scan, no card read) must NOT reach.
 * A call to any of these is a failure of the test, said by name. No header is read here on purpose. */
#include <stdio.h>
#include <stdlib.h>
#define NOT(n) void n(void) { printf("FAIL  the list building called %s\n", #n); exit(98); }
NOT(backdrop) NOT(cardpop_draw) NOT(cardpop_top) NOT(dp_apply) NOT(dp_count) NOT(dp_find) NOT(dp_get) NOT(dp_load)
NOT(dp_say) NOT(dp_suggest) NOT(frame) NOT(frame_rect) NOT(gfx_dead) NOT(gfx_present) NOT(gs_game_get) NOT(gs_game_set)
NOT(gs_old_live) NOT(ne_online_on) NOT(netcopy) NOT(netcopy_line) NOT(netcopy_order) NOT(pad_buttons) NOT(progress)
NOT(ps2cap_card_set) NOT(ps2cap_card_get) NOT(ps2cap_card2_set) NOT(rect) NOT(spectrum_bar) NOT(ui_draw) NOT(ui_now_s) NOT(vmc_bank_part) NOT(vmc_bank_save_is_game)
NOT(vmc_bank_suggest) NOT(vmc_file_is32) NOT(vmc_free) NOT(vmc_load)
