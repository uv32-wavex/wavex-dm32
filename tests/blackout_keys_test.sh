#!/bin/sh
# Blackout on SK2 held, and saved key values that must stay put. Needs build/sim.
sim=${SIM:-build/sim}; fails=0; n=0
tmp=${TMPDIR:-/tmp}/blackout_keys.$$
mkdir -p "$tmp"
trap 'rm -rf "$tmp"' EXIT
px() {
	python3 - "$1" <<'PY'
import sys
b = open(sys.argv[1], "rb").read()
i = (40 * 240 + 20) * 2
print("%04x" % (b[i] | b[i + 1] << 8))
PY
}
shot() { SIM_FLASH=/nonexistent SIM_POKE="${2:-}" $sim "$1" "$tmp/s.rgb565" >/dev/null; px "$tmp/s.rgb565"; }
say() { SIM_FLASH=/nonexistent SIM_POKE="${2:-}" $sim "$1" "$tmp/s.rgb565" | tr -d '\n'; }
dump() { export SIM_DUMP="$2"; SIM_FLASH=/nonexistent SIM_POKE="$3" $sim "$1" "$tmp/s.rgb565" | tr '\n' ' ' | sed 's/ $//'; unset SIM_DUMP; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
B="v0=0,x254=3,x221=18"		# SK2 hold: Blackout
H="hold:sk2 t:300"
light=$(shot 'theme:3' "$B")
dark=$(shot "theme:3 $H" "$B")
n=$((n+1)); if [ "$light" != "$dark" ]; then echo "ok   SK2 held: Blackout"; else echo "FAIL SK2 held: Blackout: still $light"; fails=$((fails+1)); fi
check "SK2 held again: the Light theme" "$(shot "theme:3 $H $H" "$B")" "$light"
check "the saved theme is left alone" "$(dump "theme:3 $H" x188 "$B")" "x188=3"
check "on: home, keys locked; off: unlocked" "$(say "scr lock $H scr lock $H scr lock" "$B")" "0|0|0|1|0|0|"
check "a short SK2 press in Blackout does nothing" "$(say "$H tap:sk2 lock scr" "$B")" "1|0|"
check "keys in Blackout don't move the radio" "$(say "hz $H up 5 p2 sk1 hz scr" "$B")" "146520000|146520000|0|"
check "locked before Blackout: unlocked after it" "$(say "holdback lock $H lock $H lock" "$B")" "1|1|0|"
check "Back held in Blackout unlocks, Blackout stays" "$(say "$H holdback lock" "$B")$(shot "theme:3 $H holdback" "$B")" "0|$dark"
for a in 1:Spectrum 7:APRS 8:Satellites 11:FM 12:Pager 15:Tools 23:RSSI 24:Tone 26:Call 28:Flashlight 21:Hunt 16:Text 39:Freq_counter 43:SSTV 46:SSDV 45:Reflectors 38:VOR 36:Channel_edit; do
	id=${a%%:*}
	check "from ${a#*:}: home, locked, same channel" "$(say "quiet who hz open:$((200+id)) t:300 $H scr lock who hz" "$B")" "2M CALL|146520000|0|1|2M CALL|146520000|"
done
check "from Settings: home, locked" "$(say "open:998 ok scr $H scr lock" "$B" | sed 's/^[1-9]*|//')" "0|1|"
CALL="myid:2321234 open:226 t:100 2 t:20 3 t:20 2 t:20 9 t:20 9 t:20 9 t:20 9 t:20 ok t:3000"
check "in a call: home, the call goes on, then the radio is put back" "$(say "$CALL $H scr callst hz t:60000 callst scr hz" "$B")" "0|1|441000000|0|0|146520000|"
check "Settings > Display & sound doesn't have it" "$(say "open:998 down down down ok up ok t:300 scr lock" "$B")" "2|0|"
check "Quick settings doesn't have it" "$(say "$H t:300 ok t:300 lock" "v0=0,x254=3,x221=16")" "0|"
check "PTT B stays 17 on SK1 hold and SK2 hold" "$(dump 't:20' x220,x221 'v0=0,x254=3,x220=17,x221=17')" "x220=17 x221=17"
echo "$n checks, $fails failed"
[ "$fails" -eq 0 ]
