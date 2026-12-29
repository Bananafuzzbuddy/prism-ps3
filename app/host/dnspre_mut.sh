#!/bin/bash
# planted mistakes for dnspre_test (spec test 7 and more), each on a copy of src: every one must fail the test
cd "$(dirname "$0")"; M=$HOME/prism_app_host/dnspre_mut/src; rm -rf $M; mkdir -p $M; n=0; miss=0
mut() { rm -rf $M/*; cp ../src/*.c ../src/*.h $M/; python3 -c "
import sys;p='$M/'+sys.argv[1];r=open(p,'rb').read().decode('latin-1');c=chr(13)+chr(10) in r;s=r.replace(chr(13)+chr(10),chr(10));a=sys.argv[2];b=sys.argv[3];assert s.count(a)==1,('NOT FOUND',a);s=s.replace(a,b);s=s.replace(chr(10),chr(13)+chr(10)) if c else s;open(p,'wb').write(s.encode('latin-1'))" "$2" "$3" "$4" || { echo "BROKEN $1"; return; }
 n=$((n+1)); DP_SRC=$M bash dnspre_test.sh > $HOME/prism_app_host/dnspre_mut/$1.txt 2>&1 && DP_SRC=$M bash dnspre_games_test.sh >> $HOME/prism_app_host/dnspre_mut/$1.txt 2>&1 && { echo "MISSED $1"; miss=$((miss+1)); } || echo "caught $1"; }
mut set1_dns dnspre.c "		snprintf(dp_cfg.c[k].dns2, NC_IP, \"%s\", p->dns2);
	}" "		snprintf(dp_cfg.c[k].dns2, NC_IP, \"%s\", p->dns2);
		snprintf(dp_cfg.c[fz].dns1, NC_IP, \"%s\", p->dns1);
	}"
mut no_device dnspre.c "		snprintf(dp_cfg.c[k].dns1, NC_IP, \"%s\", p->dns1);
		snprintf(dp_cfg.c[k].dns2, NC_IP, \"%s\", p->dns2);
	}" "		snprintf(dp_cfg.c[k].dns1, NC_IP, \"%s\", p->dns1);
		snprintf(dp_cfg.c[k].dns2, NC_IP, \"%s\", p->dns2);
		snprintf(dp_cfg.c[k].dev, sizeof dp_cfg.c[k].dev, \"dev001.dat\");
	}"
mut no_keep vmcw.c "static int keep(card_t *c)
{
	char p[300];" "static int keep(card_t *c)
{
	char p[300];
	if (c) return 0;"
mut no_label dnspre.c "k = nc_add_copy(&dp_cfg, fz, p->name);" "k = nc_add_copy(&dp_cfg, fz, \"\");"
mut dns2_alone dnspre.c " || (!f[1][0] && f[2][0]))" ")"
mut from_last dnspre.c "k = nc_add_copy(&dp_cfg, fz, p->name);" "k = nc_add_copy(&dp_cfg, dp_cfg.n - 1, p->name);"
mut router_dns dnspre.c "dp_cfg.c[fz].dhcp && !dp_cfg.c[fz].dns1[0])" "dp_cfg.c[fz].dhcp)"
mut no_router_first dnspre.c "		r = DP_ROUTER_FIRST;	/* \"From the router\": the first setting already is */
		goto done;" "		r = DP_ROUTER_FIRST;"
mut always_add dnspre.c "			if (fix < 0)
				fix = i;" ""
mut ready_dns1_only dnspre.c "!strcmp(dp_cfg.c[i].dns1, p->dns1) && !strcmp(dp_cfg.c[i].dns2, p->dns2)" "!strcmp(dp_cfg.c[i].dns2, p->dns2)"
mut full_ignored dnspre.c "			r = DP_FULL;
			goto done;" "			r = DP_FULL;"
mut bad_file_kept dnspre.c "		if (r < 0 || (r > 0 && n >= DP_MAX))
		{
			n = -1;
			break;
		}" "		if (r < 0) continue;"
mut suggest_exact dnspre.c "		if (isalnum((unsigned char)serial[i]))
			s[j++] = (char)toupper((unsigned char)serial[i]);" "		s[j++] = serial[i];"
mut dup_ok dnspre.c "			if (!strcasecmp(t[i].name, t[j].name))
				n = -1;" "			if (!strcasecmp(t[i].name, t[j].name))
				;"
mut game_unknown_ok dnspre.c "			n = -1;	/* a game line names" "			;	/* a game line names"
mut game_first_off dnspre.c "		if (!strcmp(dp_games[k].serial, s) && dp_find" "		if (0 && dp_find"
mut no_none dnspre.c "	if (si < 0)
	{
		r = DP_NONE;" "	if (si < 0)
	{
		r = DP_FAILED;"
echo "dnspre planted mistakes: $n, missed: $miss"
