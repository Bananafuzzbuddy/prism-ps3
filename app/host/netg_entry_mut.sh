#!/bin/bash
# 0.98: planted mistakes for netg_entry_test.sh (src/netg_entry.c + src/set_layout.c). Run from lr/app: bash host/netg_entry_mut.sh
# Each plant changes ONE small thing in a scratch copy of src/ (never the project) and the test must FAIL on it.
set -u -o pipefail
H="$(cd "$(dirname "$0")" && pwd)"; S="$H/../src"; B="$HOME/prism_app_host/netg_entry_mut"; W="$B/src"
mkdir -p "$B"
fresh() { rm -rf "$W"; mkdir -p "$W"; cp -r "$S"/. "$W"/; }

# baseline: the unchanged copy must pass first
fresh
NG_SRC="$W" bash "$H/netg_entry_test.sh" > "$B/base.txt" 2>&1	# (not piped: pipefail + grep -q would misread the exit code)
if ! grep -q 'checks, 0 failed' "$B/base.txt" || grep -q '^FAIL' "$B/base.txt"; then
	echo "BASELINE FAILED - not planting"; cat "$B/base.txt"; exit 99
fi

n=0; bad=0
plant() {	# name, file, old text (one line fragment, exactly once), new text
	n=$((n + 1)); fresh
	if ! python3 -c '
import sys
p, old, new = sys.argv[1], sys.argv[2], sys.argv[3]
d = open(p, "rb").read()
o = old.encode()
if d.count(o) != 1:
    sys.exit(3)
open(p, "wb").write(d.replace(o, new.encode()))
' "$W/$2" "$3" "$4"; then echo "BROKEN  $1 (old text not found exactly once)"; bad=$((bad + 1)); return; fi
	NG_SRC="$W" bash "$H/netg_entry_test.sh" > "$B/out.txt" 2>&1
	if grep -q 'checks,' "$B/out.txt" && grep -q '^FAIL' "$B/out.txt"; then echo "killed  $1 | $(grep -m1 '^FAIL' "$B/out.txt")"
	elif grep -q 'checks,' "$B/out.txt"; then echo "SURVIVED  $1"; bad=$((bad + 1))
	else echo "BROKEN  $1 (does not build / no summary)"; bad=$((bad + 1)); fi
}

E=netg_entry.c; L=set_layout.c
# --- addresses: what nge_build refuses
plant "the console's own address is accepted" $E 'own_ip && b == own_ip' 'own_ip && b == own_ip && 0'
plant "streaming address = server is accepted" $E 'if (b == a)' 'if (b == a && 0)'
plant "streaming x.x.x.0 is accepted" $E '!b || (b & 0xFF) == 0 || (b & 0xFF) == 255' '!b || (b & 0xFF) == 255'
plant "streaming x.x.x.255 is accepted" $E '(b & 0xFF) == 255 || (a & 0xFF) == 0' '(a & 0xFF) == 0'
plant "server x.x.x.0 is accepted" $E '(a & 0xFF) == 0 || (a & 0xFF) == 255)' '(a & 0xFF) == 255)'
plant "server x.x.x.255 is accepted" $E '|| (a & 0xFF) == 255)' ')'
plant "bad streaming address reported as a bad server" $E '? NG_E_BADIP : NG_E_SERVER' '? NG_E_SERVER : NG_E_BADIP'
plant "port 65535 refused" $E 'port < 1 || port > 65535' 'port < 1 || port > 65534'
plant "port 1 refused" $E 'port < 1 || port > 65535' 'port < 2 || port > 65535'
plant "default port written into the file" $E 'if (port == NGE_PORT)' 'if (port != NGE_PORT)'
plant "a file that exactly fills the buffer is cut" $E '(size_t)len >= n' '(size_t)len > n'
# --- reading what is in the file, and the digit editor
plant "split: port 65536 accepted" $E 'if (v > 65535)' 'if (v > 65536)'
plant "split: 40-character line accepted" $E 'strlen(server) >= sizeof t' 'strlen(server) > sizeof t'
plant "split: no port gives the wrong default" $E 'unsigned p = NGE_PORT;' 'unsigned p = NGE_PORT + 1;'
plant "digit editor: tens digit loses its modulo" $E "o[i] / 10 % 10" "o[i] / 10"
plant "digit editor: octet 256 accepted" $E 'o[i] < 0 || o[i] > 255' 'o[i] < 0 || o[i] > 256'
plant "digit editor: port 65536 accepted" $E 'v < 1 || v > 65535' 'v < 1 || v > 65536'
plant "digit editor: port 0 accepted" $E 'v < 1 || v > 65535' 'v < 0 || v > 65535'
# --- the Settings list layout
plant "layout: small font only from 8 rows" $L 'rows >= 7' 'rows >= 8'
plant "layout: slot may be 1 px shorter than text + 4" $L 'pitch < th + 4' 'pitch < th + 3'
plant "layout: slot grows 1 px past text + 12" $L 'pitch = th + 12;' 'pitch = th + 13;'
plant "layout: one row more fits than the room allows" $L 'vis = room / (th + 4);' 'vis = room / (th + 3);'
plant "layout: slots computed for one row too many" $L 'pitch = room / rows;' 'pitch = room / (rows + 1);'
plant "layout: the chosen row can fall off the bottom" $L 'first = sel - vis + 1;' 'first = sel - vis;'
plant "layout: the chosen row can fall off the top" $L 'if (sel < first)' 'if (sel < first - 1)'
plant "layout: the list can scroll past its end" $L 'if (first > rows - vis)' 'if (first > rows - vis + 1)'
echo "netg_entry planted mistakes: $n, not killed: $bad"
exit $bad
