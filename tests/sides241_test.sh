#!/bin/sh
# 1.8 (#241): dual watch's short look at B ends on a key or a refused PTT; the tone finder gives back the channel it
# was opened on; sides A and B each keep their own default squelch (x[150] bits 1-4)
set -u
sim=${SIM:-build/sim}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/s241.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
fails=0; count=0
run() { SIM_FLASH="$tmp/no-flash.bin" SIM_POKE="${2:-}" "$sim" "$1" "$tmp/screen.rgb565" | tr -d '\n'; }
check() {
  count=$((count+1))
  if [ "$2" = "$3" ]; then printf 'ok   %s\n' "$1"
  else printf 'FAIL %s\n  got:  %s\n  want: %s\n' "$1" "$2" "$3"; fails=$((fails+1)); fi
}
B='GMRS 1 462562500 0'; V='VFO 145500000 0'; M='2M CALL 146520000 0'; D='open:213 ok open:-1'
check 'a key during a short look at B: A again first' \
 "$(run "t:100 vfo:145500000 $D t:300 rfhz st:0,145512500,-60 up rfhz t:100 rvab rfhz")" \
 "462562500 0 0|145512500 0 0|1 VFO 145512500 0 sq4 / $B t0|145512500 0 0|"
check 'refused PTT during a short look at B: A again' \
 "$(run 't:100 vfo:156800000 open:213 ok open:-1 t:300 rfhz PTT rfhz t:20 rfhz')" \
 "462562500 0 0|156800000 0 0|156800000 0 0|"
check 'tone finder Back: the channel again' "$(run 'zone:0 rvab open:224 t:100 back open:-1 rvab')" "0 $M sq4 / $B t0|0 $M sq4 / $B t0|"
check 'tone finder OK, nothing found: the channel again' "$(run 'zone:0 open:224 ok open:-1 rvab')" "0 $M sq4 / $B t0|"
check 'tone finder OK with a tone: stays on the VFO' "$(run 'zone:0 open:224 tone:885 ok open:-1 rvab')" "0 VFO 146520000 0 sq4 / $B t0|"
check 'tone finder Back from the VFO: VFO' "$(run 't:100 vfo:145500000 open:224 back open:-1 rvab')" "0 $V sq4 / $B t0|"
check 'squelch per side' \
 "$(run 't:100 vfo:145500000 rvab set:1,3 rvab tap:* t:100 rvab set:1,7 rvab tap:* t:100 rvab')" \
 "0 $V sq4 / $B t0|0 $V sq3 / $B t0|0 $B sq4 / $V t0|0 $B sq7 / $V t0|0 $V sq3 / $B t0|"
check 'dual watch uses the other side squelch' \
 "$(run "t:100 vfo:145500000 set:1,7 tap:* t:100 set:1,0 tap:* t:100 $D t:1000 rvab")" "2 $B sq0 / $V t0|"
check 'a 1.7 radio: both sides start with its squelch' \
 "$(run 't:100 rvab tap:* t:100 rvab tap:* t:100 rvab' 'v0=0,v1=7,x254=5,x150=0,f=1')" \
 "0 VFO 146520000 0 sq7 / $B t0|0 $B sq7 / VFO 146520000 0 t0|0 VFO 146520000 0 sq7 / $B t0|"
check 'saved squelch of the other side' \
 "$(run 't:100 rvab tap:* t:100 rvab tap:* t:100 rvab' 'v0=0,v1=7,x254=5,x150=6,f=1')" \
 "0 VFO 146520000 0 sq7 / $B t0|0 $B sq2 / VFO 146520000 0 t0|0 VFO 146520000 0 sq7 / $B t0|"
check 'saved squelch 0 is not unset' \
 "$(run 't:100 rvab tap:* t:100 rvab tap:* t:100 rvab' 'v0=0,v1=7,x254=5,x150=2,f=1')" \
 "0 VFO 146520000 0 sq7 / $B t0|0 $B sq0 / VFO 146520000 0 t0|0 VFO 146520000 0 sq7 / $B t0|"
# the home cards' zones: each goes with its own channel, also while dual watch has the other side on the upper card
AB='quiet zone:0 up up t:200 tap:* t:200 zone:1 t:200'; ON='st:0,144390000,-60 t:1500'; OFF='st:0,144390000,-130 t:9000'; K='v0=0,v1=4,x254=3,m0=446000000'
check 'zones: each side its own; a signal on the other side: both change over, then back' \
 "$(run "$AB $D t:500 abzone $ON abzone $OFF abzone" "$K")" \
 'Memories M0 / WaveX APRS|WaveX APRS / Memories M0|Memories M0 / WaveX APRS|'
check 'zones: this side on the VFO' \
 "$(run "quiet zone:0 up up t:200 tap:* t:200 vfo:446000000 $D t:500 abzone $ON abzone $OFF abzone" "$K")" \
 'VFO VFO / WaveX APRS|WaveX APRS / VFO VFO|VFO VFO / WaveX APRS|'
check 'zones: the other side on the VFO' \
 "$(run "quiet vfo:144390000 tap:* t:200 zone:1 $D t:500 abzone $ON abzone $OFF abzone" "$K")" \
 'Memories M0 / VFO VFO|VFO VFO / Memories M0|Memories M0 / VFO VFO|'
check 'zones: * swaps them' "$(run "$AB abzone tap:* t:200 abzone tap:* t:200 abzone" "$K")" \
 'Memories M0 / WaveX APRS|WaveX APRS / Memories M0|Memories M0 / WaveX APRS|'
printf 'sides241_test: %d checks, %d failed\n' "$count" "$fails"
[ "$fails" -eq 0 ]
