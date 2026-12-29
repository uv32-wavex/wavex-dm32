#!/bin/sh
# Mark here on SK2 pressed: a waypoint at the GPS position, with no menu. Needs build/sim.
sim=${SIM:-build/sim}; fails=0; n=0
tmp=${TMPDIR:-/tmp}/mark_here.$$
mkdir -p "$tmp"
trap 'rm -rf "$tmp"' EXIT
say() { SIM_FLASH=/nonexistent SIM_POKE="${2:-}" $sim "$1" "$tmp/s.rgb565" | tr -d '\n'; }
dump() { export SIM_DUMP="$2"; SIM_FLASH=/nonexistent SIM_POKE="$3" $sim "$1" "$tmp/s.rgb565" | tr '\n' ' ' | sed 's/ $//'; unset SIM_DUMP; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
M="v0=0,x254=3,x206=7"		# SK2 key: Mark here
check "no fix: nothing saved" "$(say 'sk2 wpn' "$M")" "0|"
check "a waypoint at the GPS position" "$(say 'gps sk2 wpn' "$M")" "1|Mark 1|"
check "with a job on SK2 hold too" "$(say 'gps tap:sk2 wpn' "$M,x221=16")" "1|Mark 1|"
check "keys locked: nothing saved" "$(say 'gps holdback sk2 wpn' "$M")" "0|"
check "SK2 left as it was: no waypoint" "$(say 'gps sk2 wpn' "v0=0,x254=3")" "0|"
check "saved SK2 values stay put" "$(dump 't:20' x206 'v0=0,x254=3,x206=6')" "x206=6"
echo "$n checks, $fails failed"
[ "$fails" -eq 0 ]
