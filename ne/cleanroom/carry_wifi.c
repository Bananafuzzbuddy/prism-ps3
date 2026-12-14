/* ne49 (Bananafuzzbuddy 12-13: PS2 online over Wi-Fi): WIRELESS_RESEARCH.md sec 4 P4 + P5b, READ-ONLY, only with cfg wifiprobe=1.
 * Does the eurus command channel answer us inside netemu? The event queue is read (up to 4 pops: a leftover event says
 * GameOS used the chip), then two GET commands, each POST + RESULT polled for up to ~1 s (the completion interrupt is
 * not ours to wait on). Never GET_WPA_CFG / GET_WEP_CFG (they hold the key), no scan, no association. The RESULT buffer
 * is the last RX buffer: RX is not started yet, and lpar = ea in ra_data_rw (as the DMA block). */
static void wifi_get(u32 cmd, const char *name, u32 len)
{
	u8 *buf = blk.rxbuf[NE_RX_N - 1];
	u64 lp = ne_net.lpar + (u64)(buf - (u8 *)&blk), tag = 0, b = 0, st = 0, sz = 0, t0;
	s64 q;
	u32 n = 0;

	memset(buf, 0, 64);
	q = hv(HV_NET_CTRL, (u64)ne_net.bus, (u64)ne_net.dev, WLAN_POST, cmd, 0, 0, &tag, &b);
	lr_log("wifi cmd: post %s -> %d tag %lx v2 %lx\n", name, (int)q, (unsigned long)tag, (unsigned long)b);
	if (q)
		return;
	t0 = lr_tb();
	do
	{
		st = sz = 0;
		q = hv(HV_NET_CTRL, (u64)ne_net.bus, (u64)ne_net.dev, WLAN_RESULT, tag, lp, len, &st, &sz);
		n++;
	}
	while (q && lr_tb() - t0 < 79800000ULL);
	(void)len;
	lr_log("wifi cmd: result %s -> %d after %u polls %u us: cmd_status %lx size %lx data %02x%02x %02x%02x %02x%02x %02x%02x irq %lx\n",
	       name, (int)q, n, (u32)((lr_tb() - t0) * 10 / 798), (unsigned long)st, (unsigned long)sz, buf[0], buf[1],
	       buf[2], buf[3], buf[4], buf[5], buf[6], buf[7], (unsigned long)wl_irq_status);
	memset(buf, 0, 64);
}

static void wifi_cmd_probe(void)
{
	u64 a, b;
	s64 q, qm = 1;
	int k;

	/* ne50 (W1 12-13: every eurus call -> LV1 -16 CONDITION_NOT_SATISFIED): wifiprobe=2 first does what Linux's
	 * gelic_wl_driver_probe does "to allow wireless commands while both interfaces are down": a status indicator, then
	 * the mask with the two WLAN bits only (no RX / TX interrupt). No IRQ outlet is connected: we poll, as for wired.
	 * The mask goes back to 0 after the probe. */
	if (ne_net_wifiprobe >= 2)
	{
		wl_irq_status = 0;
		q = hv(HV_IRQ_STATUS, (u64)ne_net.bus, (u64)ne_net.dev, (u64)&wl_irq_status, 0, 0, 0, NULL, NULL);
		qm = hv(HV_IRQ_MASK, (u64)ne_net.bus, (u64)ne_net.dev, WLAN_IRQ_BITS, 0, 0, 0, NULL, NULL);
		lr_log("wifi cmd: status indicator %lx -> %d, mask %lx -> %d\n", (unsigned long)(u64)&wl_irq_status, (int)q,
		       (unsigned long)WLAN_IRQ_BITS, (int)qm);
	}
	for (k = 0; k < 4; k++)
	{
		a = b = 0;
		q = hv(HV_NET_CTRL, (u64)ne_net.bus, (u64)ne_net.dev, WLAN_EVENT, 0, 0, 0, &a, &b);
		lr_log("wifi cmd: event %d -> %d v1 %lx v2 %lx\n", k, (int)q, (unsigned long)a, (unsigned long)b);
		if (q)
			break;
	}
	wifi_get(EURUS_GET_RSSI_CFG, "rssi", 2);
	wifi_get(EURUS_GET_COMMON_CFG, "common", 8);
	if (qm == 0)
		lr_log("wifi cmd: mask back to 0 -> %d, irq %lx\n",
		       (int)hv(HV_IRQ_MASK, (u64)ne_net.bus, (u64)ne_net.dev, 0, 0, 0, 0, NULL, NULL),
		       (unsigned long)wl_irq_status);
}

