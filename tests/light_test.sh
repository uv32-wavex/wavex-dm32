#!/bin/sh
# Flashlight: P2 next colour, P1 previous (white, red, green, amber, blue); the colour stays until power off;
# the APRS+ themes do not recolour the light, and are back after it; any other key ends it. Needs build/sim.
sim=${SIM:-build/sim}; fails=0; n=0
tmp=${TMPDIR:-/tmp}/light_test.$$
mkdir -p "$tmp"
trap 'rm -rf "$tmp"' EXIT
px() {	# centre pixel of the 240x320 RGB565 dump, as 4 hex digits
	python3 - "$1" <<'PY'
import sys
b = open(sys.argv[1], "rb").read()
i = (160 * 240 + 120) * 2
print("%04x" % (b[i] | b[i + 1] << 8))
PY
}
diffs() {	# pixels that differ, but for the black edges the simulator's "theme:" leaves in the first picture
	python3 - "$1" "$2" <<'PY'
import sys
a, b = (open(p, "rb").read() for p in sys.argv[1:3])
print(sum(a[i:i+2] != b[i:i+2] and a[i:i+2] != bytes(2) for i in range(0, len(a), 2)))
PY
}
shot() { SIM_FLASH=/nonexistent $sim "$1" "$tmp/s.rgb565" >/dev/null; px "$tmp/s.rgb565"; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
on_light() {	# centre is still one of the five torch colours
	case "$1" in "$W"|"$R"|"$G"|"$A"|"$B") return 0 ;; esac
	return 1
}
W=ffff; R=f800; G=07e0; A=fde0; B=001f
check "opens white" "$(shot 'open:228')" "$W"
check "P2: red" "$(shot 'open:228 p2')" "$R"
check "P2 again: green" "$(shot 'open:228 p2 p2')" "$G"
check "P2 again: amber" "$(shot 'open:228 p2 p2 p2')" "$A"
check "P2 again: blue" "$(shot 'open:228 p2 p2 p2 p2')" "$B"
check "P2 again: white" "$(shot 'open:228 p2 p2 p2 p2 p2')" "$W"
check "P1 from white: blue" "$(shot 'open:228 p1')" "$B"
check "P1 from blue: amber" "$(shot 'open:228 p1 p1')" "$A"
check "P1 from amber: green" "$(shot 'open:228 p1 p1 p1')" "$G"
check "P1 from green: red" "$(shot 'open:228 p1 p1 p1 p1')" "$R"
check "P1 from red: white" "$(shot 'open:228 p1 p1 p1 p1 p1')" "$W"
check "colour kept after close" "$(shot 'open:228 p2 back open:228')" "$R"
got=$(shot 'open:228 p2 back')
n=$((n+1)); if ! on_light "$got"; then echo "ok   Back leaves the torch"; else echo "FAIL Back leaves the torch: centre still $got"; fails=$((fails+1)); fi
check "OK ends the light" "$(shot 'open:228 p2 ok')" "$(shot 'open:18')"
got=$(shot 'open:228 p2 up')
n=$((n+1)); if ! on_light "$got"; then echo "ok   Up ends the light"; else echo "FAIL Up ends the light: centre still $got"; fails=$((fails+1)); fi
for t in 9 11 12 13 14; do	# the APRS+ themes
	got=; for k in "" "p2" "p2 p2" "p2 p2 p2" "p2 p2 p2 p2"; do got="$got$(shot "theme:$t open:228 $k") "; done
	check "APRS+ theme $t: the five colours as they are" "$got" "$W $R $G $A $B "
	SIM_FLASH=/nonexistent $sim "theme:$t open:18" "$tmp/a.rgb565" >/dev/null
	SIM_FLASH=/nonexistent $sim "theme:$t open:18 open:228 p2 back" "$tmp/b.rgb565" >/dev/null
	check "APRS+ theme $t: back after the light" "$(diffs "$tmp/a.rgb565" "$tmp/b.rgb565")" "0"
done
echo "$n checks, $fails failed"
[ "$fails" -eq 0 ]
