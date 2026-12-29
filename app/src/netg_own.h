/* 0.98 test 1: the console's own address for the Settings page's network games entry (netctl; console only) */
#ifndef PRISM_NETG_OWN_H
#define PRISM_NETG_OWN_H
#include <stdint.h>
uint32_t nge_own_ip(void);	/* host order; 0 = not on a network */
#endif
