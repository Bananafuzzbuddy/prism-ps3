/* 0.98 test 1: see netg_own.h (the same netctl reading as netgames.c's own()) */
#include <net/netctl.h>
#include <arpa/inet.h>
#include "netg_own.h"

uint32_t nge_own_ip(void)
{
	union net_ctl_info a;
	struct in_addr x;

	netCtlInit();	/* a second call only says it is set up already */
	if (netCtlGetInfo(NET_CTL_INFO_IP_ADDRESS, &a) == 0 && inet_aton(a.ip_address, &x))
		return ntohl(x.s_addr);
	return 0;
}
