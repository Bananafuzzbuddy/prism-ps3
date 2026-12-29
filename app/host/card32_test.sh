#!/bin/bash
# The TRUE 32 MB PS2 card (one file with a 512-byte mark, src/vmc.h) in the app's card code, judged from outside:
#   1. the file the app makes IS the file lr/netemu_card32/mk32mb.py make32 writes for the same stamp (that tool is
#      what the netemu side loads and what ran on the slim 2026-12-24); the 8 MB card has not changed
#   2. the app's reader: takes it, and refuses everything that only looks like it
#   3. vmc_new32: the file appears whole under its name, nothing else is left
#   4. saves in and out (the owner's 8 MB card), the mark and the size stay, the backups carry the mark
#   5. the cards two games wrote on the slim: read, copied out and back, deleted from
#   6. a card whose mark says "a save was being written" is read but never changed
#   7. memory: the cards kept in memory stay under six 8 MB cards' worth
#   8. many saves: every one of up to 254 is listed (it was 48, and nothing said so), icons for the first 48 only,
#      and a card with more than 254 says how many are not shown
#   9. a file whose length on the card is damaged: refused on copy, export and the whole-file read, the card untouched
#   card32_test.sh        exit code = failures.  CARD32_SRC=<dir> tests another src (card32_mutants.sh)
set -u -o pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
S="${CARD32_SRC:-$HERE/../src}"
MK="$HERE/../../netemu_card32/mk32mb.py"
OWN="$HERE/../../launcher/mc_backup/2026-11-22"
SLIM="$HERE/../../netemu_mc75/console/run"
B="${CARD32_B:-$HOME/prism_app_host/card32_test}"
REF8_SHA=97d88855752c4d2c55d86816cd6fa50b58c0d0262b6a00c5da8658d394b6b64f
REF_STAMP=002e20090606e907
SIZE32=34603520
mkdir -p "$B"
gcc -O1 -g -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -fsanitize=address,undefined -fno-sanitize-recover=undefined \
    -I"$HERE/stub" -I"$S" "$HERE/card32_test.c" "$S/vmc.c" "$S/vmcbank.c" "$S/vmcw.c" "$S/vmcnew.c" -lm -o "$B/t" || { echo "BUILD-BROKEN"; exit 99; }
export ASAN_OPTIONS=detect_leaks=0
T="$B/t"
rm -rf "$B/w"; mkdir -p "$B/w/bak" "$B/w/d"
W="$B/w"
fail=0
ok() { echo "   ok    $1"; }
bad() { echo "FAIL  $1"; fail=$((fail+1)); }
is() { [ "$1" = "$2" ] && ok "$3" || bad "$3: got [$1], want [$2]"; }
sha() { sha256sum "$1" | cut -c1-64; }
size() { stat -c %s "$1"; }
chk() { python3 "$MK" check "$1" | grep -E "^RESULT|main folder:" | tr '\n' '|'; }
tail_ok() { [ "$(tail -c 512 "$1" | sha256sum | cut -c1-64)" = "$MARK_SHA" ]; }
[ -f "$MK" ] || { echo "BUILD-BROKEN: $MK is not there"; exit 99; }

echo "== 1. the file against mk32mb.py make32"
for st in $REF_STAMP 00010000170ce907 003b3b170c1fea07; do
    "$T" img32 "$W/c_$st.VM2" $st
    python3 - "$MK" "$W/py_$st.VM2" $st <<'EOF'
import sys, importlib.util
spec = importlib.util.spec_from_file_location("mk", sys.argv[1]); m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
open(sys.argv[2], "wb").write(m.new_ps2_image(32, bytes.fromhex(sys.argv[3]), m.ROOM32) + m.MARK32)
EOF
    cmp -s "$W/c_$st.VM2" "$W/py_$st.VM2" && ok "stamp $st: byte for byte mk32mb.py's file" || bad "stamp $st: differs from mk32mb.py's file ($(cmp "$W/c_$st.VM2" "$W/py_$st.VM2" 2>&1 | head -1))"
done
is "$(size "$W/c_$REF_STAMP.VM2")" $SIZE32 "its size"
is "$(sha "$W/c_00010000170ce907.VM2" | cut -c1-12)" c21d6552ca66 "the sha256 mk32mb.py printed on 2026-12-24 for its default stamp"
python3 "$MK" make32 "$W/cli.VM2" > /dev/null; cmp -s "$W/c_00010000170ce907.VM2" "$W/cli.VM2" && ok "and mk32mb.py's own command line gives that file" || bad "mk32mb.py make32 gives another file"
[ "$(sha "$W/c_$REF_STAMP.VM2")" != "$(sha "$W/c_003b3b170c1fea07.VM2")" ] && ok "calibration: another stamp gives another file" || bad "calibration: the stamp is not in the file"
is "$(chk "$W/c_$REF_STAMP.VM2")" "  main folder: 128 cluster(s), length 256, 0 save(s) in it, room for 254 more without growing; all below the 8 MB line: YES|RESULT: PASS - BLANK 32 MB card: full FAT addressable by the console's own algorithm, clusters past 8192 reachable & free|" "mk32mb.py check: a blank 32 MB card with the main folder's room"
MARK_SHA=$(tail -c 512 "$W/py_$REF_STAMP.VM2" | sha256sum | cut -c1-64)
"$T" img8 "$W/c8.VM2" $REF_STAMP
is "$(sha "$W/c8.VM2")" "$REF8_SHA" "the 8 MB card is still the PS3's own empty card"

echo "== 2. the app's reader"
BL="$W/c_$REF_STAMP.VM2"
is "$("$T" load "$BL" | head -1)" "ok 1 ps1 0 big 1 busy 0 saves 0 free 32487" "the new 32 MB card: formatted, empty, 32487 KB free"
is "$("$T" is32 "$BL")" 1 "vmc_file_is32 says yes"
is "$("$T" is32 "$W/c8.VM2")" 0 "an 8 MB card is not one"
is "$("$T" load "$W/c8.VM2" | head -1)" "ok 1 ps1 0 big 0 busy 0 saves 0 free 8134" "the 8 MB card reads as it always did"
head -c 34603008 "$BL" > "$W/nomark.VM2"
is "$("$T" load "$W/nomark.VM2" | head -1 | cut -d' ' -f1-4)" "ok 0 ps1 0" "the same card without the mark (34,603,008 B) is refused"
is "$("$T" is32 "$W/nomark.VM2")" 0 "and is no 32 MB card"
head -c 34603519 "$BL" > "$W/short.VM2"
is "$("$T" load "$W/short.VM2" | head -1 | cut -d' ' -f1-4)" "ok 0 ps1 0" "one byte short: refused"
( cat "$BL"; printf 'x' ) > "$W/long.VM2"
is "$("$T" load "$W/long.VM2" | head -1 | cut -d' ' -f1-4)" "ok 0 ps1 0" "one byte long: refused"
plant() { cp "$BL" "$2"; printf "$3" | dd of="$2" bs=1 seek=$1 conv=notrunc 2> /dev/null; }
plant 34603008 "$W/text.VM2" 'Q'
is "$("$T" load "$W/text.VM2" | head -1 | cut -d' ' -f1-4)" "ok 0 ps1 0" "mark text one letter off: refused"
is "$("$T" is32 "$W/text.VM2")" 0 "and vmc_file_is32 says no (the size alone is not enough)"
plant 34603025 "$W/pages.VM2" '\x02'
is "$("$T" load "$W/pages.VM2" | head -1 | cut -d' ' -f1-4)" "ok 0 ps1 0" "mark pages field wrong: refused"
plant 34603100 "$W/rest.VM2" '\x01'
is "$("$T" load "$W/rest.VM2" | head -1 | cut -d' ' -f1-4)" "ok 0 ps1 0" "a stray byte in the mark's zero part: refused"
cp "$BL" "$W/asps1.VM1"
is "$("$T" load "$W/asps1.VM1" | head -1 | cut -d' ' -f1-6)" "ok 0 ps1 1 big 0" "the file under a PS1 card's ending: refused, and not taken for a 32 MB card"
cat "$W/c8.VM2" "$W/c8.VM2" "$W/c8.VM2" "$W/c8.VM2" > "$W/four.VM2"
is "$("$T" load "$W/four.VM2" | head -1 | cut -d' ' -f1-4)" "ok 0 ps1 0" "four 8 MB cards in one file (34,603,008 B): refused, as before"
( cat "$W/four.VM2"; tail -c 512 "$BL" ) > "$W/four_marked.VM2"
is "$("$T" load "$W/four_marked.VM2" | head -1)" "ok 1 ps1 0 big 1 busy 0 saves 0 free 8134" "(known: the mark on four 8 MB cards reads as the first one; nothing makes such a file)"

echo "== 3. vmc_new32"
D="$W/d"
is "$("$T" new32 "$D" "Prism 32MB Card 1" 1749202366)" "r 0 " "a 32 MB card is made"
is "$(size "$D/Prism 32MB Card 1.VM2")" $SIZE32 "its size"
python3 - "$MK" "$W/want.VM2" <<'EOF'
import sys, importlib.util, datetime
spec = importlib.util.spec_from_file_location("mk", sys.argv[1]); m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
d = datetime.datetime(1970, 1, 1) + datetime.timedelta(seconds=1749202366 + 9 * 3600)
st = bytes([0, d.second, d.minute, d.hour, d.day, d.month, d.year & 255, d.year >> 8])
open(sys.argv[2], "wb").write(m.new_ps2_image(32, st, m.ROOM32) + m.MARK32)
EOF
cmp -s "$D/Prism 32MB Card 1.VM2" "$W/want.VM2" && ok "the file is mk32mb.py's card for that time (Japan's clock, from Python's calendar)" || bad "the file is not mk32mb.py's card for that time"
is "$(ls "$D" | tr '\n' '|')" "Prism 32MB Card 1.VM2|" "nothing else is left in the folder"
before=$(sha "$D/Prism 32MB Card 1.VM2")
is "$("$T" new32 "$D" "prism 32mb card 1" 1800000000)" "r -2 a card of that name is already there" "the same name again is refused"
is "$(sha "$D/Prism 32MB Card 1.VM2")" "$before" "the card that was there is untouched"
is "$("$T" new32 "$D" "bad/name" 1800000000 | cut -c1-4)" "r -1" "a bad name is refused"
is "$( ( trap '' XFSZ; ulimit -f 20000; "$T" new32 "$D" "Too big" 1749202366 ) 2>&1 )" "r -4 the card file could not be written (is the hard disk full?)" "a write that fails part way is refused"
is "$(ls "$D" | wc -l)" 1 "and leaves no half-made file"

echo "== 4. saves in and out, with the owner's 8 MB card"
if [ -f "$OWN/OPL.VM2" ]; then
    cp "$OWN/OPL.VM2" "$W/opl.VM2"; cp "$BL" "$W/big.VM2"
    for s in BASLUS-20946GTA50000 BASLUS-20202CZYTAXI; do
        is "$("$T" copy "$W/bak" "$W/opl.VM2" $s "$W/big.VM2")" "r 0 " "$s copied from the 8 MB card to the 32 MB card"
        "$T" export "$W/opl.VM2" $s "$W/$s.a.psu" > /dev/null; "$T" export "$W/big.VM2" $s "$W/$s.b.psu" > /dev/null
        cmp -s "$W/$s.a.psu" "$W/$s.b.psu" && ok "$s: the same save file out of both cards" || bad "$s: the save changed on the way"
    done
    is "$(size "$W/big.VM2")" $SIZE32 "the 32 MB card's file is still $SIZE32 bytes"
    tail_ok "$W/big.VM2" && ok "its mark is untouched" || bad "its mark changed"
    is "$("$T" load "$W/big.VM2" | head -1 | cut -d' ' -f1-10)" "ok 1 ps1 0 big 1 busy 0 saves 2" "it reads as a 32 MB card with two saves"
    is "$("$T" load "$W/big.VM2" | sed -n 2,3p | sed 's/.* slot //' | tr '\n' ' ')" "2 3 " "the saves took the prepared places 2 and 3 of the main folder"
    is "$(chk "$W/big.VM2" | cut -d'|' -f1)" "  main folder: 128 cluster(s), length 256, 2 save(s) in it, room for 252 more without growing; all below the 8 MB line: YES" "mk32mb.py: the main folder did not grow"
    is "$(chk "$W/big.VM2" | cut -d'|' -f2 | cut -c1-14)" "RESULT: PASS -" "mk32mb.py check passes"
    is "$(size "$W/bak/big.VM2.orig")" $SIZE32 "the backup before the first change has the full size"
    cmp -s "$W/bak/big.VM2.orig" "$BL" && ok "and is the card as it was, mark included" || bad "the first backup is not the card as it was"
    tail_ok "$W/bak/big.VM2.last" && ok "the backup before the latest change carries the mark" || bad "the latest backup lost the mark"
    is "$("$T" copy "$W/bak" "$W/opl.VM2" BASLUS-20946GTA50000 "$W/big.VM2")" "r -1 that card already has this save" "the same save again is refused"
    is "$("$T" delete "$W/bak" "$W/big.VM2" BASLUS-20946GTA50000)" "r 0 " "a save deleted from the 32 MB card"
    tail_ok "$W/big.VM2" && [ "$(size "$W/big.VM2")" = $SIZE32 ] && ok "mark and size stay after the delete" || bad "mark or size changed in the delete"
    is "$(chk "$W/big.VM2" | cut -d'|' -f2 | cut -c1-14)" "RESULT: PASS -" "mk32mb.py check passes after the delete"
    cp "$W/c8.VM2" "$W/small.VM2"
    is "$("$T" copy "$W/bak" "$W/big.VM2" BASLUS-20202CZYTAXI "$W/small.VM2")" "r 0 " "a save copied from the 32 MB card to an 8 MB card"
    "$T" export "$W/small.VM2" BASLUS-20202CZYTAXI "$W/t.c.psu" > /dev/null
    cmp -s "$W/BASLUS-20202CZYTAXI.a.psu" "$W/t.c.psu" && ok "and it is the same save file" || bad "the save changed on the way back"
    is "$(size "$W/small.VM2")" 8650752 "the 8 MB card's file keeps its size"
    is "$("$T" import "$W/bak" "$W/big.VM2" "$W/BASLUS-20946GTA50000.a.psu")" "r 0 " "a .psu file brought into the 32 MB card"
    tail_ok "$W/big.VM2" && ok "the mark stays" || bad "the mark changed in the import"
else
    echo "   (the owner's cards are not on this PC: skipped)"
fi

echo "== 5. the cards from the slim, 2026-12-24 (SOCOM II wrote above the 8 MB line)"
if [ -f "$SLIM/run1/T32A.VM2" ]; then
    A="$SLIM/run1/T32A.VM2"; a0=$(sha "$A")
    is "$("$T" load "$A" | head -1)" "ok 1 ps1 0 big 1 busy 0 saves 2 free 1825" "run1/T32A: two saves, 1825 KB free (mk32mb.py counts 1825 free clusters)"
    is "$("$T" load "$A" | sed -n 3p | cut -d' ' -f3)" "BASCUS-97275SOCOMII" "SOCOM II's save is listed"
    is "$("$T" export "$A" BASCUS-97275SOCOMII "$W/socom.psu")" "r 0 " "its save out as a file (every byte of it lies above the 8 MB line)"
    cp "$BL" "$W/big2.VM2"; cp "$W/c8.VM2" "$W/small2.VM2"
    is "$("$T" copy "$W/bak" "$A" BASCUS-97275SOCOMII "$W/big2.VM2")" "r 0 " "copied to a fresh 32 MB card"
    is "$("$T" copy "$W/bak" "$A" BASCUS-97275SOCOMII "$W/small2.VM2")" "r 0 " "copied to a fresh 8 MB card"
    for c in big2 small2; do
        "$T" export "$W/$c.VM2" BASCUS-97275SOCOMII "$W/socom.$c.psu" > /dev/null
        cmp -s "$W/socom.psu" "$W/socom.$c.psu" && ok "$c: the same save file" || bad "$c: the save changed"
    done
    is "$("$T" copy "$W/bak" "$A" BASLUS-TEST "$W/big2.VM2")" "r 0 " "the 27 MB test save copied 32 MB card to 32 MB card (more than 8192 clusters at once)"
    "$T" export "$A" BASLUS-TEST "$W/f.a.psu" > /dev/null; "$T" export "$W/big2.VM2" BASLUS-TEST "$W/f.b.psu" > /dev/null
    cmp -s "$W/f.a.psu" "$W/f.b.psu" && [ "$(size "$W/f.a.psu")" -gt 27000000 ] && ok "and it is the same 27 MB" || bad "the 27 MB save changed"
    is "$(chk "$W/big2.VM2" | cut -d'|' -f2 | cut -c1-14)" "RESULT: PASS -" "mk32mb.py check passes on the card they went to"
    is "$("$T" copy "$W/bak" "$A" BASLUS-TEST "$W/small2.VM2" | cut -c1-35)" "r -1 not enough room on that card (" "the 27 MB save to an 8 MB card: refused, no room"
    cp "$A" "$W/a.VM2"
    is "$("$T" delete "$W/bak" "$W/a.VM2" BASLUS-TEST)" "r 0 " "the 27 MB save deleted from a copy of the slim's card"
    is "$("$T" load "$W/a.VM2" | head -1)" "ok 1 ps1 0 big 1 busy 0 saves 1 free 29488" "every one of its clusters is free again (1825 + 27648 + 15 for its folder)"
    is "$(chk "$W/a.VM2" | cut -d'|' -f2 | cut -c1-14)" "RESULT: PASS -" "mk32mb.py check passes after it"
    "$T" export "$W/a.VM2" BASCUS-97275SOCOMII "$W/socom.after.psu" > /dev/null
    cmp -s "$W/socom.psu" "$W/socom.after.psu" && ok "SOCOM II's save beside it is untouched" || bad "SOCOM II's save changed when the other was deleted"
    # the 27 MB save as a .psu file: out of a 32 MB card and back into one (until now every .psu over 9 MB was refused)
    cp "$BL" "$W/psuin.VM2"
    is "$("$T" import "$W/bak" "$W/psuin.VM2" "$W/f.a.psu")" "r 0 " "the 27 MB save file comes back into a fresh 32 MB card"
    "$T" export "$W/psuin.VM2" BASLUS-TEST "$W/f.c.psu" > /dev/null
    cmp -s "$W/f.a.psu" "$W/f.c.psu" && ok "and reads back as the same file" || bad "the 27 MB save changed on its way through a .psu file"
    is "$(chk "$W/psuin.VM2" | cut -d'|' -f2 | cut -c1-14)" "RESULT: PASS -" "mk32mb.py check passes on that card"
    cp "$W/c8.VM2" "$W/psu8.VM2"; p8=$(sha "$W/psu8.VM2")
    is "$("$T" import "$W/bak" "$W/psu8.VM2" "$W/f.a.psu" | cut -c1-33)" "r -1 not enough room on that card" "the same file into an 8 MB card: refused, no room"
    is "$(sha "$W/psu8.VM2")" "$p8" "and that card is untouched"
    head -c 34603009 /dev/zero > "$W/toobig.psu"
    is "$("$T" import "$W/bak" "$W/psuin.VM2" "$W/toobig.psu" )" "r -1 not a .psu save file (its size is wrong)" "a .psu file larger than a 32 MB card: refused for its size"
    # a file added to SOCOM II's save where it lies, above the 8 MB line (the route of a network setting written at a start)
    cp "$A" "$W/rw.VM2"
    "$T" files "$W/rw.VM2" BASCUS-97275SOCOMII > "$W/files.before"
    "$T" export "$W/rw.VM2" BASLUS-TEST "$W/f.rw0.psu" > /dev/null
    is "$("$T" addfile "$W/bak" "$W/rw.VM2" BASCUS-97275SOCOMII PRISMTST 3000)" "r 0 " "a 3000-byte file added to SOCOM II's save on a copy of the slim's card"
    "$T" files "$W/rw.VM2" BASCUS-97275SOCOMII > "$W/files.after"
    is "$(tail -n +2 "$W/files.after" | head -n -1 | sha256sum | cut -c1-16)" "$(tail -n +2 "$W/files.before" | sha256sum | cut -c1-16)" "every file it had reads back the same"
    is "$(tail -1 "$W/files.after")" "  PRISMTST 3000 $(python3 -c 'print(sum((k*7+3)&255 for k in range(3000)))')" "and the new file reads back byte for byte"
    is "$(chk "$W/rw.VM2" | cut -d'|' -f2 | cut -c1-14)" "RESULT: PASS -" "mk32mb.py check passes on that card"
    "$T" export "$W/rw.VM2" BASLUS-TEST "$W/f.rw1.psu" > /dev/null
    cmp -s "$W/f.rw0.psu" "$W/f.rw1.psu" && ok "the 27 MB save beside it is untouched" || bad "the 27 MB save changed when a file was added to the other"
    is "$(size "$W/rw.VM2")" "34603520" "size and mark stay"
    is "$("$T" is32 "$W/rw.VM2")" "1" "still a 32 MB card to the app"
    is "$(sha "$A")" "$a0" "the slim's card file itself was never written"
else
    echo "   (the slim's cards are not on this PC: skipped)"
fi

echo "== 6. a card whose mark says a save was being written"
plant 34603031 "$W/busy.VM2" '\x01'
is "$("$T" load "$W/busy.VM2" | head -1)" "ok 1 ps1 0 big 1 busy 1 saves 0 free 32487" "it is read, and known as busy"
b0=$(sha "$W/busy.VM2")
if [ -f "$OWN/OPL.VM2" ]; then
    is "$("$T" copy "$W/bak" "$W/opl.VM2" BASLUS-20202CZYTAXI "$W/busy.VM2" | cut -c1-41)" "r -1 this 32 MB card is marked as not fin" "a copy onto it is refused"
    is "$("$T" import "$W/bak" "$W/busy.VM2" "$W/BASLUS-20202CZYTAXI.a.psu" | cut -c1-41)" "r -1 this 32 MB card is marked as not fin" "a .psu into it is refused"
fi
if [ -f "$SLIM/run1/T32A.VM2" ]; then
    cp "$SLIM/run1/T32A.VM2" "$W/busy2.VM2"; printf '\x01' | dd of="$W/busy2.VM2" bs=1 seek=34603031 conv=notrunc 2> /dev/null; b2=$(sha "$W/busy2.VM2")
    is "$("$T" delete "$W/bak" "$W/busy2.VM2" BASLUS-TEST | cut -c1-41)" "r -1 this 32 MB card is marked as not fin" "a delete from it is refused"
    cp "$BL" "$W/frombusy.VM2"
    is "$("$T" copy "$W/bak" "$W/busy2.VM2" BASCUS-97275SOCOMII "$W/frombusy.VM2")" "r 0 " "a save is still copied OFF it (what the refusal tells the player to do)"
    "$T" export "$W/frombusy.VM2" BASCUS-97275SOCOMII "$W/socom.frombusy.psu" > /dev/null
    cmp -s "$W/socom.psu" "$W/socom.frombusy.psu" && ok "and it is the same save" || bad "the save copied off the marked card changed"
    is "$(sha "$W/busy2.VM2")" "$b2" "and it is untouched"
fi
is "$(sha "$W/busy.VM2")" "$b0" "the busy card is untouched"
[ ! -e "$W/bak/busy.VM2.orig" ] && ok "no backup was written for a change that never began" || bad "a backup was written for a refused change"

echo "== 8. many saves on one card"
if [ -f "$W/BASLUS-20202CZYTAXI.a.psu" ]; then
    # 50 whole saves (each with its icon) on a fresh 32 MB card
    python3 "$HERE/card32_psu.py" copies "$W/BASLUS-20202CZYTAXI.a.psu" "$W/many" 50 BASLUS-20202TX > /dev/null
    cp "$BL" "$W/many32.VM2"
    is "$("$T" importall "$W/bak" "$W/many32.VM2" "$W"/many/*.psu)" "done 50 failed 0 " "50 saves of 363 KB brought into a fresh 32 MB card"
    is "$("$T" load "$W/many32.VM2" count | tail -1)" "listed 50 more 0 with icon data 48" "all 50 are listed (48 until now), the first 48 with their icon"
    is "$("$T" load "$W/many32.VM2" | sed -n 51p | cut -d' ' -f3)" "BASLUS-20202TX0049" "the 50th is there by name"
    is "$("$T" export "$W/many32.VM2" BASLUS-20202TX0049 "$W/many49.psu")" "r 0 " "the 50th goes out as a file"
    cmp -s "$W/many49.psu" "$W/many/BASLUS-20202TX0049.psu" && ok "and is the file that went in" || bad "the 50th save changed"
    is "$("$T" delete "$W/bak" "$W/many32.VM2" BASLUS-20202TX0049)" "r 0 " "the 50th is deleted"
    is "$("$T" load "$W/many32.VM2" count | tail -1)" "listed 49 more 0 with icon data 48" "49 are left"
    is "$(chk "$W/many32.VM2" | cut -d'|' -f2 | cut -c1-14)" "RESULT: PASS -" "mk32mb.py check passes on that card"
    # 258 small saves on an 8 MB card: more than the list holds
    python3 "$HERE/card32_psu.py" tiny "$W/BASLUS-20202CZYTAXI.a.psu" "$W/tiny" 258 TINY > /dev/null
    cp "$W/c8.VM2" "$W/many8.VM2"
    is "$("$T" importall "$W/bak" "$W/many8.VM2" "$W"/tiny/*.psu)" "done 258 failed 0 " "258 small saves brought into a fresh 8 MB card"
    is "$("$T" load "$W/many8.VM2" count | tail -1 | cut -d' ' -f1-4)" "listed 254 more 4" "254 are listed, and the 4 that are not are counted (the screen says \"254 OF 258 SAVES\")"
    cp "$W/c8.VM2" "$W/many8to.VM2"
    is "$("$T" copy "$W/bak" "$W/many8.VM2" TINY0199 "$W/many8to.VM2")" "r 0 " "the 200th is copied to another card"
    "$T" export "$W/many8to.VM2" TINY0199 "$W/tiny199.psu" > /dev/null
    cmp -s "$W/tiny199.psu" "$W/tiny/TINY0199.psu" && ok "and is the file that went in" || bad "the 200th save changed"
    is "$("$T" delete "$W/bak" "$W/many8.VM2" TINY0253)" "r 0 " "the 254th is deleted"
    is "$("$T" load "$W/many8.VM2" count | tail -1 | cut -d' ' -f1-4)" "listed 254 more 3" "and one of the four comes into the list"
    rm -rf "$W/many" "$W/tiny" "$W/bak"/many*.last "$W/bak"/many*.orig
else
    echo "   (no save file from section 4: skipped)"
fi

echo "== 9. a file with a damaged length"
if [ -f "$W/BASLUS-20202CZYTAXI.a.psu" ]; then
    BROKEN="a file of the save is broken on this card"
    for kind in 32 8; do
        [ $kind = 32 ] && cp "$BL" "$W/dmg.VM2" || cp "$W/c8.VM2" "$W/dmg.VM2"
        "$T" import "$W/bak" "$W/dmg.VM2" "$W/BASLUS-20202CZYTAXI.a.psu" > /dev/null
        # 0xFFFFFE00: with the card's 1024-byte clusters the count wraps to 0 (a session). 0x7FFFFC00 with a chain that
        # points at itself: a session's case. 34,000,000 with such a chain: over fcl[]'s 32,768 entries, under a
        # 32 MB card's own bytes, so only the guard in front of chain_list stops it (on an 8 MB card: the length does)
        for case in "0xFFFFFE00 -" "0x7FFFFC00 loop" "34000000 loop"; do
            set -- $case
            python3 "$HERE/card32_damage.py" "$W/dmg.VM2" "$W/dmg2.VM2" BASLUS-20202CZYTAXI "$1" "$2" > /dev/null
            d0=$(sha "$W/dmg2.VM2")
            cp "$BL" "$W/dmgto.VM2"
            is "$("$T" files "$W/dmg2.VM2" BASLUS-20202CZYTAXI | head -1)" "n -1 $BROKEN" "$kind MB card, length $1 $2: the whole-file read refuses"
            is "$("$T" export "$W/dmg2.VM2" BASLUS-20202CZYTAXI "$W/dmg.psu")" "r -1 $BROKEN" "    export refuses"
            is "$("$T" copy "$W/bak" "$W/dmg2.VM2" BASLUS-20202CZYTAXI "$W/dmgto.VM2")" "r -1 $BROKEN" "    copy refuses"
            [ "$(sha "$W/dmg2.VM2")" = "$d0" ] && cmp -s "$W/dmgto.VM2" "$BL" && ok "    both card files stay as they are" || bad "    a card file changed"
        done
        # the save LIST reads icon.sys and the icon whole (vmc.c chain): claude 32mb's run, 12-24: a length within
        # 1,024 bytes of 4 GB made the sum wrap, and listing the card wrote behind a buffer of a few bytes
        for len in 0xFFFFFC00 0xFFFFFFFF 0x7FFFFC00; do
            python3 "$HERE/card32_damage.py" "$W/dmg.VM2" "$W/dmg2.VM2" BASLUS-20202CZYTAXI $len - icon.sys > /dev/null
            is "$("$T" load "$W/dmg2.VM2" | awk 'NR==1{printf "%s %s|", $1, $2} NR==2{print $1}')" "ok 1|BASLUS-20202CZYTAXI" "$kind MB card, icon.sys length $len: the card is listed, the save under its folder name"
            is "$("$T" export "$W/dmg2.VM2" BASLUS-20202CZYTAXI "$W/dmg.psu")" "r -1 $BROKEN" "    and its export refuses"
        done
        # the save's entry count in the main folder: 0x00800001 times 512 wraps to one entry (a session's sweep)
        rf0="$("$T" readfile "$W/dmg.VM2" BASLUS-20202CZYTAXI icon.sys)"
        python3 "$HERE/card32_damage.py" "$W/dmg.VM2" "$W/dmg2.VM2" BASLUS-20202CZYTAXI 0x00800001 - @folder > /dev/null
        is "$("$T" readfile "$W/dmg2.VM2" BASLUS-20202CZYTAXI icon.sys)" "$rf0" "$kind MB card, the folder's count 0x00800001: one file is still read as before (${rf0%% sum*})"
        is "$("$T" readfile "$W/dmg2.VM2" BASLUS-20202CZYTAXI NOSUCH)" "none" "    and a file that is not there is not found, without reading past the folder"
    done
    rm -f "$W"/dmg*.VM2 "$W/dmg.psu" "$W/bak"/dmg*
else
    echo "   (no save file from section 4: skipped)"
fi

echo "== 7. memory: the cards kept"
K="$W/k"; mkdir -p "$K"
for n in 1 2 3 4; do cp "$BL" "$K/Big $n.VM2"; done
for n in 1 2 3 4 5 6 7 8; do cp "$W/c8.VM2" "$K/Small $n.VM2"; done
out=$("$T" keep "$K"); echo "   $out"
is "$(echo "$out" | sed 's/.*32 MB cards read ahead/32 MB cards read ahead/')" "32 MB cards read ahead 0, times more was kept than the rule allows 0" "4 cards of 32 MB and 8 of 8 MB: no 32 MB card is read ahead, and never more held than six 8 MB cards' worth (51,904,512 B), unless only the card on screen and the copy target are left"
big=$(echo "$out" | sed -n 's/.*most bytes \([0-9]*\),.*/\1/p')
[ -n "$big" ] && [ "$big" -le 69207040 ] && ok "the most ever held: $big bytes (two 32 MB cards = 69,207,040)" || bad "more than two 32 MB cards' worth was held: [$out]"
K8="$W/k8"; mkdir -p "$K8"
for n in 1 2 3 4 5 6 7 8 9; do cp "$W/c8.VM2" "$K8/Small $n.VM2"; done
is "$("$T" keep "$K8")" "cards 9 most in memory 6, most bytes 51904512, 32 MB cards read ahead 0, times more was kept than the rule allows 0" "with 8 MB cards only: six kept, as before"
echo "$fail failure(s)"
exit $fail
