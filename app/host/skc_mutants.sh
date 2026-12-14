#!/bin/bash
# Known-bad check of host/skc_test.c: plant one fault per run into a copy of src/sk_crypto.c and require the test to
# FAIL (a build failure is BROKEN, never a kill). Baseline first. Run in WSL PSBBN from lr/app: bash host/skc_mutants.sh
cd "$(dirname "$0")/.." || exit 9
TP=../third_party
W=/tmp/skc_mut; rm -rf "$W"; mkdir -p "$W"
build() {  # $1 = source file
  gcc -std=c99 -O2 -w -Isrc -I../netemu/selfkit_cr -I"$TP/BearSSL/inc" -I"$TP/zlib" "$1" host/skc_test.c \
      "$TP"/zlib/{adler32,compress,crc32,deflate,inffast,inflate,inftrees,trees,zutil,uncompr}.c \
      "$TP/BearSSL/build_host/libbearssl.a" -lcrypto -o "$W/t" 2>/dev/null
}
build src/sk_crypto.c && "$W/t" > /dev/null || { echo "baseline FAILED: abort"; exit 2; }
echo "baseline passes"
k=0; s=0; b=0; n=0
plant() {  # $1 = name, $2 = old (fixed string), $3 = new
  n=$((n+1)); cp src/sk_crypto.c "$W/m.c"
  python3 - "$W/m.c" "$2" "$3" <<'EOF' || { echo "BROKEN $1 (pattern not found once)"; b=$((b+1)); return; }
import sys
p, old, new = sys.argv[1:]
s = open(p).read()
assert s.count(old) == 1, s.count(old)
open(p, "w").write(s.replace(old, new))
EOF
  if ! build "$W/m.c"; then echo "BROKEN  $1 (does not build)"; b=$((b+1)); return; fi
  if "$W/t" > "$W/out" 2>&1; then echo "SURVIVED $1"; s=$((s+1)); else echo "killed  $1 ($(grep -m1 FAIL "$W/out"))"; k=$((k+1)); fi
}
plant "CTR counter only 32-bit"        "for (j = 15; j >= 0; j--)"            "for (j = 15; j >= 12; j--)"
plant "sign uses e - r d"              "modadd(t, t, e, c->n);"                "modsub(t, e, t, c->n);"
plant "verify skips the r range check" "bn_is_zero(r) || bn_is_zero(s) ||"     "bn_is_zero(s) ||"
plant "load accepts any version"       "ver.vl == 16 && !memcmp(ver.v, \"0004002100000000\", 16)" "ver.vl == 16"
plant "pub line trusted (no d G)"      "jp_mul(c, &q, c->d, c->gx, c->gy);"   "jp_mul(c, &q, c->d, c->gy, c->gx);"
plant "doubling forgets a Z^4"         "modmul(t, t, c->a, P);			/* a Z^4 */" "modmul(t, p->z, c->a, P);"
plant "inflate accepts a short output" "z.total_out == outn ? 0 : -1"        "1 ? 0 : -1"
plant "curve check skips n G"          "if (!bn_is_zero(t.z))"                 "if (0)"
echo "planted $n  killed $k  survived $s  broken $b"
[ "$k" = "$n" ]
