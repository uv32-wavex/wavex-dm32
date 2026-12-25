#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# The big caller screen (Settings > Display & sound > Big caller, row 87; caller_view.c): a DMR call heard on the home
# screen fills it; home again 3 s after the call, on PTT, or with any key (and that call then stays home); never over
# an app. "bigcall" prints 1 while it is up. The sim plays a DMR call as soon as it listens on DMR. Needs build/sim.
sim=${SIM:-build/sim}; fails=0; n=0
D="t:100 vfo:438000000 set:0,1 t:200 st:0,438000000,-60"
run() { SIM_FLASH=/nonexistent $sim "$1" /tmp/caller_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); got=$(run "$2"); if [ "$got" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $got, want $3"; fails=$((fails+1)); fi; }
check "off to start: the home card shows the call" "$D t:1000 bigcall" "0|"
check "on: a DMR call fills the screen" "set:87,1 $D t:1000 bigcall" "1|"
check "any key: home, and the call stays there" "set:87,1 $D t:1000 ok t:200 bigcall t:2000 bigcall" "0|0|"
check "a key that acts on release only goes home (no side swap)" "set:87,1 $D t:1000 bigcall rfhz tap:* t:300 bigcall rfhz" "1|438000000 1 0|0|438000000 1 0|"
check "Back: home too" "set:87,1 $D t:1000 back t:200 bigcall" "0|"
check "it stays 3 s after the call, then home" "set:87,1 $D t:1000 callend t:1000 bigcall t:2500 bigcall" "1|0|"
check "PTT: home" "set:87,1 $D t:1000 PTT t:200 bigcall PTTUP" "0|"
check "never over an app" "$D t:200 open:206 set:87,1 t:1500 bigcall" "0|"
check "the next call after the 3 s comes up again" "set:87,1 $D t:1000 ok t:200 callend t:3500 st:0,438000000,-60 t:200 vfo:438000000 set:0,1 t:1000 bigcall" "1|"
# An emergency: the card is red, and stays red through the 3 s after the call (turning it grey there blanked the
# whole card for a moment: SIM_FLICKER counts the pixels that blinked)
n=$((n+1)); got=$(SIM_EMERG=1 SIM_FLICKER=1 SIM_FLASH=/nonexistent $sim "set:87,1 $D t:3000 flkreset t:1000 callend t:1000 bigcall" /tmp/caller_test.rgb565 2>/dev/null | tr -d '\n')
if [ "$got" = "1|flicker: 0 pixels in 0 redraws" ]; then echo "ok   emergency: red through the end, no flicker"; else echo "FAIL emergency: red through the end, no flicker: got $got"; fails=$((fails+1)); fi
echo "caller_test: $((n - fails)) of $n passed"
[ "$fails" = 0 ]
