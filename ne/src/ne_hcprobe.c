/* ne_hcprobe (usbhs step 1, 2026-12-17): ONE read-only snapshot of the PS3-side USB host controllers, to learn on a
 * console why external sticks attach at full speed under netemu (lr/re_notes/netemu_usb_speed_2026-12-17.md).
 *
 * Static facts it rests on (MEASURED in the stock ELF 57de2a04):
 *   - attach 0x19c7c maps all four controllers at EA 0x6000_0000 | (phys & 0x0FFFFFFF): UHC0 = OHCI 0x60000000 +
 *     EHCI 0x60200000, UHC1 = OHCI 0x60100000 + EHCI 0x60300000 (table 0x934898, hcall 0xAC + mapper 0x16790);
 *   - netemu's only EHCI driver is hard-wired to 0x60300000 (0x6bf70) and its only OHCI driver to 0x60000000;
 *   - registers are big-endian words (0x6bf7c: lwz, CAPLENGTH = the low byte).
 *
 * Rules this file keeps:
 *   - cfg hcprobe=1 only. Off (the default): ne_hcprobe_snap returns after one flag test and touches nothing.
 *   - READS ONLY, 32-bit aligned loads. Not one register is written.
 *   - Runs once, from our LDD's attach (usbd's USB thread, where netemu's own driver works the controllers). No
 *     lr_log there: the words go to a static block and ne_hcprobe_log prints them later from setup.
 *   - Order: EHCI1 and OHCI0 (netemu reads both all the time) before EHCI0 (mapped by netemu, never read by it).
 *   - The table at 0x934898 is NOT read: the 0x900000 page reads 0 from module code (re note ne3 C2, still open).
 */
#include "ne.h"
#include "lr.h"
#include "ne_hcprobe.h"
#include "ne_dev9.h"

#define EA_OHCI0	0x60000000UL
#define EA_EHCI0	0x60200000UL
#define EA_EHCI1	0x60300000UL

/* EHCI: capability words 0 (CAPLENGTH | HCIVERSION << 16) and 4 (HCSPARAMS); operational registers */
#define E_CMD		0x00
#define E_STS		0x04
#define E_INTR		0x08
#define E_CFG		0x40
#define E_PORT(n)	(0x44 + 4 * (n))
/* OHCI: HcRevision, HcControl, HcRhDescriptorA, HcRhPortStatus[n] */
#define O_REV		0x00
#define O_CTRL		0x04
#define O_RHDA		0x48
#define O_PORT(n)	(0x54 + 4 * (n))

#define MAXP		4

u32 ne_hcprobe_on;

typedef struct
{
	volatile u32 done;
	u32 dev;
	u64 tb;
	struct
	{
		u32 cap0, hcs, cmd, sts, intr, cfg, nports, port[MAXP];
	} e[2];			/* [0] = EHCI1, [1] = EHCI0 */
	struct
	{
		u32 rev, ctrl, rhda, nports, port[MAXP];
	} o;			/* OHCI0 */
} hcp_snap;
/* the module's .bss is full: the block lives in XBUF (boot-cleared to 0, so done starts 0) */
typedef char hcp_fits[(sizeof(hcp_snap) <= NE_HCP_END - NE_HCP_BASE) ? 1 : -1];
#define snap	(*(hcp_snap *)NE_HCP_BASE)

static u32 rd(u64 base, u32 off)
{
	u32 v = *(volatile u32 *)(base + off);

	__asm__ volatile("eieio" : : : "memory");
	return v;
}

static void ehci(u64 cap, int k)
{
	u32 w0 = rd(cap, 0), hcs = rd(cap, 4), n, i;
	u64 op = cap + (w0 & 0xff);

	snap.e[k].cap0 = w0;
	snap.e[k].hcs = hcs;
	if ((w0 & 0xff) < 0x10 || (w0 & 0xff) > 0x40)	/* CAPLENGTH out of any real range: read nothing more */
		return;
	snap.e[k].cmd = rd(op, E_CMD);
	snap.e[k].sts = rd(op, E_STS);
	snap.e[k].intr = rd(op, E_INTR);
	snap.e[k].cfg = rd(op, E_CFG);
	n = hcs & 0xf;
	if (n > MAXP)
		n = MAXP;
	snap.e[k].nports = n;
	for (i = 0; i < n; i++)
		snap.e[k].port[i] = rd(op, E_PORT(i));
}

void ne_hcprobe_snap(int dev)
{
	u32 n, i;

	if (!ne_hcprobe_on || snap.done)
		return;
	snap.done = 1;
	snap.dev = (u32)dev;
	snap.tb = lr_tb();
	ehci(EA_EHCI1, 0);
	snap.o.rev = rd(EA_OHCI0, O_REV);
	snap.o.ctrl = rd(EA_OHCI0, O_CTRL);
	snap.o.rhda = rd(EA_OHCI0, O_RHDA);
	n = snap.o.rhda & 0xff;
	if (n > MAXP)
		n = MAXP;
	snap.o.nports = n;
	for (i = 0; i < n; i++)
		snap.o.port[i] = rd(EA_OHCI0, O_PORT(i));
	ehci(EA_EHCI0, 1);
	__asm__ volatile("sync" : : : "memory");
	snap.done = 2;
}

/* EHCI PORTSC: CCS 0, PE 2, line status 10-11, PP 12, PO (companion owns it) 13 */
static void eports(int k)
{
	u32 i, p;

	for (i = 0; i < snap.e[k].nports; i++)
	{
		p = snap.e[k].port[i];
		lr_log("hcprobe: %s port %u %08x ccs %u pe %u ls %u pp %u owner %s\n", k ? "EHCI0" : "EHCI1", i, p, p & 1,
			(p >> 2) & 1, (p >> 10) & 3, (p >> 12) & 1, (p >> 13) & 1 ? "companion" : "ehci");
	}
}

void ne_hcprobe_log(void)
{
	u32 i, k;

	if (!ne_hcprobe_on)
		return;
	if (snap.done != 2)
	{
		lr_log("hcprobe: no snapshot (%u): no storage device reached our attach\n", snap.done);
		return;
	}
	lr_log("hcprobe: snapshot at device %x, tb %lx (read-only, once)\n", snap.dev, (unsigned long)snap.tb);
	for (k = 0; k < 2; k++)
	{
		lr_log("hcprobe: %s cap %08x hcs %08x cmd %08x sts %08x intr %08x cfg %08x run %u halted %u\n",
			k ? "EHCI0" : "EHCI1", snap.e[k].cap0, snap.e[k].hcs, snap.e[k].cmd, snap.e[k].sts, snap.e[k].intr,
			snap.e[k].cfg, snap.e[k].cmd & 1, (snap.e[k].sts >> 12) & 1);
		eports(k);
	}
	lr_log("hcprobe: OHCI0 rev %08x ctrl %08x rhda %08x (state %u)\n", snap.o.rev, snap.o.ctrl, snap.o.rhda,
		(snap.o.ctrl >> 6) & 3);
	/* OHCI RhPortStatus: CCS 0, PES 1, LSDA 9 */
	for (i = 0; i < snap.o.nports; i++)
		lr_log("hcprobe: OHCI0 port %u %08x ccs %u pes %u lsda %u\n", i, snap.o.port[i], snap.o.port[i] & 1,
			(snap.o.port[i] >> 1) & 1, (snap.o.port[i] >> 9) & 1);
}
