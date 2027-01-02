#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 PD2EMC
# TETRA channels (record mode 9): the receiver goes to TETRA by itself on one and back on the next, the home screen's
# mode, receive only, left out of scans and dual watch, the app on top of one, saved from the app (one, or every cell of a
# search, a zone for each band), and the record.
# "chan:9,<Hz>[,1]" puts one in the first zone (1: direct mode); "rec" prints the channel in use as stored, "zones" your zones
set -u
sim=${SIM:-build/sim}; gen=${GEN:-build/tetra_gen}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/tetrach.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
fails=0; count=0
"$gen" "$tmp/v" 901 4321 3 4242 984 3 0 0.5 c 1001 2048001 && "$gen" "$tmp/e" 901 1234 5 77 995 3 1 0.5 e 5551234 &&
"$gen" direct "$tmp/d" 1001 2048001 && "$gen" tables "$tmp/tab" || exit 1
export SIM_TETRA="424612500=$tmp/v,424887500=$tmp/e,433450000=$tmp/d" SIM_TETRA_TABLES="$tmp/tab"
ON='st:0,424612500,-71 st:1,424887500,-88 st:2,433450000,-80'
CH='chan:0,439500000 chan:9,424612500 chan:9,424887500 chan:9,433450000,1 chan:0,145500000'
blank() { python3 -c "open('$tmp/ch','wb').write(b'\xff'*48*4096)"; }
run() { blank; SIM_FLASH="$tmp/none" SIM_CH="$tmp/ch" SIM_POKE="${2:-}" "$sim" "t:100 $ON ${3:-$CH} $1" "$tmp/screen.rgb565" | tr -d '\n'; }
check() {
  count=$((count+1))
  if [ "$2" = "$3" ]; then printf 'ok   %s\n' "$1"
  else printf 'FAIL %s\n  got:  %s\n  want: %s\n' "$1" "$2" "$3"; fails=$((fails+1)); fi
}
HEARS='hears 1001 from 2048001 sound / 1001'
check 'on a TETRA channel: its call plays' "$(run 'sel:0,1 t:3500 tcall')" "$HEARS|"
check 'an encrypted one: shown and silent' "$(run 'sel:0,2 t:4000 tcall')" 'shows 5551234 from 0 enc silent / 5551234 enc|'
check 'direct mode' "$(run 'sel:0,3 t:2500 tcall')" "direct: $HEARS|"
check 'stored: no transmit frequency, mode 9, direct in byte 35, no tones' "$(run 'sel:0,1 rec sel:0,3 rec')" \
 'T424612 424612500/0 26:3 27:9 28:129|T433450 433450000/0 26:3 27:9 28:129 35:1|'
check 'the home screen says TETRA (11)' "$(run 'sel:0,1 rfhz')" '424612500 11 0|'
check 'turning past one starts nothing' "$(run 'sel:0,0 up t:100 tetra up t:100 tetra up t:100 tetra up who t:1000 tetra')" 'off|off|off|T145500|off|'
check 'from one to the next' "$(run 'sel:0,1 t:3000 tcall sel:0,2 t:4000 tcall sel:0,3 t:2500 tcall' | tr '|' '\n' | cut -d' ' -f1 | tr '\n' '|')" 'hears|shows|direct:|'
check 'to FM: off, and PTT works' "$(run 'sel:0,1 t:3500 sel:0,0 tetra t:300 PTT rfhz PTTUP')" 'off|439500000 0 1|'
check 'to DMR and back' "$(run 'sel:0,1 t:3000 sel:0,5 t:500 tetra rfhz sel:0,1 t:3000 tcall' '' "$CH chan:1,439000000")" "off|439000000 1 0|$HEARS|"
check 'PTT refused, before it runs and after' "$(run 'sel:0,1 PTT rfhz PTTUP t:3000 PTT rfhz PTTUP tetra')" '424612500 11 0|424612500 11 0|scan 0 on 424612500 901-4321 q100|'
check 'the same channel tuned again: it goes on' "$(run 'sel:0,1 t:3500 sel:0,1 t:20 tcall')" "$HEARS|"
check 'to the VFO and back' "$(run 'sel:0,1 t:3000 vfo:145500000 t:100 who tetra sel:0,1 t:3000 who tcall')" "VFO|off|T424612|$HEARS|"
check 'marked talkgroups count after power-on' "$(run 'sel:0,1 t:3500 tcall' 'x230=234,x231=3,x233=127,x237=1,x241=127')" 'shows 1001 from 2048001 silent / 1002 * / 1001 only|'
# the app on top of a channel
check 'the app goes on with the channel' "$(run 'sel:0,1 t:3500 open:252 t:20 tcall')" "$HEARS|"
check 'listening elsewhere in it, closed: the channel again' "$(run 'sel:0,1 t:3000 open:252 4 3 3 4 5 # t:100 tetra open:-1 t:3000 tetra')" 'scan 0 on 433450000 direct|scan 0 on 424612500 901-4321 q100|'
check 'P1, Back: saved in a new zone, OK listens' "$(run 'sel:0,1 t:3500 open:252 t:500 p1 t:100 back t:300 ok t:3000 rec tcall')" "901-4321 424612500/0 26:2 27:9 28:129|$HEARS|"
check 'P1 on direct mode, into the first zone' "$(run 'sel:0,3 t:2500 open:252 t:500 p1 down ok t:100 back t:300 sel:0,5 rec')" 'Direct 433.450 433450000/0 26:2 27:9 28:129 35:1|'
check 'P1, *: nothing saved, TETRA again' "$(run 'sel:0,1 t:3500 open:252 t:500 p1 t:100 * t:3000 tcall')" "$HEARS|"
check 'an FM channel made TETRA in the editor' "$(run 'sel:0,0 open:4 ok # down down down p1 back t:300 sel:0,0 rec')" 'T439500 439500000/0 26:3 27:9 28:1|'
check 'out of TETRA range: stays in the editor' "$(run 'sel:0,4 open:4 ok # down down down p1 back t:300 * t:300 sel:0,4 rec')" 'T145500 145500000/145500000 26:3 28:1|'
# scan, dual watch
check 'the scan skips them' "$(run 'quiet sel:0,0 # who t:80 who t:80 who t:80 who tetra')" 'T439500|T145500|T439500|T145500|off|'
check 'a scan started on one leaves it' "$(run 'quiet sel:0,1 t:2000 # who t:80 who t:80 who tetra')" 'T145500|T439500|T145500|off|'
check 'only TETRA channels: no scan' "$(run 'sel:0,0 t:2000 # t:3000 rvab tcall' '' 'chan:9,424612500 chan:9,424887500')" "0 T424612 424612500 11 sq4 / GMRS 1 462562500 0 t0|$HEARS|"
D='open:213 ok open:-1'
check 'dual watch on one: it stays' "$(run "sel:0,1 t:3500 $D t:2000 rvab tcall")" "1 T424612 424612500 11 sq4 / GMRS 1 462562500 0 t0|$HEARS|"
check 'dual watch with one on the other side: no looks at it' "$(run "sel:0,0 $D t:3000 rvab tetra" 'x140=177,x141=0,x142=3,x143=1,x144=0')" '1 T439500 439500000 0 sq4 / T424612 424612500 11 t0|off|'
# a carrier that says the cell's main one is 424.6125: the receiver goes there, the channel stays what it is
SIM_TETRA="$SIM_TETRA,424700000=$tmp/v"
check 'moved to the main carrier, the channel stays' "$(run 'st:3,424700000,-80 sel:0,0 t:5500 tetra rfhz sel:0,0 t:500 tetra' '' 'chan:9,424700000')" 'scan 0 on 424612500 901-4321 q100|424700000 11 0|scan 0 on 424612500 901-4321 q100|'
# what else takes the speaker or the receiver
check 'FM radio on: silent, off: TETRA again' "$(run 'sel:0,1 t:3000 open:211 t:300 ok t:1000 tetra ok t:3500 tcall')" "off|$HEARS|"
check 'the band scope, and back' "$(run 'sel:0,1 t:3000 open:201 t:1000 tetra back t:200 back t:3500 tcall')" "off|$HEARS|"
# P1 on the list: every cell found, in a zone for each band. A cell's main carrier can be in another band (428 MHz says 419.6)
"$gen" "$tmp/a" 901 9999 17 4242 904 3 1 0.5 && "$gen" "$tmp/b" 901 1234 5 77 995 3 0 0.5 && "$gen" "$tmp/c" 901 16383 1 100 784 0 0 0.5 || exit 1
export SIM_TETRA="422612500=$tmp/a,424887500=$tmp/b,428000000=$tmp/c"
LIST='vfo:422612500 st:0,422612500,-71 st:1,424887500,-88 st:2,428000000,-97 open:252'
list() { run "$LIST ${3:-} t:75000 $1" '' "${2:-open:-1}"; }
ALL='TETRA 420-430: 9999 422.6125, 1234 424.8875; TETRA 410-420: 16383 419.6000|'
check 'all of them, each in the zone of its band' "$(list 'p1 ok zones')" "$ALL"
check 'again: nothing twice' "$(list 'p1 ok t:3000 p1 ok zones')" "$ALL"
check 'only the clear ones, then the rest into a zone that is not the last' "$(list 'p1 # zones t:3000 p1 ok zones')" \
 'TETRA 420-430: 1234 424.8875; TETRA 410-420: 16383 419.6000|TETRA 420-430: 1234 424.8875, 9999 422.6125; TETRA 410-420: 16383 419.6000|'
check 'one that is in another zone of yours already stays there' "$(list 'p1 ok zones' 'chan:0,439500000 chan:9,424887500')" \
 'Tests: T439500, T424887; TETRA 420-430: 9999 422.6125; TETRA 410-420: 16383 419.6000|'
check 'the same frequency as FM or direct mode is no such one' "$(list 'p1 ok zones' 'chan:0,422612500 chan:9,424887500,1')" "Tests: T422612, T424887; $ALL"
check 'held, Back, another key: nothing saved, still the list' "$(list 'p1 p1 p1 back p1 5 p1 up zones tetra' | cut -d' ' -f1-2)" '|scan 3'
check 'while it searches: not yet' "$(run "$LIST t:30000 p1 ok t:200 zones" '' 'open:-1')" '|'
check 'nothing found' "$(run 'vfo:412000000 open:252 t:75000 p1 ok zones' '' 'open:-1')" '|'
check 'saved as a network, receive only' "$(list 'p1 ok open:-1 sel:0,1 t:500 rec')" '1234 424.8875 424887500/0 26:2 27:9 28:129|'
check 'P1 on the calls: the zone of its band too' "$(list 'p1 # t:3000 ok t:3000 p1 t:100 back t:300 zones')" \
 'TETRA 420-430: 1234 424.8875, 901-9999; TETRA 410-420: 16383 419.6000|'
# a busy band: 20 cells
T=; B=; i=0
while [ $i -lt 20 ]; do
  "$gen" "$tmp/n$i" 901 $((100+i)) 5 77 $((808+18*i)) 0 0 0.5 || exit 1
  hz=$((420200000+450000*i)); T="$T,$hz=$tmp/n$i"; B="$B st:$i,$hz,-$((70+i))"; i=$((i+1))
done
export SIM_TETRA="${T#,}"
check 'a busy band: all 20' "$(run "vfo:422612500 $B open:252 t:110000 p1 ok zones" '' 'open:-1' | tr ',' '\n' | grep -cE ' 1[01][0-9] 42')" '20'
printf '%d of %d TETRA channel checks passed\n' $((count-fails)) "$count"
[ "$fails" = 0 ]
