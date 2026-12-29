/* a session 2026-12-24: the one thing the option (a) candidate rests on that no test of its own covers.
 * launch_own() asks ne_direct_ready() BEFORE the mount step; ne_launch() asks it again AFTER ne_direct_prepare() and the
 * mount (launch.c 827). The candidate's matrix (ne_launch_test.c own()) stands in for ne_direct_ready() with a variable.
 * Here: the REAL ne_direct.c and the REAL ps2cap_check on the fake disk of host/ne_direct_fs_test.c, for every state of
 * the module's copy: the answer before ne_direct_prepare() must be the answer after it.
 * Built by ne_direct_twice_test.sh. (Taken into host/ by a session on 12-24, unchanged but for this line; the original is
 * lr/run_098final_slim/rereview_b5_2026-12-24/b5_ready_twice_test.c.) */
#define main fs_main	/* the fake disk and Cobra's stand-in come from the existing test; its own main is not run */
#include "ne_direct_fs_test.c"
#undef main

static ps2cap_live_t b5_lv;	/* the live settings this test hands to the check */

void b5_live_read(ps2cap_live_t *lv)
{
	*lv = b5_lv;
}

static unsigned char good[NE_BOOTPARAM_SZ];
#define CARD	"B5CARD.VM2"

/* an XMB block the real check accepts: a product, wired, DHCP, slot 1 = CARD, slot 2 empty; then Cobra's file of it */
static void make_good(int product, const char *slot1)
{
	static unsigned char vsh[0x600 + NE_BOOTPARAM_SZ], net[0x40];
	int i;

	srand(1224);
	for (i = 0; i < (int)sizeof vsh; i++)
		vsh[i] = (unsigned char)(rand() & 0xFF);
	vsh[0x0B] = 0;
	memset(vsh + 0x0C, 0, 0x20);
	vsh[0x2C] = 0;
	memset(vsh + 0x4D0, 0, 8);
	memset(vsh + 0x98, 0, 8 * 11);
	vsh[0x98 + 7] = 1;
	for (i = 0; i < 8; i++)
		vsh[i] = (unsigned char)(NOW >> (56 - 8 * i));
	vsh[0x08] = (unsigned char)product;
	vsh[0x09] = 0;
	vsh[0x31] = 0;
	vsh[0x3AE] = 0;
	memset(vsh + 0x11E, 0, 0x80);
	memset(vsh + 0x19E, 0, 0x80);
	strcpy((char *)vsh + 0x11E, slot1);
	cobra_0x8204(vsh, NE_DIRECT_ARGS, good, net);
}

static int n_cases;

/* before = ready(); prepare; after = ready(). Both must be want. A copy of the right size must come through unchanged */
static void twice(const char *what, int want)
{
	static unsigned char snap[NE_BOOTPARAM_SZ];
	char name[200];
	mf_t *c = mf_find(NE_BOOTCOPY);
	const int sized = c && c->n == NE_BOOTPARAM_SZ;
	int before, after;

	n_cases++;
	if (sized)
		memcpy(snap, c->d, NE_BOOTPARAM_SZ);
	before = ne_direct_ready();
	ne_direct_prepare();
	after = ne_direct_ready();
	c = mf_find(NE_BOOTCOPY);
	snprintf(name, sizeof name, "%s: before the mount step %d, after ne_direct_prepare %d, want %d", what, before, after, want);
	ok(name, before == after && before == want);
	snprintf(name, sizeof name, "%s: after prepare the copy is 0x26F4 bytes%s", what, sized ? ", the same bytes as before" : ", all zero");
	ok(name, c && c->n == NE_BOOTPARAM_SZ && (sized ? !memcmp(c->d, snap, NE_BOOTPARAM_SZ) : (c->d[0] == 0 && !memcmp(c->d, c->d + 1, NE_BOOTPARAM_SZ - 1))));
	printf("   %-78s before %d  after %d\n", what, before, after);
}

int main(void)
{
	static unsigned char zeros[NE_BOOTPARAM_SZ];

	memset(&b5_lv, 0, sizeof b5_lv);
	make_good(1, CARD);

	disk_clear();
	twice("no copy on the disk (a console's first start)", 0);

	disk_clear();
	mf_put(NE_BOOTCOPY, good, 0x2184);
	twice("a short copy (an interrupted write)", 0);

	disk_clear();
	mf_put(NE_BOOTCOPY, NULL, NE_BOOTPARAM_SZ + 16);
	twice("a copy that is too long", 0);

	disk_clear();
	mf_put(NE_BOOTCOPY, zeros, NE_BOOTPARAM_SZ);
	twice("Prism's own zeros, nothing copied yet", 0);

	disk_clear();
	mf_put(NE_BOOTCOPY, good, NE_BOOTPARAM_SZ);
	mf_put(PS2CAP_VMC_DIR CARD, "x", 1);
	twice("the module's copy, its card file there", 1);

	/* the live settings only warn: every one of them unread, then every one different from the block's */
	b5_lv.lang_ok = b5_lv.tz_ok = b5_lv.net_ok = 1;
	b5_lv.lang = (good[0] ^ 0x55) & 0x7F;
	b5_lv.tz = 12345;
	b5_lv.net_dev = 1;
	b5_lv.net_ip = 2;
	twice("the same, with language, time zone and network all different from the block's", 1);
	memset(&b5_lv, 0, sizeof b5_lv);

	disk_clear();
	mf_put(NE_BOOTCOPY, good, NE_BOOTPARAM_SZ);
	twice("the module's copy, its card file NOT there", 0);
	mf_put(PS2CAP_VMC_DIR CARD, "x", 1);
	ok("control: with the card file put back the same copy is ready (the card folder is what the answer hangs on)", ne_direct_ready() == 1);

	make_good(0, CARD);
	disk_clear();
	mf_put(NE_BOOTCOPY, good, NE_BOOTPARAM_SZ);
	mf_put(PS2CAP_VMC_DIR CARD, "x", 1);
	twice("a copy with no product in its block", 0);

	make_good(1, "a/b");
	disk_clear();
	mf_put(NE_BOOTCOPY, good, NE_BOOTPARAM_SZ);
	twice("a copy whose slot 1 is not a file name", 0);

	ok("control: the yes and the no both came up", n_cases == 9);
	printf("b5 ready twice: %d states, %d checks, %d FAILED\n", n_cases, checks, fails);
	return fails ? 1 : 0;
}
