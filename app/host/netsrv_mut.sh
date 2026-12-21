#!/bin/bash
# planted mistakes for netsrv_test.sh (the netgames rules and the route), each on a copy of src
cd "$(dirname "$0")"; M=$HOME/prism_app_host/netsrv_mut/src; mkdir -p $M; n=0; miss=0
mut() { rm -rf $M/*; cp ../src/*.c ../src/*.h $M/; python3 -c "
import sys;p='$M/'+sys.argv[1];r=open(p,'rb').read().decode('latin-1');c=chr(13)+chr(10) in r;s=r.replace(chr(13)+chr(10),chr(10));a=sys.argv[2];b=sys.argv[3];assert s.count(a)==1,('NOT FOUND',a);s=s.replace(a,b);s=s.replace(chr(10),chr(13)+chr(10)) if c else s;open(p,'wb').write(s.encode('latin-1'))" "$2" "$3" "$4" || { echo "BROKEN $1"; return; }
 n=$((n+1)); NG_SRC=$M bash netsrv_test.sh > $HOME/prism_app_host/netsrv_mut/$1.txt 2>&1 && { echo "MISSED $1"; miss=$((miss+1)); } || echo "caught $1: $(grep -m1 FAIL $HOME/prism_app_host/netsrv_mut/$1.txt)"; }
mut own_ip netgames_core.c "	if (*nsip == own_ip)
		return NG_E_OWNIP;" ""
mut wifi_ok netgames_core.c "	if (dev != 0)" "	if (dev == 1)"
mut subnet netgames_core.c "		return NG_E_SUBNET;	/*" "		return NG_OK;	/*"
mut mask_ignored netgames_core.c "	if (!mask)
		mask = 0xFFFFFF00u;" "	mask = 0xFFFFFF00u;"
mut nsip_port netgames_core.c "strchr(c->nsip, ':') || " ""
mut unknown_line netgames_core.c "				return -1;
		}
		p = e ? e + 1 : NULL;" "				;
		}
		p = e ? e + 1 : NULL;"
mut route_native ne_gate.c "where != 14 && " ""
mut srv_ip netgames_core.c "	if (*nsip == *srv || " "	if ("
echo "netsrv planted mistakes: $n, missed: $miss"
