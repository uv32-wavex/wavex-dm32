#!/bin/sh
# Your canned APRS messages (GitHub #280) in the APRS app (needs build/sim): P1 / P2 under Messages. "aprscomp" prints the
# message being written, "to:text". SIM_CANNED: the sector as the PC writes it.
sim=${SIM:-build/sim}; fails=0; n=0
tmp=$(mktemp -d); trap 'rm -r "$tmp"' EXIT
python3 - "$tmp/c.bin" <<'PY'
import sys
l = [('OTA', 'CQ'), ('EMAIL-2', 'me@example.com hi'), ('', 'QRT, 73'), ('', ' QTH '), ('', 'x' * 67)]
b = bytearray(b'\xFF' * 4096); b[0:16] = b'WXQT' + bytes([len(l), 1, 80]) + bytes(9)
for i, (to, t) in enumerate(l): b[16 + 80 * i:96 + 80 * i] = to.encode().ljust(10, b'\0') + t.encode().ljust(70, b'\0')
open(sys.argv[1], 'wb').write(b)
PY
M="quiet mycall open:207 t:300 1 t:200"		# APRS, Messages
run() { SIM_FLASH=/nonexistent SIM_CANNED="$C" "$sim" "$M $1" "$tmp/s" | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
C=/nonexistent
check "no list: WaveX's own, P2 forwards, P1 back" "$(run "p2 aprscomp p2 aprscomp p1 aprscomp p1 aprscomp")" ":QSL|:73|:QSL|:ALL GOOD|"
check "P1 first: the last one" "$(run "p1 aprscomp")" ":ALL GOOD|"
C="$tmp/c.bin"
check "yours: the recipient is filled in with the text" "$(run "p2 aprscomp p2 aprscomp")" "OTA:CQ|EMAIL-2:me@example.com hi|"
check "one without a recipient after one with: not to the last one's" "$(run "p2 p2 p2 aprscomp")" ":QRT, 73|"
TO="* 2 ok"					# the recipient typed: A
check "who was chosen before comes back" "$(run "$TO p2 aprscomp p2 p2 aprscomp")" "OTA:CQ|A:QRT, 73|"
check "a recipient typed after a canned one stays" "$(run "p2 p2 * # # # # # # # 2 ok p2 aprscomp")" "A:QRT, 73|"
check "round the end, and the longest" "$(run "p1 aprscomp p2 aprscomp")" ":$(printf 'x%.0s' $(seq 67))|OTA:CQ|"
check "it can be changed before sending" "$(run "p2 p2 p2 # # 2 aprscomp")" ":QRT, A|"
check "spaces at its start and end are kept, typing goes on after them" "$(run "p1 p1 aprscomp 2 aprscomp")" ": QTH |: QTH A|"
# P1 / P2 with something typed: added at its end, the next press swaps only that; typing or deleting keeps it
python3 - "$tmp/o.bin" <<'PY'
import sys
l = [('OTA', '@  '), ('', ' good luck with your op'), ('EMAIL-2', ' 73'), ('', 'y' * 60)]
b = bytearray(b'\xFF' * 4096); b[0:16] = b'WXQT' + bytes([len(l), 1, 80]) + bytes(9)
for i, (to, t) in enumerate(l): b[16 + 80 * i:96 + 80 * i] = to.encode().ljust(10, b'\0') + t.encode().ljust(70, b'\0')
open(sys.argv[1], 'wb').write(b)
PY
C="$tmp/o.bin"; W=t:1300			# (W: past the keys' multi-tap, which stands still while a pop-up shows)
M="$M t:4000"
CALL="8 0 0 2 $W 2 2 2 $W 2 5 5 5 $W 5 5 5"	# T0ACALL
check "a canned one, a call typed, the next one after it; still to the first one's" "$(run "p2 aprscomp $CALL aprscomp p2 p2 aprscomp")" "OTA:@  |OTA:@  T0ACALL|OTA:@  T0ACALL good luck with your op|"
check "again: only what was added changes, both ways, one too long passed over" "$(run "p2 $CALL p2 p2 p2 aprscomp p1 aprscomp p2 p2 aprscomp")" "OTA:@  T0ACALL 73|OTA:@  T0ACALL good luck with your op|OTA:@  T0ACALL@  |"
check "typed text first, and then more after what was added" "$(run "2 p2 aprscomp 3 aprscomp p2 p2 aprscomp")" "OTA:A@  |OTA:A@  D|OTA:A@  D good luck with your op|"
check "deleting keeps the rest: the next goes after it" "$(run "2 p2 p2 # # # aprscomp p2 p2 p2 aprscomp")" ":A good luck with your|EMAIL-2:A good luck with your 73|"
check "nobody chosen: the added one's recipient, not a later one's without" "$(run "2 p2 aprscomp p2 aprscomp p2 aprscomp")" "OTA:A@  |:A good luck with your op|EMAIL-2:A 73|"
check "somebody chosen: kept whatever is added" "$(run "$TO 2 p2 aprscomp p2 p2 aprscomp")" "A:A@  |A:A 73|"
check "a recipient changed in between: kept, the added one still swapped" "$(run "2 p2 * # # # 2 ok p2 aprscomp p2 aprscomp")" "A:A good luck with your op|A:A 73|"
check "all deleted: from the start again" "$(run "2 p2 p2 # # # # # # # # # # # # # # # # # # # # # # # # p2 aprscomp")" "OTA:@  |"
check "sent: the next starts a new message" "$(run "p2 2 p2 p2 ok t:300 aprslist aprscomp p2 aprscomp")" "@  A good luck with your op|OTA:|OTA:@  |"
# where you were in the list isn't remembered: the same message is always the same number of presses away
check "after typing: P2 from the first, P1 from the last" "$(run "2 p2 p2 p2 3 aprscomp p2 aprscomp")$(run "* 2 ok 2 p2 p2 3 p1 aprscomp")" "EMAIL-2:A 73D|EMAIL-2:A 73D@  |A:A good luck with your opD 73|"	# (the last one is too long there)
check "after deleting, and after sending: from the first" "$(run "2 p2 p2 # p2 aprscomp")$(run "2 p2 p2 p2 ok t:300 p2 p2 aprscomp")" "OTA:A good luck with your o@  |: good luck with your op|"
LONG="p1"; for i in 1 2 3 4 5 6 7; do LONG="$LONG 2 $W"; done	# 60 + 7: full
check "no room for any: nothing changes" "$(run "$LONG p2 aprscomp p1 aprscomp")" ":$(printf 'y%.0s' $(seq 60))AAAAAAA|:$(printf 'y%.0s' $(seq 60))AAAAAAA|"
C="$tmp/c.bin"
# # pressed: the last character; held 0.8 s: the whole message
check "# held: all of it, who it goes to stays; then P2 from the first" "$(run "p2 p2 2 hold:# aprscomp p2 aprscomp")$(run "$TO 2 $W 2 hold:# aprscomp 2 aprscomp")" "EMAIL-2:|OTA:CQ|A:|A:A|"
check "# pressed: one character each time" "$(run "p2 2 tap:# aprscomp tap:# aprscomp")" "OTA:CQ|OTA:C|"
check "# held with nothing typed, or let go and * held: nothing else happens" "$(run "$TO hold:# aprscomp")$(run "gps p2 2 tap:# hold:* t:300 fmtx aprscomp")" "A:|1|OTA:CQ|"
# * pressed: who to write to; held 0.8 s: a position beacon (one FM transmission), what is typed stays
check "* held: one beacon, still in Messages with the text" "$(run "gps p2 fmtx hold:* t:300 fmtx aprscomp t:6000 2 aprscomp")" "0|1|OTA:CQ|OTA:CQA|"
check "* pressed: the recipient, no beacon" "$(run "gps p2 tap:* t:200 # # # 2 ok fmtx aprscomp")" "0|A:CQ|"
check "* held without a GPS fix: nothing sent" "$(run "p2 hold:* t:300 fmtx aprscomp")" "0|OTA:CQ|"
check "* held twice: two" "$(run "gps hold:* t:6000 hold:* t:300 fmtx")" "2|"
O="p2 # # 2 ok t:300"				# a message (A) sent to OTA
check "a beacon sent is in the list" "$(run "gps $O hold:* t:6000 aprslist")" "A,@|"
check "one that couldn't go isn't" "$(run "$O hold:* t:6000 aprslist")" "A|"
check "the last three are kept, the message stays" "$(run "gps $O hold:* t:6000 hold:* t:6000 hold:* t:6000 hold:* t:6000 aprslist")" "A,@,@,@|"
check "Up / Down (who to) pass over a beacon" "$(run "gps $O hold:* t:6000 tap:* t:100 # # # ok down aprscomp")" "OTA:|"
echo "canned_test: $n checks, $fails failed"; exit $((fails > 0))
