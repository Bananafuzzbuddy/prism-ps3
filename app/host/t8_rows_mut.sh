#!/bin/bash
# planted mistakes for t8_rows_test (each on a copy of src)
cd "$(dirname "$0")"; M=/tmp/t8mut; rm -rf $M; mkdir -p $M
mut() { cp ../src/mcard.c ../src/cardpop.c $M/; python3 -c "import sys;f=sys.argv[1];p='$M/'+f;r=open(p,'rb').read().decode('latin-1');c=chr(13)+chr(10) in r;s=r.replace(chr(13)+chr(10),chr(10));a=sys.argv[2];b=sys.argv[3];assert s.count(a)==1,a;s=s.replace(a,b);s=s.replace(chr(10),chr(13)+chr(10)) if c else s;open(p,'wb').write(s.encode('latin-1'))" "$2" "$3" "$4"; T8_SRC=$M bash t8_rows_test.sh > /tmp/t8m.txt 2>&1 && echo "MISSED $1" || echo "caught $1"; }
mut no_send mcard.c "	if (mc_ndev && k-- == 0)" "	if (0 && mc_ndev && k-- == 0)"
mut send_first mcard.c "	if (mc_ntarget && k-- == 0)
		return OR_COPY;" "	if (mc_ntarget && k-- == 0)
		return OR_SEND;"
mut cancel_del mcard.c "return k == 0 ? OR_DEL : OR_CANCEL;" "return k == 0 ? OR_CANCEL : OR_DEL;"
mut pop_no_clamp cardpop.c "	if (top > n - CARDPOP_ROWS)
		top = n - CARDPOP_ROWS;" ""
mut pop_down cardpop.c "		top = sel - CARDPOP_ROWS + 1;" "		top = sel - CARDPOP_ROWS;"
