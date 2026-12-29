#!/bin/sh
# The red LED while a packet goes out (needs build/sim): an APRS message, a beacon and a KISS frame hold the main loop
# until they are sent, so it is set around them. "pktled": packets sent with it on / off, and the LED after them.
sim=${SIM:-build/sim}; fails=0; n=0
tmp=$(mktemp -d); trap 'rm -r "$tmp"' EXIT
run() { SIM_FLASH=/nonexistent "$sim" "quiet mycall $1" "$tmp/s" | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
MSG="open:207 t:300 1 t:200 p2 * 2 ok ok t:3000"	# APRS, Messages: a canned one to A, sent
check "a message: red while it goes out, off after" "$(run "ledmode:1 $MSG pktled")" "1/0,0|"
check "a beacon" "$(run "ledmode:1 gps open:207 t:300 pktled p2 t:300 pktled")" "0/0,0|1/0,0|"
check "a KISS frame" "$(run "ledmode:1 vfo:146520000 t:300 kissraw pktled")" "1|1/0,0|"
check "every LED setting but Off" "$(run "ledmode:2 $MSG pktled")$(run "ledmode:3 $MSG pktled")" "1/0,0|1/0,0|"
check "LED Off: sent, and it stays dark" "$(run "ledmode:0 $MSG pktled")" "0/1,0|"
check "outside the transmit bands: nothing sent, LED off" "$(run "ledmode:1 vfo:162400000 t:300 kissraw pktled")" "0|0/0,0|"
echo "pktled_test: $n checks, $fails failed"; exit $((fails > 0))
