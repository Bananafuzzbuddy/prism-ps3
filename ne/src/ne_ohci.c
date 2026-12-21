/* NE's PS2-side OHCI: see ne_ohci.h. Function for function a port of PCSX2's usb-ohci.cpp (b0e6ed64, GPL-2.0+),
 * with these differences, each on purpose:
 *   - devices are synchronous ne_usbdev's: no USBPacket, no async TD; a device's NAK leaves the TD for the next frame;
 *   - control transfers: the SETUP / data / status packets of endpoint 0 run a small state machine per port (QEMU's
 *     core.cpp do_token_setup / in / out): an IN request calls the device at SETUP, an OUT request (SET_ADDRESS
 *     included) at its status stage, as QEMU does, so the new address takes effect after the status packet;
 *   - TD_T1 is bit 25 as in QEMU and the OHCI spec (PCSX2's USBinternal.h has it at bit 24, the same as T0);
 *   - ohci_copy_td copies n bytes before the page break and the rest from BE's page (PCSX2 copies len, then again);
 *   - time comes from the caller (ne_ohci_frames(now_us)), 1 frame = 1000 us; no SOF timer, no FmRemaining clock;
 *   - an empty done queue at done_count 0 is skipped instead of abort().
 * Guest words are little-endian and are converted with shifts, so the file is right on the big-endian PPU and on the
 * little-endian PC. */
#include "ne_ohci.h"

#ifdef NE_HOST
#include <string.h>
#else
#include "ne_libc.h"
#endif

/* descriptor fields (PCSX2 USBinternal.h) */
#define ED_FA(f)	((f) & 0x7fu)
#define ED_EN(f)	(((f) >> 7) & 0xfu)
#define ED_D(f)		(((f) >> 11) & 3u)
#define ED_K		(1u << 14)
#define ED_F		(1u << 15)
#define ED_MPS(f)	(((f) >> 16) & 0x7ffu)
#define ED_H		1u
#define ED_C		2u
#define DPTR		0xfffffff0u

#define TD_R		(1u << 18)
#define TD_DP(f)	(((f) >> 19) & 3u)
#define TD_DI(f)	((int)(((f) >> 21) & 7u))
#define TD_T0		(1u << 24)
#define TD_T1		(1u << 25)
#define TD_CC(f)	((f) >> 28)
#define TD_SF(f)	((f) & 0xffffu)
#define TD_FC(f)	((int)(((f) >> 24) & 7u))
#define PSW_CC(v)	(((v) >> 12) & 0xfu)

#define DIR_SETUP	0
#define DIR_OUT		1
#define DIR_IN		2

#define CC_NOERROR	0x0
#define CC_STALL	0x4
#define CC_NORESP	0x5
#define CC_BADPID	0x7
#define CC_OVERRUN	0x8
#define CC_UNDERRUN	0x9

#define CTL_PLE		(1u << 2)
#define CTL_CLE		(1u << 4)
#define CTL_BLE		(1u << 5)
#define CTL_HCFS	(3u << 6)
#define CTL_IR		(1u << 8)
#define USB_RESET	0x00u
#define USB_OPER	0x80u
#define USB_SUSPEND	0xc0u

#define ST_HCR		(1u << 0)
#define ST_CLF		(1u << 1)
#define ST_BLF		(1u << 2)
#define ST_SOC		(3u << 6)

#define INTR_WD		(1u << 1)
#define INTR_SF		(1u << 2)
#define INTR_RD		(1u << 3)
#define INTR_UE		(1u << 4)
#define INTR_RHSC	(1u << 6)
#define INTR_MIE	(1u << 31)

#define RHA_NPS		(1u << 9)
#define RHS_LPS		(1u << 0)
#define RHS_DRWE	(1u << 15)
#define RHS_LPSC	(1u << 16)
#define RHS_OCIC	(1u << 17)
#define RHS_CRWE	(1u << 31)

#define P_CCS		(1u << 0)
#define P_PES		(1u << 1)
#define P_PSS		(1u << 2)
#define P_PRS		(1u << 4)
#define P_PPS		(1u << 8)
#define P_LSDA		(1u << 9)
#define P_CSC		(1u << 16)
#define P_PESC		(1u << 17)
#define P_PSSC		(1u << 18)
#define P_OCIC		(1u << 19)
#define P_PRSC		(1u << 20)
#define P_WTC		(P_CSC | P_PESC | P_PSSC | P_OCIC | P_PRSC)

#define LIST_PER	0
#define LIST_CTL	1
#define LIST_BULK	2

typedef struct { uint32_t flags, tail, head, next; } ed_t;
typedef struct { uint32_t flags, cbp, next, be; } td_t;
typedef struct { uint32_t flags, bp, next, be; uint16_t offset[8]; } iso_t;

/* ------------------------------------------------------------------ interrupts */

static void intr_update(ne_ohci *o)
{
	if ((o->intr & INTR_MIE) && (o->intr_status & o->intr))
	{
		o->st.irqs++;
		o->h->irq(o->h->ctx);
	}
}

static void set_interrupt(ne_ohci *o, uint32_t intr)
{
	o->intr_status |= intr;
	intr_update(o);
}

static void die(ne_ohci *o)
{
	o->st.dies++;
	o->dead = 1;
	set_interrupt(o, INTR_UE);
}

/* ------------------------------------------------------------------ guest memory (little-endian) */

static int mem_ok(uint32_t a, uint32_t n)
{
	return a < NE_OHCI_RAM && n <= NE_OHCI_RAM - a;
}

static int get(ne_ohci *o, uint32_t a, void *d, uint32_t n)
{
	if (!mem_ok(a, n))
		return 0;
	o->h->rd(o->h->ctx, a, d, n);
	return 1;
}

static int put(ne_ohci *o, uint32_t a, const void *s, uint32_t n)
{
	if (!mem_ok(a, n))
		return 0;
	o->h->wr(o->h->ctx, a, s, n);
	return 1;
}

static uint32_t le32(const uint8_t *b)
{
	return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24;
}

static void st32(uint8_t *b, uint32_t v)
{
	b[0] = (uint8_t)v;
	b[1] = (uint8_t)(v >> 8);
	b[2] = (uint8_t)(v >> 16);
	b[3] = (uint8_t)(v >> 24);
}

static int get_dwords(ne_ohci *o, uint32_t a, uint32_t *w, int n)
{
	uint8_t b[16];
	int i;

	if (!get(o, a, b, (uint32_t)n * 4))
		return 0;
	for (i = 0; i < n; i++)
		w[i] = le32(b + 4 * i);
	return 1;
}

static int put_dwords(ne_ohci *o, uint32_t a, const uint32_t *w, int n)
{
	uint8_t b[16];
	int i;

	for (i = 0; i < n; i++)
		st32(b + 4 * i, w[i]);
	return put(o, a, b, (uint32_t)n * 4);
}

static int read_ed(ne_ohci *o, uint32_t a, ed_t *ed)
{
	return get_dwords(o, a, &ed->flags, 4);
}

static int put_ed_head(ne_ohci *o, uint32_t a, const ed_t *ed)	/* the HC writes back only HeadP */
{
	return put_dwords(o, a + 8, &ed->head, 1);
}

static int read_td(ne_ohci *o, uint32_t a, td_t *td)
{
	return get_dwords(o, a, &td->flags, 4);
}

static int put_td(ne_ohci *o, uint32_t a, const td_t *td)
{
	return put_dwords(o, a, &td->flags, 4);
}

static int read_iso(ne_ohci *o, uint32_t a, iso_t *td)
{
	uint8_t b[16];
	int i;

	if (!get_dwords(o, a, &td->flags, 4) || !get(o, a + 16, b, 16))
		return 0;
	for (i = 0; i < 8; i++)
		td->offset[i] = (uint16_t)(b[2 * i] | b[2 * i + 1] << 8);
	return 1;
}

static int put_iso(ne_ohci *o, uint32_t a, const iso_t *td)
{
	uint8_t b[16];
	int i;

	for (i = 0; i < 8; i++)
	{
		b[2 * i] = (uint8_t)td->offset[i];
		b[2 * i + 1] = (uint8_t)(td->offset[i] >> 8);
	}
	return put_dwords(o, a, &td->flags, 4) && put(o, a + 16, b, 16);
}

/* a transfer's data: n bytes from start to the end of its page, the rest from the start of end_addr's page.
 * write = 1: buf -> guest. -> 0 ok, 1 out of range */
static int copy_pages(ne_ohci *o, uint32_t start, uint32_t end_addr, uint8_t *buf, uint32_t len, int write)
{
	uint32_t n = 0x1000 - (start & 0xfff);

	if (!len)
		return 0;		/* a zero-length TD (cbp = 0): nothing to move, and no IOP address to touch */
	if (n > len)
		n = len;
	if (!(write ? put(o, start, buf, n) : get(o, start, buf, n)))
		return 1;
	if (n == len)
		return 0;
	start = end_addr & ~0xfffu;
	return !(write ? put(o, start, buf + n, len - n) : get(o, start, buf + n, len - n));
}

/* ------------------------------------------------------------------ devices */

static ne_usbdev *find_dev(ne_ohci *o, uint32_t addr)	/* PCSX2 ohci_find_device: enabled ports only; ne38: + hubs */
{
	int i;

	for (i = 0; i < NE_OHCI_PORTS; i++)
		if ((o->port_ctrl[i] & P_PES) && o->port[i])
		{
			ne_usbdev *d = o->port[i], *c;

			if (d->addr == addr)
				return d;
			if (d->child && (c = d->child(d, (uint8_t)addr)) != 0)
				return c;
		}
	return 0;
}

/* ne38: the device's control state (one slot per device seen; the set of devices is fixed, so slots never run out;
 * if they did, slot 0 is shared: a SETUP restarts it anyway) */
static ne_ohci_ctl *ctl_of(ne_ohci *o, ne_usbdev *d)
{
	int k;

	for (k = 0; k < NE_OHCI_CTLS; k++)
		if (o->ctl_dev[k] == d)
			return &o->pctl[k];
	for (k = 0; k < NE_OHCI_CTLS; k++)
		if (!o->ctl_dev[k])
		{
			o->ctl_dev[k] = d;
			return &o->pctl[k];
		}
	return &o->pctl[0];
}

static void ctl_reset(ne_ohci_ctl *c)
{
	c->stage = 0;
	c->stall = 0;
	c->len = c->pos = 0;
}

/* endpoint 0, one packet (QEMU core.cpp do_token_setup / in / out). -> bytes, NE_USB_STALL or NE_USB_NAK */
static int ctl_packet(ne_ohci *o, ne_usbdev *d, int dir, uint8_t *buf, int len)
{
	ne_ohci_ctl *c = ctl_of(o, d);
	int in_req = c->setup[0] & 0x80, r, n;

	if (dir == DIR_SETUP)
	{
		unsigned wlen;

		if (len != 8)
			return NE_USB_STALL;
		memcpy(c->setup, buf, 8);
		in_req = c->setup[0] & 0x80;
		wlen = c->setup[6] | c->setup[7] << 8;
		c->len = (uint16_t)(wlen > NE_OHCI_CTL ? NE_OHCI_CTL : wlen);
		c->pos = 0;
		c->stall = 0;
		if (in_req)
		{
			r = d->control(d, c->setup, c->buf, c->len);
			if (r < 0)
			{
				ctl_reset(c);
				return NE_USB_STALL;
			}
			if (r < c->len)
				c->len = (uint16_t)r;
			c->stage = c->len ? 1 : 3;
		}
		else
			c->stage = c->len ? 2 : 3;
		return 8;
	}
	if (dir == DIR_IN)
	{
		if (c->stage == 1 && in_req)
		{
			n = c->len - c->pos;
			if (n > len)
				n = len;
			memcpy(buf, c->buf + c->pos, (unsigned)n);
			c->pos = (uint16_t)(c->pos + n);
			if (c->pos >= c->len || n < len)
				c->stage = 3;
			return n;
		}
		if (c->stage == 3 && !in_req)	/* status of an OUT request: the device acts now (SET_ADDRESS after status) */
		{
			r = d->control(d, c->setup, c->buf, c->len);
			ctl_reset(c);
			return r < 0 ? NE_USB_STALL : 0;
		}
		return NE_USB_STALL;
	}
	/* DIR_OUT */
	if (c->stage == 2)
	{
		n = c->len - c->pos;
		if (n > len)
			n = len;
		memcpy(c->buf + c->pos, buf, (unsigned)n);
		c->pos = (uint16_t)(c->pos + n);
		if (c->pos >= c->len)
			c->stage = 3;
		return len;
	}
	if ((c->stage == 3 || c->stage == 1) && in_req && len == 0)	/* status of an IN request (or an early one) */
	{
		ctl_reset(c);
		return 0;
	}
	return NE_USB_STALL;
}

/* one packet to the device behind ED's FA: -> bytes, NE_USB_*, or -100 = no such device */
static int packet(ne_ohci *o, const ed_t *ed, int dir, uint8_t *buf, int len, int iso)
{
	ne_usbdev *d = find_dev(o, ED_FA(ed->flags));

	if (!d)
	{
		o->st.nodev++;
		return -100;
	}
	if (!iso && ED_EN(ed->flags) == 0)
		return ctl_packet(o, d, dir, buf, len);
	return d->data(d, (int)ED_EN(ed->flags) | (dir == DIR_IN ? 0x80 : 0), buf, len, iso);
}

/* ------------------------------------------------------------------ TD service */

#define USUB(a, b)	((int16_t)((uint16_t)(a) - (uint16_t)(b)))

static void retire(ne_ohci *o, uint32_t addr, uint32_t *next, uint32_t flags)
{
	int i = TD_DI(flags);

	*next = o->done;
	o->done = addr;
	if (i < o->done_count)
		o->done_count = i;
}

/* -> nonzero to stop servicing this ED (PCSX2 ohci_service_iso_td) */
static int service_iso_td(ne_ohci *o, ed_t *ed)
{
	uint32_t len, start_addr, end_addr, next_offset, start_offset;
	const uint32_t addr = ed->head & DPTR;
	int16_t rel;
	int fc, dir, ret;
	iso_t td;

	if (!read_iso(o, addr, &td))
	{
		die(o);
		return 1;
	}
	fc = TD_FC(td.flags);
	rel = USUB(o->fm_number, TD_SF(td.flags));
	if (rel < 0)
		return 1;
	if (rel > fc)
	{
		/* expired: retire with DATAOVERRUN and go on with the next TD of this ED */
		if (TD_CC(td.flags) == CC_OVERRUN)
			return 1;
		td.flags = (td.flags & 0x0fffffffu) | ((uint32_t)CC_OVERRUN << 28);
		ed->head = (ed->head & ~DPTR) | (td.next & DPTR);
		retire(o, addr, &td.next, td.flags);
		if (!put_iso(o, addr, &td))
		{
			die(o);
			return 1;
		}
		return 0;
	}
	dir = (int)ED_D(ed->flags);
	if (dir != DIR_IN && dir != DIR_OUT)
		return 1;			/* setup is not an iso direction; PCSX2 accepts it, no PS2 driver sends it */
	if (!td.bp || !td.be)
		return 1;
	start_offset = td.offset[rel];
	next_offset = rel < fc ? td.offset[rel + 1] : td.be;
	if (!(PSW_CC(start_offset) & 0xe) || (rel < fc && !(PSW_CC(next_offset) & 0xe)))
		return 1;
	if (rel < fc && start_offset > next_offset)
		return 1;
	start_addr = ((start_offset & 0x1000) ? td.be : td.bp) & ~0xfffu;
	start_addr |= start_offset & 0xfff;
	if (rel < fc)
	{
		uint32_t end_offset = next_offset - 1;

		end_addr = (((end_offset & 0x1000) ? td.be : td.bp) & ~0xfffu) | (end_offset & 0xfff);
	}
	else
		end_addr = next_offset;
	if (start_addr > end_addr)
		return 1;
	if ((start_addr & ~0xfffu) != (end_addr & ~0xfffu))
		len = (end_addr & 0xfff) + 0x1001 - (start_addr & 0xfff);
	else
		len = end_addr - start_addr + 1;
	if (len > NE_OHCI_BUF)
		len = NE_OHCI_BUF;
	if (len && dir == DIR_OUT && copy_pages(o, start_addr, end_addr, o->pkt, len, 0))
	{
		die(o);
		return 1;
	}
	o->st.iso_td++;
	ret = packet(o, ed, dir, o->pkt, (int)len, 1);
	if (ret == -100)
		return 1;			/* PCSX2: no device -> leave the TD */
	if (dir == DIR_IN && ret >= 0 && ret <= (int)len)
	{
		if (copy_pages(o, start_addr, end_addr, o->pkt, (uint32_t)ret, 1))
		{
			die(o);
			return 1;
		}
		td.offset[rel] = (uint16_t)((CC_NOERROR << 12) | ((uint32_t)ret & 0xfff));
		o->st.iso_in_bytes += (uint32_t)ret;
	}
	else if (dir == DIR_OUT && ret == (int)len)
	{
		td.offset[rel] = (uint16_t)(CC_NOERROR << 12);
		o->st.iso_out_bytes += len;
	}
	else if (ret > (int)len)
		td.offset[rel] = (uint16_t)((CC_OVERRUN << 12) | (len & 0xfff));
	else if (ret >= 0)
		td.offset[rel] = (uint16_t)((td.offset[rel] & 0x0fff) | (CC_UNDERRUN << 12));
	else
	{
		td.offset[rel] = (uint16_t)(CC_STALL << 12);	/* NAK and STALL alike (PCSX2) */
		if (ret == NE_USB_STALL)
			o->st.stalls++;
		else
			o->st.naks++;
	}
	if (rel == fc)
	{
		/* last packet: retire the TD */
		td.flags &= 0x0fffffffu;
		ed->head = (ed->head & ~DPTR) | (td.next & DPTR);
		retire(o, addr, &td.next, td.flags);
	}
	if (!put_iso(o, addr, &td))
		die(o);
	return 1;
}

/* -> nonzero to stop servicing this ED (PCSX2 ohci_service_td) */
static int service_td(ne_ohci *o, ed_t *ed, int list)
{
	uint32_t len = 0, pktlen = 0;
	const uint32_t addr = ed->head & DPTR;
	int dir, ret, flag_r;
	td_t td;

	if (!read_td(o, addr, &td))
	{
		die(o);
		return 1;
	}
	dir = (int)ED_D(ed->flags);
	if (dir != DIR_IN && dir != DIR_OUT)
		dir = (int)TD_DP(td.flags);
	if (dir == 3)
		return 1;
	if (td.cbp && td.be)
	{
		if ((td.cbp & ~0xfffu) != (td.be & ~0xfffu))
			len = (td.be & 0xfff) + 0x1001 - (td.cbp & 0xfff);
		else
		{
			if (td.cbp > td.be)
			{
				die(o);
				return 1;
			}
			len = td.be - td.cbp + 1;
		}
		if (len > NE_OHCI_BUF)
			len = NE_OHCI_BUF;
		pktlen = len;
		if (len && dir != DIR_IN)
		{
			/* the endpoint may not take it all at once */
			pktlen = ED_MPS(ed->flags);
			if (pktlen > len)
				pktlen = len;
			if (copy_pages(o, td.cbp, td.be, o->pkt, pktlen, 0))
			{
				die(o);
				return 1;
			}
		}
	}
	flag_r = (td.flags & TD_R) != 0;
	if (ED_EN(ed->flags) == 0)
		o->st.ctl_td++;
	else if (list == LIST_BULK)
		o->st.bulk_td++;
	else
		o->st.int_td++;
	ret = packet(o, ed, dir, o->pkt, (int)pktlen, 0);
	if (ret == -100)
		return 1;			/* PCSX2: no device -> the TD stays */
	if (ret >= 0)
	{
		if (dir == DIR_IN)
		{
			if (ret > (int)pktlen)
				ret = (int)pktlen + 1;	/* babble: reported below as overrun */
			else if (copy_pages(o, td.cbp, td.be, o->pkt, (uint32_t)ret, 1))
			{
				die(o);
				return 1;
			}
		}
		else
			ret = (int)pktlen;
	}
	if (ret == (int)pktlen || (dir == DIR_IN && ret >= 0 && ret <= (int)pktlen && flag_r))
	{
		/* succeeded */
		if (ret == (int)len)
			td.cbp = 0;
		else if ((td.cbp & 0xfff) + (uint32_t)ret > 0xfff)
			td.cbp = (td.be & ~0xfffu) + ((td.cbp + (uint32_t)ret) & 0xfff);
		else
			td.cbp += (uint32_t)ret;
		td.flags |= TD_T1;
		td.flags ^= TD_T0;
		td.flags &= 0x0fffffffu;		/* CC = NOERROR */
		td.flags &= ~(3u << 26);		/* EC = 0 */
		if (dir != DIR_IN && ret != (int)len)
			goto no_retire;			/* partial OUT: the rest goes in the next loop */
		ed->head &= ~ED_C;
		if (td.flags & TD_T0)
			ed->head |= ED_C;
	}
	else
	{
		uint32_t cc;

		if (ret >= 0)
			cc = ret > (int)pktlen ? CC_OVERRUN : CC_UNDERRUN;
		else if (ret == NE_USB_NAK)
		{
			o->st.naks++;
			return 1;			/* NAK: the TD stays, try next frame */
		}
		else
		{
			cc = CC_STALL;
			o->st.stalls++;
		}
		td.flags = (td.flags & 0x0fffffffu) | (cc << 28);
		o->done_count = 0;			/* an error clears the interrupt counter (spec 6.4.4) */
		ed->head |= ED_H;
	}
	ed->head = (ed->head & ~DPTR) | (td.next & DPTR);
	retire(o, addr, &td.next, td.flags);
no_retire:
	if (!put_td(o, addr, &td))
	{
		die(o);
		return 1;
	}
	return TD_CC(td.flags) != CC_NOERROR;
}

/* -> nonzero if active TDs were found (PCSX2 ohci_service_ed_list) */
static int service_ed_list(ne_ohci *o, uint32_t head, int list)
{
	uint32_t cur, next_ed, links = 0;
	int active = 0;
	ed_t ed;

	for (cur = head; cur && links++ < 32 && !o->dead; cur = next_ed)
	{
		if (!read_ed(o, cur, &ed))
		{
			o->st.bad_ed++;
			die(o);
			return 0;
		}
		next_ed = ed.next & DPTR;
		if ((ed.head & ED_H) || (ed.flags & ED_K))
			continue;			/* halted or skipped: nothing runs, nothing retires */
		while ((ed.head & DPTR) != (ed.tail & DPTR) && !o->dead)
		{
			active = 1;
			if (!(ed.flags & ED_F))
			{
				if (service_td(o, &ed, list))
					break;
			}
			else if (service_iso_td(o, &ed))
				break;
		}
		if (!put_ed_head(o, cur, &ed))
		{
			die(o);
			return 0;
		}
	}
	return active;
}

static void process_lists(ne_ohci *o)
{
	if ((o->ctl & CTL_CLE) && (o->status & ST_CLF))
		if (!service_ed_list(o, o->ctrl_head, LIST_CTL))
		{
			o->ctrl_cur = 0;
			o->status &= ~ST_CLF;
		}
	if ((o->ctl & CTL_BLE) && (o->status & ST_BLF))
		if (!service_ed_list(o, o->bulk_head, LIST_BULK))
		{
			o->bulk_cur = 0;
			o->status &= ~ST_BLF;
		}
}

/* one frame (PCSX2 ohci_frame_boundary) */
static void frame(ne_ohci *o)
{
	uint8_t b[4];

	if (!mem_ok(o->hcca, 0x100))
	{
		die(o);
		return;
	}
	if (o->ctl & CTL_PLE)
	{
		uint32_t head;

		if (!get_dwords(o, o->hcca + 4 * (o->fm_number & 0x1f), &head, 1))
		{
			die(o);
			return;
		}
		service_ed_list(o, head & DPTR, LIST_PER);
	}
	o->old_ctl = o->ctl;
	process_lists(o);
	if (o->intr_status & INTR_UE)
		return;
	o->frt = o->fit;
	o->fm_number = (o->fm_number + 1) & 0xffff;
	b[0] = (uint8_t)o->fm_number;
	b[1] = (uint8_t)(o->fm_number >> 8);
	b[2] = b[3] = 0;
	put(o, o->hcca + 0x80, b, 4);			/* HccaFrameNumber + pad */
	if (o->done_count == 0 && !(o->intr_status & INTR_WD))
	{
		if (o->done)
		{
			uint32_t d = o->done;

			if (o->intr & o->intr_status)
				d |= 1;
			put_dwords(o, o->hcca + 0x84, &d, 1);
			o->done = 0;
			o->st.wdh++;
			o->done_count = 7;
			set_interrupt(o, INTR_WD);
		}
		else
			o->done_count = 7;
	}
	if (o->done_count != 7 && o->done_count != 0)
		o->done_count--;
	o->st.frames++;
	set_interrupt(o, INTR_SF);
}

/* ------------------------------------------------------------------ root hub and registers */

static void port_reset_dev(ne_ohci *o, int i)
{
	if (o->port[i])
		ctl_reset(ctl_of(o, o->port[i]));
	if (o->port[i] && o->port[i]->reset)
		o->port[i]->reset(o->port[i]);
}

static void roothub_reset(ne_ohci *o)
{
	int i;

	o->rhdesc_a = RHA_NPS | NE_OHCI_PORTS;
	o->rhdesc_b = 0;
	o->rhstatus = 0;
	for (i = 0; i < NE_OHCI_PORTS; i++)
	{
		o->port_ctrl[i] = 0;
		if (o->port[i])
		{
			/* QEMU usb_port_reset: detach + attach + device reset */
			port_reset_dev(o, i);
			o->port_ctrl[i] = P_CCS | P_CSC | (o->port[i]->low_speed ? P_LSDA : 0);
			set_interrupt(o, INTR_RHSC);
		}
	}
}

static void soft_reset(ne_ohci *o)
{
	o->ctl = (o->ctl & CTL_IR) | USB_SUSPEND;
	o->old_ctl = 0;
	o->status = 0;
	o->intr_status = 0;
	o->intr = INTR_MIE;
	o->hcca = 0;
	o->ctrl_head = o->ctrl_cur = 0;
	o->bulk_head = o->bulk_cur = 0;
	o->per_cur = 0;
	o->done = 0;
	o->done_count = 7;
	o->fsmps = 0x2778;
	o->fi = 0x2edf;
	o->fit = 0;
	o->frt = 0;
	o->fm_number = 0;
	o->pstart = 0;
	o->lst = 0x628;
	o->next_frame_us = 0;
	o->dead = 0;
}

void ne_ohci_init(ne_ohci *o, const ne_ohci_host *h)
{
	memset(o, 0, sizeof(*o));
	o->h = h;
	soft_reset(o);
	o->ctl = 0;
	roothub_reset(o);
}

int ne_ohci_owns(uint32_t addr)
{
	return addr >= NE_OHCI_BASE && addr < NE_OHCI_END;
}

/* -> 1 if the bit was newly set on a connected port (PCSX2 ohci_port_set_if_connected) */
static int port_set_if_connected(ne_ohci *o, int i, uint32_t val)
{
	if (!val)
		return 0;
	if (!(o->port_ctrl[i] & P_CCS))
	{
		o->port_ctrl[i] |= P_CSC;
		return 0;
	}
	if (o->port_ctrl[i] & val)
	{
		o->port_ctrl[i] |= val;
		return 0;
	}
	o->port_ctrl[i] |= val;
	return 1;
}

static void port_power(ne_ohci *o, int i, int p)
{
	if (p)
		o->port_ctrl[i] |= P_PPS;
	else
		o->port_ctrl[i] &= ~(P_PPS | P_CCS | P_PSS | P_PRS);
}

static void port_set_status(ne_ohci *o, int i, uint32_t val)
{
	uint32_t old = o->port_ctrl[i];

	if (val & P_WTC)
		o->port_ctrl[i] &= ~(val & P_WTC);
	if (val & P_CCS)
		o->port_ctrl[i] &= ~P_PES;
	port_set_if_connected(o, i, val & P_PES);
	port_set_if_connected(o, i, val & P_PSS);
	if (port_set_if_connected(o, i, val & P_PRS))
	{
		port_reset_dev(o, i);
		o->port_ctrl[i] &= ~P_PRS;
		o->port_ctrl[i] |= P_PES | P_PRSC;
	}
	if (val & P_LSDA)
		port_power(o, i, 0);
	if (val & P_PPS)
		port_power(o, i, 1);
	if (old != o->port_ctrl[i])
		set_interrupt(o, INTR_RHSC);
}

static void set_hub_status(ne_ohci *o, uint32_t val)
{
	uint32_t old = o->rhstatus;
	int i;

	if (val & RHS_OCIC)
		o->rhstatus &= ~RHS_OCIC;
	if (val & RHS_LPS)
		for (i = 0; i < NE_OHCI_PORTS; i++)
			port_power(o, i, 0);
	if (val & RHS_LPSC)
		for (i = 0; i < NE_OHCI_PORTS; i++)
			port_power(o, i, 1);
	if (val & RHS_DRWE)
		o->rhstatus |= RHS_DRWE;
	if (val & RHS_CRWE)
		o->rhstatus &= ~RHS_DRWE;
	if (old != o->rhstatus)
		set_interrupt(o, INTR_RHSC);
}

static void set_ctl(ne_ohci *o, uint32_t val)
{
	uint32_t old_state = o->ctl & CTL_HCFS, new_state;

	o->ctl = val;
	new_state = o->ctl & CTL_HCFS;
	if (old_state == new_state)
		return;
	switch (new_state)
	{
	case USB_OPER:
		o->next_frame_us = 0;		/* the first ne_ohci_frames call starts the frame clock */
		set_interrupt(o, INTR_SF);	/* PCSX2 ohci_bus_start -> ohci_sof */
		break;
	case USB_SUSPEND:
		o->intr_status &= ~INTR_SF;
		intr_update(o);
		break;
	case USB_RESET:
		roothub_reset(o);
		break;
	default:
		break;
	}
}

uint32_t ne_ohci_read(ne_ohci *o, uint32_t addr)
{
	addr -= NE_OHCI_BASE;
	o->st.reads++;
	if (addr & 3)
		return 0xffffffffu;
	if (addr >= 0x54 && addr < 0x54 + NE_OHCI_PORTS * 4)
		return o->port_ctrl[(addr - 0x54) >> 2] | P_PPS;
	switch (addr >> 2)
	{
	case 0: return 0x10;				/* HcRevision */
	case 1: return o->ctl;
	case 2: return o->status;
	case 3: return o->intr_status;
	case 4:
	case 5: return o->intr;
	case 6: return o->hcca;
	case 7: return o->per_cur;
	case 8: return o->ctrl_head;
	case 9: return o->ctrl_cur;
	case 10: return o->bulk_head;
	case 11: return o->bulk_cur;
	case 12: return o->done;
	case 13: return (o->fit << 31) | (o->fsmps << 16) | o->fi;
	case 14: return (o->frt << 31) | o->fi;		/* no sub-frame clock: a full frame left */
	case 15: return o->fm_number;
	case 16: return o->pstart;
	case 17: return o->lst;
	case 18: return o->rhdesc_a;
	case 19: return o->rhdesc_b;
	case 20: return o->rhstatus;
	default: return 0xffffffffu;
	}
}

void ne_ohci_write(ne_ohci *o, uint32_t addr, uint32_t val)
{
	addr -= NE_OHCI_BASE;
	o->st.writes++;
	o->kick = 1;
	if (addr & 3)
		return;
	if (addr >= 0x54 && addr < 0x54 + NE_OHCI_PORTS * 4)
	{
		port_set_status(o, (int)((addr - 0x54) >> 2), val);
		return;
	}
	switch (addr >> 2)
	{
	case 1:
		set_ctl(o, val);
		break;
	case 2:
		o->status |= val & ~ST_SOC;
		if (o->status & ST_HCR)
			soft_reset(o);
		break;
	case 3:
		o->intr_status &= ~val;
		intr_update(o);
		break;
	case 4:
		o->intr |= val;
		intr_update(o);
		break;
	case 5:
		o->intr &= ~val;
		intr_update(o);
		break;
	case 6:
		o->hcca = val & 0xffffff00u;
		break;
	case 8:
		o->ctrl_head = val & DPTR;
		break;
	case 9:
		o->ctrl_cur = val & DPTR;
		break;
	case 10:
		o->bulk_head = val & DPTR;
		break;
	case 11:
		o->bulk_cur = val & DPTR;
		break;
	case 13:
		o->fsmps = (val & 0xffff0000u) >> 16;
		o->fit = (val & 0x80000000u) >> 31;
		o->fi = val & 0x3fffu;
		break;
	case 16:
		o->pstart = val & 0xffff;
		break;
	case 17:
		o->lst = val & 0xffff;
		break;
	case 20:
		set_hub_status(o, val);
		break;
	default:
		break;
	}
}

void ne_ohci_attach(ne_ohci *o, int i, ne_usbdev *d)
{
	uint32_t old;

	if (i < 0 || i >= NE_OHCI_PORTS)
		return;
	old = o->port_ctrl[i];
	if (d)
	{
		o->port[i] = d;
		port_reset_dev(o, i);
		o->port_ctrl[i] |= P_CCS | P_CSC;
		if (d->low_speed)
			o->port_ctrl[i] |= P_LSDA;
		else
			o->port_ctrl[i] &= ~P_LSDA;
		if ((o->ctl & CTL_HCFS) == USB_SUSPEND)
			set_interrupt(o, INTR_RD);
	}
	else
	{
		if (o->port[i])
			ctl_reset(ctl_of(o, o->port[i]));
		o->port[i] = 0;
		if (o->port_ctrl[i] & P_CCS)
			o->port_ctrl[i] = (o->port_ctrl[i] & ~P_CCS) | P_CSC;
		if (o->port_ctrl[i] & P_PES)
			o->port_ctrl[i] = (o->port_ctrl[i] & ~P_PES) | P_PESC;
	}
	if (old != o->port_ctrl[i])
		set_interrupt(o, INTR_RHSC);
}

int ne_ohci_due(const ne_ohci *o, uint64_t now_us)
{
	if (o->dead || (o->ctl & CTL_HCFS) != USB_OPER)
		return 0;
	if (o->next_frame_us == 0)
		return 1;
	if (now_us < o->next_frame_us)
		return 0;
	if (o->idle_ms <= 1 || now_us - o->next_frame_us >= (uint64_t)(o->idle_ms - 1) * 1000)
		return 1;
	/* ne72: busy or not, a frame waits for its batch unless the guest kicked a control / bulk list */
	if (o->batch_ms > 1 && now_us - o->next_frame_us < (uint64_t)(o->batch_ms - 1) * 1000 && !(o->status & (ST_CLF | ST_BLF)))
		return 0;
	/* ne45: a frame is due; it waits only if nothing is going on: no register write, no list the guest kicked, no
	 * frame interrupt asked for, no done TDs to hand back, no TD retired lately */
	if (o->kick)
		return 2;
	if (o->status & (ST_CLF | ST_BLF))
		return 3;
	if (o->intr & INTR_SF)
		return 4;
	if (o->done && !(o->intr_status & INTR_WD))	/* it can't go back before the guest acks the last one (a write: 2) */
		return 5;
	return now_us - o->busy_us < NE_OHCI_BUSY_US ? 6 : 0;
}

/* ne46: packets that did something. ne45 counted every interrupt packet, so the guest's poll of NE's hub (125 a second, all
 * NAK) kept the port busy for good (12-12 console log). An iso packet always counts, also when the device had nothing */
static uint32_t work(const ne_ohci *o)
{
	return o->st.ctl_td + o->st.bulk_td + o->st.int_td + 2 * o->st.iso_td - o->st.naks;
}

uint32_t ne_ohci_frames(ne_ohci *o, uint64_t now_us)
{
	uint64_t due;
	uint32_t run, k, tds;

	if (o->dead || (o->ctl & CTL_HCFS) != USB_OPER)
		return 0;
	if (!o->next_frame_us)
	{
		o->next_frame_us = now_us + 1000;
		o->busy_us = now_us;
		return 0;
	}
	if (now_us < o->next_frame_us)
		return 0;
	if (o->kick)
	{
		o->kick = 0;			/* before the lists are read: a write that lands now kicks the next call */
		o->busy_us = now_us;
	}
	tds = work(o);
	due = (now_us - o->next_frame_us) / 1000 + 1;
	run = due > NE_OHCI_CATCHUP ? NE_OHCI_CATCHUP : (uint32_t)due;
	for (k = 0; k < run && !o->dead && (o->ctl & CTL_HCFS) == USB_OPER; k++)
		frame(o);
	if (due > run)
	{
		/* too far behind: the missed frames pass without list work (counted), the clock re-syncs */
		o->st.skipped += (uint32_t)(due - run);
		o->fm_number = (uint32_t)((o->fm_number + (due - run)) & 0xffff);
	}
	o->next_frame_us += due * 1000;
	if (tds != work(o))
		o->busy_us = now_us;
	return k;
}
