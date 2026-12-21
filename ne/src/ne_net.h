#ifndef PRISM_NE_NET_H
#define PRISM_NE_NET_H

#include "ne.h"

#define NE_FRAME_MAX	1536
#define NE_RX_N		16
#define NE_UDP_PORT	18194		/* the S36 log mirror's port: lr_bench.py listen / ne_bench.py listen */

typedef struct
{
	int up, rx_on, bus, dev, vlan_tx, vlan_rx;
	u8 mac[6];
	u16 port;
	u32 ip;
	u64 lpar, port_status;
	u32 tx_ok, tx_err, tx_timeout, tx_busy, rx_frames, rx_err, rx_restarts;
} ne_net_state;

extern ne_net_state ne_net;
extern int ne_net_wifiprobe;
extern s64 ne_net_chan_r;   /* lv1 get_channel's result: 0 = ne_net_chan is valid, 1 = never asked */
extern u64 ne_net_chan;     /* its first output value (v1), as returned by lv1 */

int  ne_net_init(u32 src_ip, u16 port);
int  ne_net_tx(const u8 *frame, u32 len);
void ne_net_udp(const char *msg, int len);
int  ne_net_rx_start(void);
int  ne_net_rx_poll(u8 *out, u32 max);
int  ne_net_rx_pending(void);	/* ne66ns: 1 = the next RX descriptor holds a frame (no copy, no state change) */

#endif
