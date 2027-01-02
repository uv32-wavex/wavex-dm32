#!/bin/sh
# The Sun page of the GPS app (the third: Down twice): sunrise, sunset, the light left. Needs build/sim. "sun" prints
# what it says: 0 no date, 1 no position, 2 no sunrise, 3 no sunset, 4 day, 5 night, then sunrise, sunset and the minutes
# to the next of them; "suncalcs" how often it was worked out. The times are the NOAA calculator's, within a minute.
sim=${SIM:-build/sim}; fails=0; n=0
tmp=${TMPDIR:-/tmp}/sun_page.$$
mkdir -p "$tmp"
trap 'rm -rf "$tmp"' EXIT
say() { SIM_FLASH=/nonexistent SIM_POKE="v0=0,x254=5,v17=10,v18=1" $sim "$1" "$tmp/s.rgb565" | tr -d '\n'; }	# Paris time, 24 h
shot() { SIM_FLASH=/nonexistent SIM_POKE="v0=0,x254=5,v17=10,v18=1" $sim "$1" "$tmp/$2" > /dev/null; }
flick() { SIM_FLICKER=1 SIM_FLASH=/nonexistent SIM_POKE="v0=0,x254=5,v17=10,v18=1" $sim "$1" "$tmp/s.rgb565" | tail -1 | cut -d' ' -f2; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
same() { if cmp -s "$tmp/$1" "$tmp/$2"; then echo same; else echo differ; fi; }
ROME="gpsat:41.9,12.5"; SUN="open:217 down down t:1100"	# the clock is set after the place (gpsat: 6 Dec 2026, 8:30 UTC): utc:YYMMDDhhmmss

# ---- what it says ----
check "day: the light left" "$(say "$ROME utc:270102120000 $SUN sun")" "4 7:38 16:50 230|"
check "before sunrise: the time to it" "$(say "$ROME utc:270102053000 $SUN sun")" "5 7:38 16:50 68|"
check "after sunset: the time to tomorrow's" "$(say "$ROME utc:270102200000 $SUN sun")" "5 7:38 16:50 638|"
check "after midnight here, still yesterday in UTC: today's" "$(say "$ROME utc:270102233000 $SUN sun")" "5 7:38 16:51 428|"
check "summer time" "$(say "$ROME utc:270621100000 $SUN sun")" "4 5:35 20:49 529|"
check "the south" "$(say "gpsat:-33.87,151.21 tz:20 utc:271221010000 $SUN sun")" "4 5:41 20:05 485|"
check "the polar night" "$(say "gpsat:69.65,18.96 utc:270110110000 $SUN sun")" "2|"
check "the midnight sun" "$(say "gpsat:69.65,18.96 utc:270621230000 $SUN sun")" "3|"
check "no date" "$(say "$SUN sun")" "0|"
check "a date and no position" "$(say "utc:270102120000 $SUN sun")" "1|"
check "the fix lost: from the last position" "$(say "$ROME t:3000 gpslost:600 utc:270102120000 $SUN sun")" "4 7:38 16:50 230|"

# ---- worked out only with the page open, and once ----
check "the other pages: never" "$(say "$ROME utc:270102120000 open:217 t:5000 down t:5000 suncalcs")" "0|"
check "the page open for a minute: once" "$(say "$ROME utc:270102120000 $SUN t:60000 suncalcs")" "1|"
check "opened again: kept" "$(say "$ROME utc:270102120000 $SUN up t:3000 down t:3000 back $SUN suncalcs")" "1|"
check "after sunset: tomorrow's too, once" "$(say "$ROME utc:270102200000 $SUN t:60000 suncalcs")" "2|"
# (a jump counts from its fourth fix: gps.c)
check "5 km away: kept" "$(say "$ROME $SUN gpsat:41.94,12.5 gpsat:41.94,12.5 gpsat:41.94,12.5 gpsat:41.94,12.5 t:3000 suncalcs")" "1|"
check "20 km away: again" "$(say "$ROME $SUN gpsat:42.08,12.5 gpsat:42.08,12.5 gpsat:42.08,12.5 gpsat:42.08,12.5 t:3000 suncalcs")" "2|"
check "another day: again" "$(say "$ROME utc:270102120000 $SUN utc:270103120000 t:3000 suncalcs")" "2|"

# ---- the pages and the screen ----
shot "$ROME utc:270102120000 open:217 t:3000" sat; shot "$ROME utc:270102120000 open:217 down t:3000" compass; shot "$ROME utc:270102120000 open:217 down down t:3000" sun
shot "$ROME utc:270102120000 open:217 down down down t:3000" sat3; shot "$ROME utc:270102120000 open:217 up t:3000" sunup; shot "$ROME utc:270102120000 open:217 up up t:3000" compass2
check "Down: satellites, compass, sun, satellites" "$(same sat sat3) $(same compass sun)" "same differ"
check "Up: the other way" "$(same sun sunup) $(same compass compass2)" "same same"
check "nothing blinks while the minutes go by" "$(flick "$ROME utc:270102120000 $SUN t:180000")" "0"
echo "$n checks, $fails failed"
[ "$fails" -eq 0 ]
