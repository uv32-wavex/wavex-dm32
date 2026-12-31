#!/bin/sh
# #281: Settings > Display & sound > When idle has Dark + signal, last, so the saved choices keep their meaning.
# "idlemode" prints whether a signal wakes the screen and whether it goes dark. Needs build/sim (make sim).
sim=${SIM:-build/sim}; fails=0; n=0
NAV="t:200 open:998 down down down ok down down down"	# Settings > Display & sound > When idle
run() { SIM_FLASH=/nonexistent SIM_POKE="v0=0,x254=5" $sim "$1" /tmp/idle_test.rgb565 2>/dev/null | tr '\n' ' ' | sed 's/ $//'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
check "Dim, a new radio" "$(run "$NAV idlemode")" "signal=0 dark=0|"
check "Dim + signal" "$(run "$NAV ok t:50 idlemode")" "signal=1 dark=0|"
check "Dark" "$(run "$NAV ok t:50 ok t:50 idlemode")" "signal=0 dark=1|"
check "Dark + signal" "$(run "$NAV ok t:50 ok t:50 ok t:50 idlemode")" "signal=1 dark=1|"
check "round to Dim" "$(run "$NAV ok t:50 ok t:50 ok t:50 ok t:50 idlemode")" "signal=0 dark=0|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
