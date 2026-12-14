	/* ne40: the Wi-Fi probe, READ-ONLY (WIRELESS_RESEARCH.md sec 4 P0/P1/P3; Bananafuzzbuddy 12-10). The raw lv1 status and both
	 * outputs of GET_VLAN_ID for the wired and wireless TX/RX indices, then GET_CHANNEL. No eurus command is posted and
	 * nothing reaches the radio. P0: the "vlan tx -1" above is our own init value; the raw status says why. */
	{
		static const u8 idx[4] = { 0x02, 0x12, 0x03, 0x13 };
		u64 a, b;
		s64 q;
		int k;

		for (k = 0; k < 4; k++)
		{
			a = b = 0;
			q = hv(HV_NET_CTRL, (u64)ne_net.bus, (u64)ne_net.dev, GET_VLAN, idx[k], 0, 0, &a, &b);
			lr_log("wifi probe: get_vlan %02x -> %ld v1 %lx v2 %lx\n", idx[k], (long)q, (unsigned long)a,
			       (unsigned long)b);
		}
		a = b = 0;
		q = hv(HV_NET_CTRL, (u64)ne_net.bus, (u64)ne_net.dev, GET_CHANNEL, 0, 0, 0, &a, &b);
		lr_log("wifi probe: get_channel -> %ld v1 %lx v2 %lx (chan bitmap %lx)\n", (long)q, (unsigned long)a,
		       (unsigned long)b, (unsigned long)(a >> 48));
		if (ne_net_wifiprobe)
			wifi_cmd_probe();
	}

