#!/bin/sh
# Waypoints in UTM and MGRS: typed (P1 and P2 change the kind), sent from a point's card through TEXT, and opened from
# GO TO with 1 and 2. Needs build/sim. "wplast" prints the last waypoint (latitude, longitude in 1e-5 degree, name),
# "wxlast" the last text on FM, "msgs" the DMR ones, "app" the app open. saved.x[135] is Settings > Coordinates.
sim=${SIM:-build/sim}; fails=0; n=0
tmp=${TMPDIR:-/tmp}/waypoint_grid.$$
mkdir -p "$tmp"
trap 'rm -rf "$tmp"' EXIT
say() { SIM_FLASH=/nonexistent SIM_POKE="v0=0,x254=5,x135=${2:-0}" $sim "$1" "$tmp/s.rgb565" | tr -d '\n'; }
shot() { SIM_FLASH=/nonexistent SIM_POKE="v0=0,x254=5,x135=${2:-0}" $sim "$1" "$tmp/$3" > /dev/null; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
same() { if cmp -s "$tmp/$1" "$tmp/$2"; then echo same; else echo differ; fi; }
T="open:104 down ok"					# Waypoints > Type a position
ROME="gpsat:41.89025,12.49228"				# 33N 291952 4640631, 33T TG 91952 40631
SYD="gpsat:-33.8688,151.2093"				# 56H LH 34368 50948, in the south
WAPP=$(say "open:104 app"); GAPP=$(say "open:217 app"); TAPP=$(say "open:216 app")

# ---- typed ----
check "degrees, as before" "$(say "$T 4 1 * 8 9 0 2 5 ok 1 2 * 4 9 2 2 8 ok wplast")" "4189025,1249228,Point 1|"
check "UTM: the zone where you are stands there already" "$(say "$ROME $T ok 2 9 1 9 5 2 ok 4 6 4 0 6 3 1 ok wplast" 2)" "4189025,1249228,Point 1|"
check "UTM: a zone typed takes its place" "$(say "$SYD $T 3 3 # ok 2 9 1 9 5 2 ok 4 6 4 0 6 3 1 ok wplast" 2)" "4189025,1249228,Point 1|"
check "UTM: the southern half" "$(say "$T 5 6 # ok 3 3 4 3 6 8 ok 6 2 5 0 9 4 8 ok wplast" 2)" "-3386880,15120930,Point 1|"
check "MGRS: zone and square where you are, ten digits" "$(say "$ROME $T ok 9 1 9 5 2 4 0 6 3 1 ok wplast" 3)" "4189025,1249228,Point 1|"
check "MGRS: zone and square typed, like a phone" "$(say "$T 3 3 8 t:1100 8 4 ok 9 1 9 5 2 4 0 6 3 1 ok wplast" 3)" "4189025,1249228,Point 1|"
check "MGRS: the same key goes on to the next letter" "$(say "$T 5 6 4 4 5 5 5 4 4 ok 3 4 3 6 8 5 0 9 4 8 ok wplast" 3)" "-3386880,15120930,Point 1|"
check "MGRS: eight digits are 10 m" "$(say "$ROME $T ok 9 1 9 5 4 0 6 3 ok wplast" 3)" "4189024,1249225,Point 1|"
check "MGRS: four digits are 1 km" "$(say "$ROME $T ok 9 1 4 0 ok wplast" 3)" "4188432,1248104,Point 1|"
check "P2 from degrees: UTM" "$(say "$ROME $T p2 ok 2 9 1 9 5 2 ok 4 6 4 0 6 3 1 ok wplast")" "4189025,1249228,Point 1|"
check "P1 from degrees: MGRS" "$(say "$ROME $T p1 ok 9 1 9 5 2 4 0 6 3 1 ok wplast")" "4189025,1249228,Point 1|"
check "P2 from MGRS: degrees" "$(say "$T p2 4 1 * 5 ok 1 2 * 5 ok wplast" 3)" "4150000,1250000,Point 1|"
check "Back to the step before brings what was typed" "$(say "$ROME $T ok 2 back back ok 9 1 9 5 2 4 0 6 3 1 ok wplast" 3)" "4189025,1249228,Point 1|"
check "then its name" "$(say "$ROME $T ok 9 1 4 0 ok back back back back back back back 2 ok wplast" 3)" "4188432,1248104,A|"

# ---- not positions: nothing is kept ----
check "UTM: no zone" "$(say "$T ok 2 9 1 9 5 2 ok 4 6 4 0 6 3 1 ok wplast" 2)" "none|"
check "UTM: zone 61" "$(say "$T 6 1 ok 2 9 1 9 5 2 ok 4 6 4 0 6 3 1 ok wplast" 2)" "none|"
check "UTM: too far east" "$(say "$T 3 3 ok 9 1 9 5 2 ok 4 6 4 0 6 3 1 ok wplast" 2)" "none|"
check "UTM: north of 84 N" "$(say "$T 3 3 ok 2 9 1 9 5 2 ok 9 9 0 0 0 0 0 ok wplast" 2)" "none|"
check "UTM: no north" "$(say "$T 3 3 ok 2 9 1 9 5 2 ok ok wplast" 2)" "none|"
check "MGRS: a square its zone does not have" "$(say "$T 3 3 8 t:1100 2 t:1100 2 ok 9 1 4 0 ok wplast" 3)" "none|"
check "MGRS: the square not whole" "$(say "$T 3 3 8 ok 9 1 4 0 ok wplast" 3)" "none|"
check "MGRS: an odd count of digits" "$(say "$ROME $T ok 9 1 9 5 2 ok wplast" 3)" "none|"
check "MGRS: two digits" "$(say "$ROME $T ok 9 4 ok wplast" 3)" "none|"

# ---- sent: 1 on a point's card opens TEXT with the line written; it goes out with OK only ----
C="gpsat:41.89025,12.49228 open:104 ok ok"		# a point saved here, its card
check "1 opens TEXT and sends nothing" "$(say "$C 1 app wxlast txst" 3)" "${TAPP}none|0|"
check "FM: OK sends it in MGRS" "$(say "$C 1 ok wxlast" 3)" "WP Point 1 33T TG 91952 40631|"
check "typed, then sent: the same digits" "$(say "$ROME $T ok 9 1 9 5 2 4 0 6 3 1 ok ok 1 ok wxlast" 3)" "WP Point 1 33T TG 91952 40631|"
check "FM: in UTM" "$(say "$C 1 ok wxlast" 2)" "WP Point 1 33N 291952 4640631|"
check "FM: in degrees" "$(say "$C 1 ok wxlast")" "WP Point 1 41.89025 N  12.49228 E|"
check "the longest line goes whole" "$(say "gpsat:-41.89025,-112.49228 open:104 ok 0 back back back back back back back 9 8 7 6 5 4 3 2 9 8 7 6 ok 1 ok wxlast" 1)" "WP WTPMJGDAWTPM 41 53.415 S  112 29.537 W|"
DMR="vfo:446000000 vfomode:1 myid:2220001"
check "DMR: to the talk group in use" "$(say "$DMR $C 1 ok msgs" 3 | sed 's/.*WP/WP/; s/;//')" "WP Point 1 33T TG 91952 40631|"
check "DMR: not as a WaveX text" "$(say "$DMR $C 1 ok wxlast" 3)" "none|"
check "P25: a note, and TEXT stays shut" "$(say "vfo:446000000 vfomode:3 $C 1 app wxlast" 3)" "${WAPP}none|"

# ---- GO TO: 1 its point, 2 the list, Back to GO TO ----
G="$C #"
check "# on the card: GO TO" "$(say "$G app")" "$GAPP"
check "1 opens the waypoint app, Back is GO TO again" "$(say "$G 1 app back app")" "$WAPP$GAPP"
check "2 opens the waypoint app, Back is GO TO again" "$(say "$G 2 app back app")" "$WAPP$GAPP"
check "2, a point, Back, Back: the list, then GO TO" "$(say "$G 2 down down ok back app back app")" "$WAPP$GAPP"
check "opened from TOOLS, Back does not go to GO TO" "$(say "$G open:104 back app")" "$(say "open:215 app")"
check "1 when it goes to an APRS station" "$(say "gps mycall aprsdemo open:207 ok # app 1 app")" "$GAPP$GAPP"
check "1 and 2 with no destination" "$(say "$ROME open:217 down 1 app 2 app")" "$GAPP$GAPP"
shot "$C t:5000" 3 card; shot "$G t:3000 1 t:5000" 3 card1; shot "$G t:5000" 3 goto; shot "$G t:3000 1 back t:5000" 3 goto1; shot "$G t:3000 2 back t:5000" 3 goto2
check "1 shows that waypoint's card" "$(same card card1)" "same"
check "GO TO is as it was after 1 and after 2" "$(same goto goto1) $(same goto goto2)" "same same"
echo "$n checks, $fails failed"
[ "$fails" -eq 0 ]
