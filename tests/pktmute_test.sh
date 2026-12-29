#!/bin/sh
# APRS setup's Packet sound (needs build/sim): On, Off in app, Off. "air:" plays signals on the APRS frequency through the
# receiver's loop and prints "<ms heard>/<ms on the air>" for each, then the packets read.
sim=${SIM:-build/sim}; fails=0; n=0
tmp=$(mktemp -d); trap 'rm -r "$tmp"' EXIT
run() { SIM_FLASH=/nonexistent "$sim" "quiet mycall $1" "$tmp/s" | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
CH="vfo:144390000 t:500"; APP="open:207 t:500"
P="air:p air:z air:n"				# preambles: flags, zeros, nearly none
check "On: packets heard, in the app and out" "$(run "pktsound:0 $CH $P")$(run "pktsound:0 $APP air:p")" "770/780 1 read|790/800 1 read|520/530 1 read|770/780 1 read|"
check "Off: not a moment of any, all read" "$(run "pktsound:1 $CH $P")" "0/780 1 read|0/800 1 read|0/530 1 read|"
check "Off, in the app: the same" "$(run "pktsound:1 $APP $P")" "0/780 1 read|0/800 1 read|0/530 1 read|"
check "Off in app, the app open: the same" "$(run "pktsound:2 $APP $P")" "0/780 1 read|0/800 1 read|0/530 1 read|"
check "Off in app, the app closed: audio untouched" "$(run "pktsound:2 $CH $P")" "770/780 1 read|790/800 1 read|520/530 1 read|"
check "a digipeater's copy 0.1 s after, or with no gap: silent" "$(run "pktsound:1 $CH air:p,g100,p air:p,p")" "0/780 0/780 1 read|0/780 0/780 1 read|"
check "a carrier for 0.3 s before the packet: silent" "$(run "pktsound:1 $CH air:c300,p")" "0/300 0/780 1 read|"
check "a voice: heard after half a second, to its end" "$(run "pktsound:1 $CH air:v3000")" "2490/3000 0 read|"
check "a voice that fades for 0.2 s: heard at once again" "$(run "pktsound:1 $CH air:v2000,g200,v1000")" "1490/2000 990/1000 0 read|"
check "after 0.5 s of nothing: a new signal, half a second again" "$(run "pktsound:1 $CH air:v1000,g500,v1000")" "490/1000 490/1000 0 read|"
check "a voice heard straight after a packet" "$(run "pktsound:1 $CH air:p,g500,v2000")" "0/780 1490/2000 1 read|"
# muted or not, the receiver works the same: the squelch read shut for the length of a muted packet, so dual watch took
# the channel for idle and looked at the other side in the middle of one (a second after it was known for a packet)
# on a noisy channel the squelch holds for up to 2 s after a packet: that static was taken for a voice after half a second
check "static after a packet, the squelch still open: heard with On only" "$(run "pktsound:0 $CH air:p,s1900")$(run "pktsound:1 $CH air:p,s1900")$(run "pktsound:2 $APP air:p,s1900")" "770/780 1900/1900 1 read|0/780 0/1900 1 read|0/780 0/1900 1 read|"
check "a carrier for 0.7 s, a packet, then static: silent from the packet on" "$(run "pktsound:1 $CH air:c700,p,s1900" | cut -d' ' -f3-)" "0/1900 1 read|"
check "a voice after the static: heard after half a second" "$(run "pktsound:1 $CH air:p,s600,v2000" | cut -d' ' -f2-)" "0/600 1490/2000 1 read|"
PP="air:p,p,p airopen"; H="770/780 790/780 790/780 2 read|23|"; Q="0/780 0/780 0/780 2 read|23|"
check "the squelch stays open for a packet: On, Off, Off in app" "$(run "pktsound:0 $CH $PP")$(run "pktsound:1 $CH $PP")$(run "pktsound:2 $APP $PP")" "$H$Q$Q"
DUAL="vfo:145500000 tap:* t:100 vfo:144390000 t:500 dual:1 t:20"
check "with dual watch on: the same" "$(run "pktsound:0 $DUAL $PP")$(run "pktsound:1 $DUAL $PP")" "$H$Q"
check "nothing saved: Off in app" "$(run "pktsnd")" "2|"
SET="open:207 t:300 9 t:200 down down down down down down down down down down down down"
check "Setup: On, Off in app, Off, On; P1 the other way" "$(run "pktsound:0 $SET ok pktsnd ok pktsnd ok pktsnd p1 pktsnd p1 pktsnd")" "2|1|0|1|2|"
echo "pktmute_test: $n checks, $fails failed"; exit $((fails > 0))
