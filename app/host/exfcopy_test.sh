#!/bin/bash
# 0.99: PS1 / PSP / PS3 images copied from an exFAT part (src/exfcopy_core.c), run in WSL:
#   bash host/exfcopy_test.sh            (EXFC=<file> builds another exfcopy_core.c: host/exfcopy_mutants.py;
#                                         EXFC_UNIT_ONLY=1 stops after the rules)
# 1. The rules, against a stand-in source and target in memory, every failure planted in turn (exfcopy_test unit).
# 2. Card images made by mkfs.exfat / mkfs.vfat and filled through exfat-fuse (a driver Prism does not own), read by
#    the app's own reader (lr_fs.c, unchanged from lr/tree) and copied into a folder. Judged by the files' own bytes
#    (sha256) and by the card image being bit for bit what it was before the copy.
exec 2>&1
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$HERE/../src"
TREE="$HERE/../../tree/ps2emu_stage2/prism"
CORE="${EXFC:-$SRC/exfcopy_core.c}"
W="${EXFC_W:-/tmp/exfcopy}"
sudo umount "$W/mnt" 2>/dev/null
rm -rf "$W"; mkdir -p "$W/mnt" "$W/stage" "$W/out"
pass=0; fail=0
ok()  { echo "PASS  $1"; pass=$((pass+1)); }
bad() { echo "FAIL  $1"; fail=$((fail+1)); }

gcc -O2 -Wall -Wextra -Werror -I"$SRC" "$HERE/exfcopy_test.c" "$CORE" -o "$W/u" 2> "$W/build_u.txt" || { cat "$W/build_u.txt"; echo "BROKEN: build (unit)"; exit 2; }
"$W/u" unit > "$W/unit.txt"; r=$?
[ $r -eq 0 ] && ok "unit: $(grep -c '^PASS' "$W/unit.txt") rules" || { grep '^FAIL' "$W/unit.txt"; bad "unit: $(grep -c '^FAIL' "$W/unit.txt") rule(s) failed"; }
if [ "${EXFC_UNIT_ONLY:-0}" = 1 ]; then echo "exfcopy: $pass passed, $fail failed"; [ $fail -eq 0 ]; exit; fi

gcc -O2 -Wall -DEXFC_REAL -DPRISM_LR=5 -DPS2GXEMU -DLR_APP -I"$SRC" -I"$SRC/stub" -I"$TREE" "$HERE/exfcopy_test.c" "$CORE" \
    "$TREE/lr_fs.c" "$HERE/fsport_host.c" -o "$W/t" 2> "$W/build.txt" || { cat "$W/build.txt"; echo "BROKEN: build (reader)"; exit 2; }
T="$W/t"; S="$W/stage"

LOOP=""
mnt()  { LOOP=$(sudo losetup -f --show -o $(( $2 * 512 )) --sizelimit $(( $3 * 512 )) "$1") && sudo mount.exfat-fuse "$LOOP" "$W/mnt" -o allow_other >/dev/null 2>&1; }
mntf() { LOOP=$(sudo losetup -f --show -o $(( $2 * 512 )) --sizelimit $(( $3 * 512 )) "$1") && sudo mount -t vfat "$LOOP" "$W/mnt"; }
umnt() { sudo umount "$W/mnt"; sudo losetup -d "$LOOP"; LOOP=""; }
put()  { sudo mkdir -p "$W/mnt/$(dirname "$2")"; sudo cp "$1" "$W/mnt/$2"; }
rnd()  { head -c "$2" /dev/urandom > "$1"; }
sha()  { sha256sum < "$1" | cut -c1-64; }

rnd "$S/ps3.iso" $((5*1048576+2048)); rnd "$S/ps3_other.iso" $((1048576))
rnd "$S/psp.iso" $((2*1048576+777));  rnd "$S/psp.png" 40000
rnd "$S/t1.bin" $((3*1048576+2352));  rnd "$S/t2.bin" $((1048576+1)); rnd "$S/t3.bin" 2352
rnd "$S/fill.bin" $((6*1048576));     rnd "$S/frag.iso" $((9*1048576+4096))
printf 'FILE "Multi (Track 1).bin" BINARY\r\n  TRACK 01 MODE2/2352\r\n    INDEX 01 00:00:00\r\nFILE "Multi (Track 2).bin" BINARY\r\n  TRACK 02 AUDIO\r\n    INDEX 01 00:00:00\r\nFILE "Multi (Track 3).bin" BINARY\r\n  TRACK 03 AUDIO\r\n    INDEX 01 00:00:00\r\nFILE "Multi (Track 4).bin" BINARY\r\n' > "$S/multi.cue"

# ---- card A: as a Prism card, a FAT32 part first and an exFAT part after it ----
A="$W/a.img"
truncate -s 128M "$A"; printf 'start=2048, size=81920, type=c\nstart=83968, type=7\n' | sfdisk -q "$A" > /dev/null
P2=$(( 128*2048 - 83968 ))
L=$(sudo losetup -f --show -o $((2048*512)) --sizelimit $((81920*512)) "$A"); sudo mkfs.vfat -F 32 "$L" > /dev/null; sudo losetup -d "$L"
L=$(sudo losetup -f --show -o $((83968*512)) --sizelimit $((P2*512)) "$A"); sudo mkfs.exfat -c 32K -L PRISMX "$L" > /dev/null; sudo losetup -d "$L"
mntf "$A" 2048 81920 || { echo "BROKEN: FAT32 mount"; exit 2; }
put "$S/ps3_other.iso" "PS3ISO/Borderlands.iso"		# another file of the same name on the FAT32 part
umnt
mnt "$A" 83968 $P2 || { echo "BROKEN: exFAT mount"; exit 2; }
put "$S/fill.bin" "PS3ISO/fill1.bin"
put "$S/ps3.iso"  "PS3ISO/Borderlands.iso"
put "$S/fill.bin" "PS3ISO/fill2.bin"
sudo rm "$W/mnt/PS3ISO/fill1.bin"
put "$S/frag.iso" "PS3ISO/In Pieces.iso"			# larger than the hole: it lies in more than one run
put "$S/psp.iso"  "PSPISO/Lumines.iso"
put "$S/psp.png"  "PSPISO/LUMINES.PNG"
put "$S/t1.bin"   "PSXISO/Multi (Track 1).bin"
put "$S/multi.cue" "PSXISO/Multi (Track 1).cue"
put "$S/t2.bin"   "PSXISO/Multi (Track 2).bin"
put "$S/t3.bin"   "PSXISO/Multi (Track 3).bin"
put "$S/t3.bin"   "PSXISO/Not Named.bin"
umnt
A0=$(sha "$A")

O="$W/out"
run() { "$T" copy "$1" "$2" "$3" "$4" 2> "$W/log.txt"; }

mkdir -p "$O/PS3ISO" "$O/PSPISO" "$O/PSXISO"
x=$(run "$A" 3 "/dev_sd/PS3ISO/Borderlands.iso" "$O/PS3ISO"); r=$?
[ $r -eq 0 ] && [ "$(sha "$O/PS3ISO/Borderlands.iso")" = "$(sha "$S/ps3.iso")" ] && [ "$(ls "$O/PS3ISO" | wc -l)" -eq 1 ] \
	&& ok "card A, PS3: the image on the exFAT part copied byte for byte (not the other file of that name on the FAT32 part), one file made" \
	|| bad "card A, PS3: $x"
x=$(run "$A" 3 "/dev_sd/PS3ISO/In Pieces.iso" "$O/PS3ISO"); r=$?
[ $r -eq 0 ] && [ "$(sha "$O/PS3ISO/In Pieces.iso")" = "$(sha "$S/frag.iso")" ] && ok "card A, PS3: an image that lies in pieces on the card copied byte for byte" || bad "card A, PS3 in pieces: $x"
x=$(run "$A" 3 "/dev_sd/PS3ISO/Borderlands.iso" "$O/PS3ISO"); r=$?
[ "$x" = "rc 2 files 1 total $(stat -c %s "$S/ps3.iso") done 0 missing 0" ] && [ "$(sha "$O/PS3ISO/Borderlands.iso")" = "$(sha "$S/ps3.iso")" ] \
	&& ok "card A, PS3 again: already there, nothing written" || bad "card A, PS3 again: $x"
x=$(run "$A" 2 "/dev_sd/PSPISO/Lumines.iso" "$O/PSPISO"); r=$?
[ $r -eq 0 ] && [ "$(sha "$O/PSPISO/Lumines.iso")" = "$(sha "$S/psp.iso")" ] && [ "$(sha "$O/PSPISO/Lumines.png")" = "$(sha "$S/psp.png")" ] && [ "$(ls "$O/PSPISO" | wc -l)" -eq 2 ] \
	&& ok "card A, PSP: the image and its picture (named in capitals on the card) byte for byte" || bad "card A, PSP: $x"
x=$(run "$A" 1 "/dev_sd/PSXISO/Multi (Track 1).bin" "$O/PSXISO"); r=$?
[ $r -eq 0 ] && [ "$(sha "$O/PSXISO/Multi (Track 1).bin")" = "$(sha "$S/t1.bin")" ] && [ "$(sha "$O/PSXISO/Multi (Track 1).cue")" = "$(sha "$S/multi.cue")" ] \
	&& [ "$(sha "$O/PSXISO/Multi (Track 2).bin")" = "$(sha "$S/t2.bin")" ] && [ "$(sha "$O/PSXISO/Multi (Track 3).bin")" = "$(sha "$S/t3.bin")" ] \
	&& [ "$(ls "$O/PSXISO" | wc -l)" -eq 4 ] && echo "$x" | grep -q "files 4 .* missing 1$" \
	&& ok "card A, PS1: the image, its .cue and the two tracks it names that are there, byte for byte; the fourth is reported missing; the file the .cue does not name is not copied" \
	|| bad "card A, PS1: $x / $(ls "$O/PSXISO")"
x=$(run "$A" 1 "/dev_sd/PSXISO/Not Named.bin" "$W/nowhere"); r=$?
[ "$x" = "rc -10 files 1 total 2352 done 0 missing 0" ] && [ ! -e "$W/nowhere" ] && ok "a target folder that is not there: stopped, nothing made" || bad "no target folder: $x"
x=$(run "$A" 3 "/dev_sd/PS3ISO/Nothing.iso" "$O/PS3ISO"); r=$?
echo "$x" | grep -q "^rc -2 " && ok "a game that is not on the card: refused" || bad "missing game: $x"
[ -z "$(find "$O" -name '*.part')" ] && ok "no .part file left anywhere on the target" || bad ".part files: $(find "$O" -name '*.part')"
[ "$(sha "$A")" = "$A0" ] && ok "card A is bit for bit what it was before the seven copies" || bad "card A changed"

# ---- drive B: exFAT on the whole device, as a USB drive without a partition table ----
B="$W/b.img"
truncate -s 48M "$B"; mkfs.exfat -c 32K -L FLASH "$B" > /dev/null
mnt "$B" 0 $((48*2048)) || { echo "BROKEN: exFAT mount B"; exit 2; }
put "$S/psp.iso" "pspiso/Small Letters.ISO"
put "$S/t1.bin"  "PSXISO/Solo.bin"
umnt
B0=$(sha "$B"); mkdir -p "$W/outb/PSPISO" "$W/outb/PSXISO"
x=$(run "$B" 2 "/dev_usb003/PSPISO/Small Letters.ISO" "$W/outb/PSPISO"); r=$?
[ $r -eq 0 ] && [ "$(sha "$W/outb/PSPISO/Small Letters.ISO")" = "$(sha "$S/psp.iso")" ] && ok "drive B (no partition table), PSP: from a folder named in small letters, byte for byte" || bad "drive B, PSP: $x"
x=$(run "$B" 1 "/dev_usb003/PSXISO/Solo.bin" "$W/outb/PSXISO"); r=$?
[ $r -eq 0 ] && [ "$(sha "$W/outb/PSXISO/Solo.bin")" = "$(sha "$S/t1.bin")" ] && [ "$(ls "$W/outb/PSXISO" | wc -l)" -eq 1 ] && ok "drive B, PS1 without a .cue: the image alone, byte for byte" || bad "drive B, PS1: $x"
[ "$(sha "$B")" = "$B0" ] && ok "drive B is bit for bit what it was" || bad "drive B changed"

echo "exfcopy: $pass passed, $fail failed"
[ $fail -eq 0 ]
