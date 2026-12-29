#!/bin/bash
# Prism on non-BC consoles: launch.c, 0.87's against the new one, on the same stand-in console (ne_launch_test.c).
#   MSYS_NO_PATHCONV=1 wsl -d PSBBN -- bash "/path/to/PS3 software/lr/app_ne/host/ne_launch_test.sh" [SRC_DIR]
# 1. both builds' BC event lists must be IDENTICAL (and non-trivial: every case ran)
# 2. the new build's netemu starts (ne): PASS
# SRC_DIR (default ../src) lets a mutant tree be tested.
set -o pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
NEW="${1:-$HERE/../src}"
BASE="${BASE:-$HERE/../backup_2026-12-16_pre_usbcopy/src}"	# 12-16: 0.95.2 (was 0.87, whose copy is in lr/app_ne/base_087)
B="$HOME/prism_ne_host/launch"
mkdir -p "$B"
build() {   # $1 tag, $2 src dir, extra .c files after
  local tag="$1" src="$2"; shift 2
  sed 's/"mftb %0"/"xor %0,%0"/' "$src/launch.c" > "$B/launch_$tag.c"
  gcc -O1 -Wall -Wno-format-truncation -Wno-unused-result -Dfopen=fake_fopen -I"$HERE/stub_sysfs" -I"$HERE/stub_ne" -I"$HERE/stub" -I"$src" \
      "$HERE/ne_launch_test.c" "$B/launch_$tag.c" "$@" -o "$B/ne_launch_$tag" 2> "$B/build_$tag.txt" || { cat "$B/build_$tag.txt"; echo "BROKEN build $tag"; exit 3; }
}
GS_STUB=(); [ -f "$NEW/gamesetio.h" ] && GS_STUB=("$HERE/gs_stub_launch.c")	# 0.97 test 4: the per-game file stand-in
[ -f "$NEW/nsrc_core.c" ] && GS_STUB+=("$NEW/nsrc_core.c" "$HERE/ng_stub_launch.c")	# 0.97 test 9: Network games
[ -f "$NEW/usbhs.c" ] && GS_STUB+=("$NEW/usbhs.c")	# 0.97 test 13: USB 2.0 setting (file absent on the PC: off)
OWN=0; grep -q "launch_own" "$NEW/launch.h" && { OWN=1; GS_STUB+=(-DHAVE_LAUNCH_OWN); }	# 0.98 final5: launch_own against launch_prepare (own())
build base "$BASE" "$BASE/ne_cfg.c" "$BASE/ne_gate.c" "$BASE/usbps2.c"
build new "$NEW" "$NEW/ne_cfg.c" "$NEW/ne_gate.c" "$NEW/usbps2.c" "$NEW/ps2parts.c" "${GS_STUB[@]}"	# 0.97 test 4
"$B/ne_launch_base" bc > "$B/bc_base.txt" || { echo "BROKEN base run"; exit 3; }
"$B/ne_launch_new" bc > "$B/bc_new.txt" || { echo "BROKEN new run"; exit 3; }
cases=$(grep -c "^== " "$B/bc_base.txt")
events=$(grep -c "^  " "$B/bc_base.txt")
rc=0
if diff -u "$B/bc_base.txt" "$B/bc_new.txt" > "$B/bc_diff.txt"; then
  echo "PASS BC differential: $cases starts on 7 BC configurations, $events lines, identical to 0.95.2's launch.c"
else
  echo "FAIL BC differential: the new launch.c differs from 0.95.2's on a BC console:"; head -40 "$B/bc_diff.txt"; rc=1
fi
[ "$cases" = 70 ] || { echo "FAIL BC differential ran $cases cases, want 70"; rc=1; }
"$B/ne_launch_new" ne | tee "$B/ne_new.txt"; [ "${PIPESTATUS[0]}" = 0 ] || rc=1
[ "$OWN" = 1 ] && ! grep -q "^ne_launch with own: [0-9]* checks, 0 failed$" "$B/ne_new.txt" && { echo "FAIL launch.h has launch_own but its matrix did not run clean"; rc=1; }
# 0.99: launch.c with the patch and the config calls built in (stand-ins for both in ne_launch_test.c): where they sit
# in a start and what launch.c does with their answers. Then planted faults: each must fail the "apply" cases.
if grep -q "cfg_place_launch_file" "$NEW/launch.c"; then
  apply_build() {   # $1 tag, $2 launch.c
    sed 's/"mftb %0"/"xor %0,%0"/' "$2" > "$B/launch_$1.c"
    gcc -O1 -Wall -Wno-format-truncation -Wno-unused-result -Dfopen=fake_fopen -DAPPLY_BUILD -DPRISM_PATCH_APPLY=1 -DPRISM_CONFIG_APPLY=1 -DPRISM_NE_LAGFIX=1 \
        -I"$HERE/stub_sysfs" -I"$HERE/stub_ne" -I"$HERE/stub" -I"$NEW" "$HERE/ne_launch_test.c" "$B/launch_$1.c" \
        "$NEW/ne_cfg.c" "$NEW/ne_gate.c" "$NEW/usbps2.c" "$NEW/ps2parts.c" "${GS_STUB[@]}" -o "$B/ne_launch_$1" 2> "$B/build_$1.txt"
  }
  apply_build apply "$NEW/launch.c" || { cat "$B/build_apply.txt"; echo "BROKEN build apply"; exit 3; }
  "$B/ne_launch_apply" apply | tee "$B/apply.txt"; [ "${PIPESTATUS[0]}" = 0 ] || rc=1
  grep -q "^ne_launch apply: [0-9]* checks, 0 failed$" "$B/apply.txt" || { echo "FAIL the apply cases did not run clean"; rc=1; }
  "$B/ne_launch_apply" ne | tail -1 | grep -q ", 0 failed$" || { echo "FAIL the netemu starts differ with the two calls built in"; rc=1; }
  # a planted fault only counts when the unchanged code passes: otherwise every one of them "fails" for no reason
  grep -q "^ne_launch apply: [0-9]* checks, 0 failed$" "$B/apply.txt" || { echo "FAIL no faults planted: the unchanged apply cases fail"; echo "ne_launch_test exit 1"; exit 1; }
  miss=0; planted=0
  plant() {   # name, old text, new text (python, exactly one place); a second old / new pair moves a piece of code
    planted=$((planted + 1))
    python3 - "$NEW/launch.c" "$B/launch_m.c" "${@:2}" <<'PY'
import sys
s = open(sys.argv[1], newline="").read(); a = sys.argv[3:]
for o, n in zip(a[0::2], a[1::2]):
    if s.count(o) != 1: sys.exit(7)
    s = s.replace(o, n)
open(sys.argv[2], "w", newline="").write(s)
PY
    [ $? = 0 ] || { echo "NOT PLANTED  $1"; miss=$((miss + 1)); return; }
    apply_build mut "$B/launch_m.c" || { echo "did not build  $1"; miss=$((miss + 1)); return; }
    if "$B/ne_launch_mut" apply > /dev/null 2>&1; then echo "NOT CAUGHT   $1"; miss=$((miss + 1)); else echo "caught       $1"; fi
  }
  plant "a stale config does not stop the start" "cfg_apply_on()) == CP_E_STALE)" "cfg_apply_on()) == -99)"
  plant "every failure of the config call stops the start" "cfg_apply_on()) == CP_E_STALE)" "cfg_apply_on()) < 0)"
  plant "the setting is not passed on" "cfg_place_launch_file(g, l.mounted, cfg_apply_on())" "cfg_place_launch_file(g, l.mounted, 1)"
  plant "the config goes beside the game's own path, also for a USB game" "cfg_place_launch_file(g, l.mounted, cfg_apply_on())" "cfg_place_launch_file(g, g->path, cfg_apply_on())"
  plant "any answer of the cheats call writes the line" "l.cheats = cht_build_launch_file(g) == 1;" "l.cheats = cht_build_launch_file(g) != 0;"
  plant "an answer above 1 of the cheats call writes the line" "l.cheats = cht_build_launch_file(g) == 1;" "l.cheats = cht_build_launch_file(g) >= 1;"
  plant "the delay question is never asked" "l.fix = lag_for(g);" "l.fix = 0;"
  plant "every start gets the delay line" "l.fix = lag_for(g);" "l.fix = 3;"
  plant "the delay answer goes into the picture size" "l.fix = lag_for(g);" "l.video = lag_for(g);"
  plant "the delay question is asked twice" "l.fix = lag_for(g);" "l.fix = lag_for(g); l.fix = lag_for(g);"
  plant "the stopped start leaves its start file" "		sysFsUnlink(NE_CFG_FILE);
		snprintf(why, why_n, \"an earlier game's config" "		snprintf(why, why_n, \"an earlier game's config"
  plant "the stopped start has no words" "snprintf(why, why_n, \"an earlier game's config could not be removed: delete %s.CONFIG by FTP or with a file manager\", l.mounted);" "why[0] = 0;"
  plant "the stopped start names the game's file, not the one beside the launcher image" "by FTP or with a file manager\", l.mounted);" "by FTP or with a file manager\", g->path);"
  plant "a server game's config goes beside the server's path" "l.mounted = usb || net ? NE_CARRIER : g->path;" "l.mounted = usb ? NE_CARRIER : g->path;"
  plant "the cheats call is made a second time, after the start file is written" "	sysFsUnlink(NE_BENCH_MARK);" "	{ int cht_build_launch_file(const game_t *g); cht_build_launch_file(g); }
	sysFsUnlink(NE_BENCH_MARK);"
  plant "the config call is made a second time, after the mount" "	if (ne_direct_ready())
	{
		/* 12-03 (Bananafuzzbuddy: no XMB" "	cfg_place_launch_file(g, l.mounted, cfg_apply_on());
	if (ne_direct_ready())
	{
		/* 12-03 (Bananafuzzbuddy: no XMB"
  # the call moved behind the mount (two places: taken out where it stands, put in after the mount)
  plant "the config call comes after the mount" "	if (cfg_place_launch_file(g, l.mounted, cfg_apply_on()) == CP_E_STALE)
	{" "	if (0)
	{" "	r = mount(l.mounted, why, why_n);
	if (r)
	{
		sysFsUnlink(NE_CFG_FILE);
		return r;
	}" "	r = mount(l.mounted, why, why_n);
	if (r)
	{
		sysFsUnlink(NE_CFG_FILE);
		return r;
	}
	if (cfg_place_launch_file(g, l.mounted, cfg_apply_on()) == CP_E_STALE)
	{
		sysFsUnlink(NE_CFG_FILE);
		return -65;
	}"
  echo "ne_launch apply planted: $planted, not caught: $miss"
  [ "$miss" = 0 ] || rc=1
fi
echo "ne_launch_test exit $rc"
exit $rc
