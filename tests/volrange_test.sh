#!/bin/sh
# Settings > Display & sound > Volume range (Loud, Mid, Low, Indoor: 0, -6, -12, -18 dB before the volume knob). No byte
# is left for another row, so it is kept in x[50] bits 6-7 (bits 0-4: Freq trim's tenths, bit 5: YSF VW), which stay
# as they are. A radio that never chose one reads 0: Loud, as before. Needs build/sim (make sim).
sim=${SIM:-build/sim}; fails=0; n=0
NAV="t:200 open:998 down down down ok down down down down down down down down down down"	# Settings > Display & sound > Volume range
run() { SIM_FLASH=/nonexistent SIM_POKE="$1" SIM_DUMP="x50" $sim "$2" /tmp/volrange_test.rgb565 2>/dev/null | tr '\n' ' ' | sed 's/ $//'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
check "a new radio: Loud (bits 0)" "$(run "" "t:200")" "x50=0"
check "OK on the row: Loud to Mid (bit 6)" "$(run "v0=0,x254=5" "$NAV ok t:100")" "x50=64"
check "Mid, Low, Indoor (bits 6 and 7)" "$(run "v0=0,x254=5" "$NAV ok t:50 ok t:50 ok t:100")" "x50=192"
check "Indoor, then round to Loud" "$(run "v0=0,x254=5,x50=192" "$NAV ok t:100")" "x50=0"
check "Freq trim's tenths and YSF VW kept (x50 37: 5 and bit 5)" "$(run "v0=0,x254=5,x50=37" "$NAV ok t:100")" "x50=101"
check "the row starts from what is kept: Low (128) + OK = Indoor" "$(run "v0=0,x254=5,x50=128" "$NAV ok t:100")" "x50=192"
echo "$n checks, $fails failed"; [ $fails = 0 ]
