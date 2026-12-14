/* lr_hubfix.h: two hub devices on the PS2 side (12-09, a session; design by a session from the emulators' code:
 * lr/re_notes/hwemu_usb_passthrough_2026-12-08.md sections 11 and 11.7-11.11; lr/opl/DESIGN.md "Two USB pads at once").
 *
 * WHY. Both PS2 emulators (A01 ps2_emu, E01 ps2_gxemu: the same model) show a passed-through USB hub to the PS2 side as
 * an EMULATED hub whose child attach is a fixed 7-step script (and a detach a 10..12 script). The scripts' state is ONE
 * set of fields in the classifier struct R for ALL hubs: step u8 R+0x3603, busy u32 R+0x35F4 (the child's rec id, 0 =
 * free). So with two hub devices (two Guitar Hero dongles = hub + guitar each, or two hubs with a pad behind each) at
 * most one child reaches state 3:
 *   - a root hub attaching after a finished script finds the step still at 7 (an attach) or 13 (a detach: 12 stores
 *     busy 0 and steps on, 11.11), where every hub control transfer is swallowed: its enumeration hangs;
 *   - a script's step 4 (the hub's status-change INT-IN) completes on WHICHEVER hub's INT ED the pass visits first.
 * WHAT (data only; this runs on the disc-command thread, the pass on USB_Task, no lock: every store re-checks first):
 *   (a) step 7 or 13 -> 0 when the script is done: busy 0, no rec in state 2, and every live hub (state 3, its INT ED
 *       already sighted) has its INT armed, i.e. its guest finished the port handling and has no hub control transfer
 *       in flight (ps2sdk hub.c is serial: a control transfer OR the INT). Never at another step (10..12 = detach);
 *   (c) at that moment every hub rec's change bitmap (u8 rec+0x2C; only its first byte is ever stored) -> 0, so a
 *       step-4 completion that the wrong hub takes carries no port change (ps2sdk hub.c re-arms its INT on 0 bits);
 *   (d) step 5 held >= HF_HOLD by a child still in state 2 WHILE its parent hub's INT is still armed -> 4, so step 4 is
 *       retried. ps2sdk's hub driver re-arms its INT only after the port handling, so the hub that legitimately took
 *       step 4 has no INT TD during steps 5-6; an armed INT on the parent means another hub took it.
 *   (e) 11.12: rec index = the PS3 device id, which the PS3 reuses, and nothing clears a rec's +0x18 (the hub's INT ED
 *       pointer) per device: a hub on a reused id inherits a STALE pointer, its first sighting never runs, and (a)
 *       would wait on a dead ED. So a FREE rec (state 0 and id 0, as the free paths leave it, and a parent: the
 *       internal hub's own rec is also id 0 / state 0, with parent 0) gets +0x18 = 0, while no script runs (busy 0)
 *       and only once that stale ED is DEAD (11.13: the frame walk picks the rec from the guest's ED, so a freed rec
 *       whose hub the guest's usbd has not flushed yet is still visited; cleared then, that visit would be a first
 *       sighting on a dead hub, with its busy/countdown stores). Dead = not a hub status ED, skipped, halted or empty.
 *       ps2sdk's flushPort closes the hub's endpoints on the disconnect, so this turns true once the guest catches up.
 *       And an ED whose first word is not a hub status ED (IN, general format, endpoint != 0, max packet 1..8; usbd
 *       hcd.c builds it so) counts as no ED at all: (a) is not held by it, (d) does not follow it.
 * This is the ONLY code in the helper that stores into the emulator's own state.
 *
 * The includer defines: HF_RD8 / HF_RD32 / HF_RD64 (big-endian reads), HF_WR8 (a byte store), HF_NOW() (a free-running
 * tick count), HF_HOLD (the hold in those ticks), HF_ED_OK(ea) (the ED pointer lies in the model's IOP RAM window),
 * HF_LE32(w) (an IOP-order word as HF_RD32 read it, to host order), HF_WR64 (an aligned u64 store), HF_LOG1(fmt, v)
 * (a log line, or nothing). Host test: lr/opl/hubfix (bash run.sh). */

#define HF_STEP		0x3603
#define HF_BUSY		0x35F4
#define HF_REC0		0x90
#define HF_RECSZ	0x50
#define HF_IDMAX	30		/* rec(0)..rec(30): both models' walks stop at R+0xA40 */
#define HF_REC(R, i)	((R) + HF_REC0 + (u64)(i) * HF_RECSZ)

static u32 hf_busy5;		/* the child seen holding step 5 (0 = none) */
static u64 hf_t5;		/* since when (HF_NOW) */

/* 1: hub rec `id`'s INT ED (host EA at rec+0x18, its words little-endian) has a TD queued, not halted, not skipped.
 * 0: that ED, not armed. -1: the words there are not a hub status ED (a stale pointer, (e)).
 * -2: no usable pointer (none, misaligned, or outside the IOP RAM window). A stale pointer still lies in the window (the
 * model made it), so -2 means a constant here is wrong: (a) is held by it, fail closed */
static int hf_armed(u64 R, u32 id)
{
	u64 ed = HF_RD64(HF_REC(R, id) + 0x18);
	u32 w0, mps, head, tail;

	if (!ed || (ed & 0xF) || !HF_ED_OK(ed))
		return -2;
	w0 = HF_LE32(HF_RD32(ed));
	mps = (w0 >> 16) & 0x7FF;
	if ((w0 & 0x9800) != 0x1000 || !(w0 & 0x780) || !mps || mps > 8)
		return -1;
	tail = HF_LE32(HF_RD32(ed + 4));
	head = HF_LE32(HF_RD32(ed + 8));
	return !(w0 & 0x4000) && !(head & 1) && (head & ~0xFu) != (tail & ~0xFu);
}

/* (e): free recs drop a stale INT ED pointer once that ED is dead (re-checked right before the store) */
static void hf_free_eds(u64 R)
{
	u32 i;
	u64 r;
	int k;

	for (i = 1; i <= HF_IDMAX; i++)
	{
		r = HF_REC(R, i);
		if (HF_RD8(r + 0x29) || !HF_RD32(r + 0x20))
			continue;
		k = hf_armed(R, i);	/* -2 also for no pointer at all */
		if (k == 1 || k == -2)
			continue;	/* still armed: the guest has not flushed that hub yet; or no usable pointer: fail closed */
		if (!HF_RD8(r + 0x29) && !HF_RD32(r) && !HF_RD32(R + HF_BUSY))
		{
			HF_WR64(r + 0x18, 0);
			HF_LOG1("hf e %u\n", i);
		}
	}
}

static void hubfix(u64 R)
{
	u32 i, b, p;
	u64 r;
	int k;
	u8 st;

	if (!HF_RD32(R + HF_BUSY))
		hf_free_eds(R);
	st = HF_RD8(R + HF_STEP);
	if (st == 7 || st == 13)
	{
		hf_busy5 = 0;
		if (HF_RD32(R + HF_BUSY))
			return;
		for (i = 1; i <= HF_IDMAX; i++)
		{
			r = HF_REC(R, i);
			if (HF_RD8(r + 0x29) == 2)
				return;
			/* a live hub whose INT was sighted must be armed; one never sighted is the hub being rescued, and a
			 * pointer to something that is not a hub status ED is stale (e) */
			if (HF_RD8(r + 0x28) == 1 && HF_RD8(r + 0x29) == 3 && HF_RD64(r + 0x18) && (k = hf_armed(R, i)) != 1 &&
			    k != -1)
				return;
		}
		for (i = 1; i <= HF_IDMAX; i++)
			if (HF_RD8(HF_REC(R, i) + 0x28) == 1 && HF_RD8(HF_REC(R, i) + 0x2C))
				HF_WR8(HF_REC(R, i) + 0x2C, 0);
		if (HF_RD8(R + HF_STEP) == st && !HF_RD32(R + HF_BUSY))
		{
			HF_WR8(R + HF_STEP, 0);
			HF_LOG1("hf a %u\n", st);
		}
		return;
	}
	if (st != 5)
	{
		hf_busy5 = 0;
		return;
	}
	b = HF_RD32(R + HF_BUSY);
	if (!b || b > HF_IDMAX || HF_RD8(HF_REC(R, b) + 0x29) != 2)
	{
		hf_busy5 = 0;
		return;
	}
	if (hf_busy5 != b)
	{
		hf_busy5 = b;
		hf_t5 = HF_NOW();
		return;
	}
	if (HF_NOW() - hf_t5 < HF_HOLD)
		return;
	p = HF_RD32(HF_REC(R, b) + 0x20);
	if (!p || p > HF_IDMAX)
		return;
	if (hf_armed(R, p) != 1)
		return;		/* no TD queued, or halted: the parent took step 4 itself and its guest is still busy */
	if (HF_RD8(R + HF_STEP) == 5 && HF_RD32(R + HF_BUSY) == b)
	{
		HF_WR8(R + HF_STEP, 4);
		hf_t5 = HF_NOW();
		HF_LOG1("hf d %u\n", b);
	}
}
