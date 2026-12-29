#include <stdio.h>
/* Prism on non-BC consoles: what settings.c asks ne_prism.c, for the PC renderer (ne_render.sh) */
int stub_ne_on = 1, stub_ne_ship = 1;
int ne_ship_seen = 1;	/* 0.90: screens.c's home tile */

int ne_online_on(void) { return stub_ne_on; }
int ne_online_set(int on) { stub_ne_on = on; return 0; }
int ne_prism_shipped(void) { return stub_ne_ship; }
/* the next update (Bananafuzzbuddy 12-24): what settings.c asks about the kept keys. Weak: host/keep_render.sh links the real
 * src/ne_keep.c for the line the box shows */
int stub_keys_kept, stub_keep_set = -1;
int ne_prism_keys_kept(void) { return stub_keys_kept; }
void ne_prism_keep_set(int keep) { stub_keep_set = keep; }
int ne_prism_keys_forget(char *m, int n) { snprintf(m, n, "The kept keys were deleted. The next Update needs the PRISM_KEYS stick"); stub_keys_kept = 0; return 1; }
__attribute__((weak)) const char *ne_keep_line(int kept, int keep) { (void)kept; (void)keep; return "Keys: (stand-in line)"; }
