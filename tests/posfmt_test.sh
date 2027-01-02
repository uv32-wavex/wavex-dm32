#!/bin/sh
# The position format (degrees, degrees and minutes, UTM, MGRS; saved.x[135]): Settings > Scan & more > Coordinates and
# # on the GPS page are one choice, and every screen that shows a position follows it. Needs build/sim. "pos" prints the
# GPS position as the screens write it; the screens themselves are compared as pictures.
sim=${SIM:-build/sim}; fails=0; n=0
tmp=${TMPDIR:-/tmp}/posfmt.$$
mkdir -p "$tmp"
trap 'rm -rf "$tmp"' EXIT
P="v0=0,x254=5"
ROW="t:200 open:998 down down down down down ok down down down down down down down down down down"	# Settings > Scan & more > Coordinates
GPS="gps open:217"
say() { SIM_FLASH=/nonexistent SIM_POKE="$P,$2" $sim "$1" "$tmp/s.rgb565" | tr -d '\n'; }
dump() { SIM_FLASH=/nonexistent SIM_DUMP=x135 SIM_POKE="$P,$2" $sim "$1" "$tmp/s.rgb565" | tr -d '\n'; }
shot() { SIM_FLASH=/nonexistent SIM_POKE="$P,x135=$2" $sim "$1" "$tmp/$3$2" > /dev/null; }	# a screen with format $2
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
same() { if cmp -s "$tmp/$1" "$tmp/$2"; then echo same; else echo differ; fi; }

# the choice: one byte, from Settings and from the GPS page
check "a new radio starts on degrees" "$(SIM_FLASH=/nonexistent SIM_DUMP=x135 $sim 't:200' "$tmp/s.rgb565")" "x135=0"
check "Settings: P2 steps to UTM" "$(dump "$ROW p2 p2" x135=0)" "x135=2"
check "Settings: P1 from degrees goes round to MGRS" "$(dump "$ROW p1" x135=0)" "x135=3"
check "Settings: # goes back to degrees" "$(dump "$ROW #" x135=3)" "x135=0"
check "GPS page: # steps on from what Settings chose" "$(dump "$ROW p2 p2 back back $GPS #" x135=0)" "x135=3"
check "Settings: P2 steps on from what the GPS page chose" "$(dump "$GPS # back back $ROW p2" x135=0)" "x135=2"
check "a value from another version reads as degrees" "$(dump "t:200" x135=77)" "x135=0"

# the position in each format, and a place with no grid
check "degrees" "$(say 'gpsat:41.89025,12.49228 pos' x135=0)" "41.89025 N  12.49228 E|"
check "degrees and minutes" "$(say 'gpsat:41.89025,12.49228 pos' x135=1)" "41 53.415 N  012 29.537 E|"
check "UTM" "$(say 'gpsat:41.89025,12.49228 pos' x135=2)" "33N 291952 4640631|"
check "MGRS" "$(say 'gpsat:41.89025,12.49228 pos' x135=3)" "33T TG 91952 40631|"
check "beyond 84 N: degrees" "$(say 'gpsat:85,12.5 pos' x135=3)" "85.00000 N  12.50000 E|"

# the screens
for f in 0 1 2 3; do
	shot "$GPS t:300" $f sat
	shot "$GPS down t:300" $f compass
	shot "gpsat:85,12.5 open:217 down t:300" $f polar
	shot "gpsat:85,12.5 open:217 t:300" $f polarsat
	shot "open:217 t:300" $f nofix
	shot "open:217 down t:300" $f nofixc
	shot "t:200 gps open:104 ok ok t:5000" $f waypoint
	shot "t:200 gps open:104 ok # t:5000" $f goto
done
check "satellite page: UTM is not MGRS" "$(same sat2 sat3)" "differ"
check "satellite page with no fix: degrees, UTM and MGRS each have their rows" "$(same nofix0 nofix1) $(same nofix0 nofix2) $(same nofix2 nofix3)" "same differ differ"
check "satellite page beyond 84 N: latitude and longitude" "$(same polarsat0 polarsat3)" "same"
check "compass with no fix: the same" "$(same nofixc0 nofixc1) $(same nofixc0 nofixc2) $(same nofixc2 nofixc3)" "same differ differ"
check "compass: the locator stays with degrees" "$(same compass0 compass1)" "same"
check "compass: UTM" "$(same compass0 compass2)" "differ"
check "compass: MGRS is not UTM" "$(same compass2 compass3)" "differ"
check "compass beyond 84 N: the locator" "$(same polar0 polar3)" "same"
check "a waypoint's card: degrees and minutes" "$(same waypoint0 waypoint1)" "differ"
check "a waypoint's card: UTM" "$(same waypoint0 waypoint2)" "differ"
check "a waypoint's card: MGRS" "$(same waypoint2 waypoint3)" "differ"
check "GO TO is the same in all four" "$(same goto0 goto1) $(same goto0 goto2) $(same goto0 goto3)" "same same same"
echo "$n checks, $fails failed"
[ "$fails" -eq 0 ]
