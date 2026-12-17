/* 12-12: put a card the app made or renamed on the XMB's list.
 *
 * The XMB lists memory cards from its media database, not from the folder, so a card the app writes is only a file
 * there. USRDIR/vmcreg.sprx (lr/vshplug/src/vmcreg.c) is a small VSH module that webMAN loads on demand. Once the
 * XMB is in front, it makes the database entry the way the XMB's own card creation does (E01 test PASSED 12-12 23:24,
 * build 0f08c049; this package carries the gated a26ed22e, which reads its request only once the XMB is in front).
 *
 * Here: one line per card file goes into the request file, and the module is loaded once per app session. Before the
 * load, any copy left loaded from an earlier session is unloaded by name (PS3MAPI). The module stays loaded after it
 * finishes, and unloading itself was rejected (lr/vshplug/drafts/vmcreg_next_plan.md).
 * A rename registers the new name only. The old name's entry stays until removing it is worked out (same file).
 * Nothing here is shown to the player: a card that does not appear on the XMB is still a good card in the app. */
#include <stdio.h>
#include <string.h>
#include <ppu-lv2.h>
#include "vmc.h"
#include "check.h"
#include "webman.h"

#define VMCREG_REQ	"/dev_hdd0/tmp/prism_vmcreg.txt"
#define VMCREG_PRX	"/dev_hdd0/game/PRSM00001/USRDIR/vmcreg.sprx"
#define PS3MAPI		0x7777
#define PS3MAPI_UNLOAD_VSH_PLUGIN	0x0046	/* by module name (Cobra ps3mapi_unload_vsh_plugin) */

static int loaded;	/* once per app session: a second copy must not run beside a waiting one */

static s64 vmcxmb_sc8(u64 a, u64 b, u64 c)
{
	lv2syscall3(8, a, b, c);
	return_to_user_prog(s64);
}

/* file: the card's file name with its ending ("My card.VM2"). 1 = not 4.93, 0 = asked; the XMB shows it when it is next in front */
int vmc_xmb_note(const char *file)
{
	static const char name[] = "vmcreg";
	char url[200], resp[256];
	FILE *f;

	if (chk.fw_num != FW_VSH_MODULES)
		return 1;	/* 12-17: not asked, nothing written or loaded */
	if (!file || !*file || strchr(file, '/') || strchr(file, '\n') || strchr(file, '\r'))
		return -1;
	f = fopen(VMCREG_REQ, "ab");
	if (!f)
		return -2;
	if (fprintf(f, "%s\n", file) < 0)
	{
		fclose(f);
		return -2;
	}
	if (fclose(f) != 0)
		return -2;
	if (loaded)
		return 0;
	/* a copy from an earlier session: still waiting (it has read nothing) or finished. No copy is not an error. */
	vmcxmb_sc8(PS3MAPI, PS3MAPI_UNLOAD_VSH_PLUGIN, (u64)(unsigned long)name);
	snprintf(url, sizeof url, "/loadprx.ps3?prx=%s", VMCREG_PRX);
	if (wm_get(url, resp, sizeof resp) != 200)
		return -3;	/* the request stays; the next load reads it */
	loaded = 1;
	return 0;
}
