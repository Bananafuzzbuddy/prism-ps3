/* ---- RX (for the virtual network adapter; off unless asked) ---- */

int ne_net_rx_start(void)
{
	int i;

	if (!ne_net.up)
		return -1;
	for (i = 0; i < NE_RX_N; i++)
	{
		blk.rx[i].buf_addr = bus_of(blk.rxbuf[i]);
		blk.rx[i].buf_size = NE_FRAME_MAX;
		/* 12-01 console (ne14): a circular hardware ring let the DMAC run onto an unread descriptor and stop for
		 * good (gelic rx froze at 200 frames in MGO). Linux keeps the chain TERMINATED at its newest descriptor and
		 * restarts the DMAC when it reports the chain end (gelic_card_decode_one_descr). */
		blk.rx[i].next = i + 1 < NE_RX_N ? bus_of(&blk.rx[i + 1]) : 0;
		blk.rx[i].result_size = blk.rx[i].valid_size = blk.rx[i].data_status = blk.rx[i].data_error = 0;
		blk.rx[i].cmd_status = D_CARDOWNED;
	}
	__asm__ volatile("sync" : : : "memory");
	rx_next = 0;
	if (hv(HV_RX_START, (u64)ne_net.bus, (u64)ne_net.dev, bus_of(&blk.rx[0]), 0, 0, 0, NULL, NULL))
		return -2;
	ne_net.rx_on = 1;
	return 0;
}

/* The next received frame, copied out (VLAN tag left in, as gelic delivers it). 0 = none. */
int ne_net_rx_poll(u8 *out, u32 max)
{
	gdesc *d = &blk.rx[rx_next];
	u32 st = d->cmd_status & D_STAT_MASK, n;

	if (!ne_net.rx_on || st == D_CARDOWNED)
		return 0;
	__asm__ volatile("isync" : : : "memory");
	n = d->valid_size;
	/* the card puts 2 bytes in front of every frame (Linux ps3_gelic_net.c: skb_pull(skb, 2)); 12-01 console */
	if (st != D_FRAME_END || n < 2 + 14 || n > NE_FRAME_MAX || n - 2 > max)
	{
		ne_net.rx_err++;
		n = 0;
	}
	else
	{
		n -= 2;
		memcpy(out, blk.rxbuf[rx_next] + 2, n);
	}
	{
		int ended = (d->cmd_status & D_RX_CHAIN_END) || st == D_NOT_IN_USE;
		u32 k = rx_next;

		d->valid_size = d->data_status = d->data_error = d->result_size = 0;
		d->next = 0;					/* this descriptor is the new end of the chain */
		__asm__ volatile("sync" : : : "memory");
		d->cmd_status = D_CARDOWNED;
		__asm__ volatile("sync" : : : "memory");
		blk.rx[(k + NE_RX_N - 1) % NE_RX_N].next = bus_of(d);	/* ... linked behind the previous end */
		__asm__ volatile("sync" : : : "memory");
		rx_next = (k + 1) % NE_RX_N;
		if (ended)
		{
			hv(HV_RX_START, (u64)ne_net.bus, (u64)ne_net.dev, bus_of(&blk.rx[rx_next]), 0, 0, 0, NULL, NULL);
			ne_net.rx_restarts++;
		}
	}
	ne_net.rx_frames += n ? 1 : 0;
	return (int)n;
}
