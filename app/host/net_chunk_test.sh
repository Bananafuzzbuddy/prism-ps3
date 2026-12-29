#!/bin/bash
# 0.99: net.c's reply reading on the PC under the address sanitizer (host/net_chunk_test.c), then planted faults.
#   bash host/net_chunk_test.sh      (NET_SRC=<net.c> tests another copy; work folder $HOME/prism_app_host/net_chunk)
HERE="$(cd "$(dirname "$0")" && pwd)"; N="${NET_SRC:-$HERE/../src/net.c}"; B="$HOME/prism_app_host/net_chunk"
rm -rf "$B"; mkdir -p "$B"; cp "$HERE/net_chunk_test.c" "$B/"
cut_out() { awk '/^\/\* n bytes of the body:/ { on = 1 } on' "$1" > "$2"; grep -q "^static int one_req" "$2" && grep -q "^static int body_read" "$2" && grep -q "^int https_req" "$2"; }
build() { gcc -g -O0 -Wall -fsanitize=address -fno-omit-frame-pointer -o "$1/t" "$1/net_chunk_test.c" 2>"$1/cc.txt"; }
grep -q "^#define E_SLOW[[:space:]]*-7$" "$N" || { echo "FAIL: net.c does not define E_SLOW as -7"; exit 2; }
cut_out "$N" "$B/net_extract.inc" || { echo "FAIL: body_read, one_req or https_req was not found in $N"; exit 2; }
build "$B" || { cat "$B/cc.txt"; echo "FAIL: did not build"; exit 2; }
"$B/t" 2>"$B/asan.txt"; rc=$?
[ -s "$B/asan.txt" ] && head -12 "$B/asan.txt"
[ $rc = 0 ] || { echo "FAIL: rc $rc"; exit 1; }
# planted faults: each must make the test fail (or the sanitizer stop it)
plant() {	# name, python expression old -> new on the extract
    local d="$B/m$1"; mkdir -p "$d"; cp "$B/net_chunk_test.c" "$d/"
    python3 - "$B/net_extract.inc" "$d/net_extract.inc" "$3" "$4" <<'PY'
import sys
s = open(sys.argv[1]).read(); o, n = sys.argv[3], sys.argv[4]
if s.count(o) != 1: sys.exit(7)
open(sys.argv[2], "w").write(s.replace(o, n))
PY
    [ $? = 0 ] || { echo "NOT PLANTED  $2"; return 1; }
    build "$d" || { echo "did not build  $2"; return 1; }
    if "$d/t" >/dev/null 2>&1; then echo "NOT CAUGHT   $2"; return 1; else echo "caught       $2"; return 0; fi
}
miss=0
plant 1 "the old test: the sum, which wraps" 'if (sz > cap || *len > cap - sz)' 'if (*len + sz > cap)' || miss=$((miss + 1))
plant 2 "no test of the chunk's own size" 'if (sz > cap || *len > cap - sz)' 'if (*len > cap - sz)' || miss=$((miss + 1))
plant 3 "a body that is not kept is read whatever its size" 'else if (code != 200 && (chunked || clen < 0 || clen > SKIP_MAX))' 'else if (0)' || miss=$((miss + 1))
plant 4 "one byte more than the buffer is allowed" 'else if ((u64)clen > cap)' 'else if ((u64)clen > cap + 1)' || miss=$((miss + 1))
plant 5 "a reply under 200 keeps the connection" 'keep = !closing && code >= 200;' 'keep = !closing;' || miss=$((miss + 1))
plant 6 "a write that fails after the limit is a certificate failure" 'return late() ? E_SLOW : E_TLS;' 'return E_TLS;' || miss=$((miss + 1))
plant 7 "no reply after the limit is a certificate failure" 'return late() ? E_SLOW : hl ? E_REPLY : E_TLS;' 'return hl ? E_REPLY : E_TLS;' || miss=$((miss + 1))
plant 8 "a body that broke off after the limit is the site's fault" '	if ((r == E_TLS || r == E_REPLY || r == E_CHUNK) && late())' '	if (0)' || miss=$((miss + 1))
plant 9 "the second try is made on every failure" '	if (r == E_TLS)
	{
		https_end();' '	if (r < 0)
	{
		https_end();' || miss=$((miss + 1))
plant 10 "no second try" '	if (r == E_TLS)
	{
		https_end();' '	if (0)
	{
		https_end();' || miss=$((miss + 1))
plant 11 "a body of exactly the limit is not read" 'clen > SKIP_MAX))' 'clen >= SKIP_MAX))' || miss=$((miss + 1))
plant 12 "a body with no length that the limit cut off is taken as whole" '		if (code == 200 && late())
			return E_SLOW;' '' || miss=$((miss + 1))
plant 13 "any number is taken as the status" ' || code < 100 || code > 599)' ')' || miss=$((miss + 1))
plant 14 "599 is no status" 'code > 599)' 'code > 598)' || miss=$((miss + 1))
plant 15 "99 is a status" 'code < 100 ||' 'code < 99 ||' || miss=$((miss + 1))
echo "planted 15, missed $miss"
exit $miss
