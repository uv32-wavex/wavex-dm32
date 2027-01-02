#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 PD2EMC
# TETRA receive from the tap to the screen's data: three made-up cells on a band (tests/tetra_gen.c), a carrier that is
# no TETRA, what a cell says, its calls (clear, encrypted, marked talkgroups, no speech tables), direct mode, messages, nothing transmitted while it is open, and the receiver back afterwards
set -u
sim=${SIM:-build/sim}; gen=${GEN:-build/tetra_gen}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/tetra.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
fails=0; count=0
unset SIM_TETRA_TABLES
"$gen" "$tmp/a" 901 9999 17 4242 904 3 1 0.5 && "$gen" "$tmp/b" 901 1234 5 77 995 3 0 0.5 && "$gen" "$tmp/c" 901 641 1 100 1141 0 0 2.0 && "$gen" "$tmp/s" 901 77 9 321 1045 1 1 0.5 s &&
"$gen" "$tmp/v" 901 4321 3 4242 984 3 0 0.5 c 1001 2048001 && "$gen" "$tmp/e" 901 1234 5 77 995 3 1 0.5 e 5551234 && "$gen" tables "$tmp/tab" || exit 1
export SIM_TETRA="422612500=$tmp/a,424887500=$tmp/b,428525000=$tmp/c,426131250=$tmp/s"
ON='st:0,422612500,-71 st:1,424887500,-88 st:2,428525000,-97 st:3,425500000,-80 open:252'
keep() { SIM_FLASH="$tmp/no-flash.bin" SIM_POKE="${2:-}" SIM_DUMP=x246,x249,x250,x251,x252,x253 "$sim" "t:100 $1" "$tmp/screen.rgb565" | tr '\n' ' '; }
run() { SIM_FLASH="$tmp/no-flash.bin" SIM_POKE="${2:-}" "$sim" "t:100 $1" "$tmp/screen.rgb565" | tr -d '\n' | sed 's/ q99/ q100/g'; }
check() {
  count=$((count+1))
  if [ "$2" = "$3" ]; then printf 'ok   %s\n' "$1"
  else printf 'FAIL %s\n  got:  %s\n  want: %s\n' "$1" "$2" "$3"; fails=$((fails+1)); fi
}
A='422612500 901-9999 la4242 cc17 -71 enc'; B='424887500 901-1234 la77 cc5 -88'; C='428525000 901-641 la100 cc1 -97'
check 'the band: three cells, the strongest first' "$(run "vfo:422612500 $ON t:75000 tetra")" "scan 3 / $A / $B / $C|"
check 'OK on the second: stays on it' "$(run "vfo:422612500 $ON t:75000 down ok t:6000 tetra")" "scan 0 / $A / $B / $C on 424887500 901-1234 q100|"
check 'key 0: the VFO frequency' "$(run "vfo:422612500 $ON t:100 0 t:6000 tetra")" 'scan 0 on 422612500 901-9999 q100|'
check 'a carrier with sync bursts only: its area and quality too' "$(run "vfo:426131250 $ON t:100 0 t:6000 tetra")" 'scan 0 on 426131250 901-77 q100|'
check 'a carrier without TETRA' "$(run "vfo:425500000 $ON t:100 0 t:6000 tetra")" 'scan 0 on 425500000 nothing|'
# 422612500 = 0x19308E14 (bytes 20 142 48 25), 0x7F the mark, band 4 + 1
K='x246=5,x249=127,x250=20,x251=142,x252=48,x253=25'
check 'from a DMR frequency (439): 420-430 is searched' "$(run "vfo:439500000 $ON t:75000 tetra rfhz")" "scan 3 / $A / $B / $C|439500000 0 0|"
check 'a frequency typed on the list' "$(run "vfo:439500000 $ON t:300 4 2 2 6 1 2 5 ok t:6000 tetra")" 'scan 0 on 422612500 901-9999 q100|'
check 'typed on a cell, with the point' "$(run "vfo:422612500 $ON t:300 0 t:3000 4 2 4 * 8 8 7 5 ok t:6000 tetra")" 'scan 0 on 424887500 901-1234 q100|'
check 'out of range: not taken, Back leaves the typing' "$(run "vfo:422612500 $ON t:300 1 4 5 ok t:300 back back back t:300 tetra" | cut -c1-6)" 'scan 1'
check 'a cell heard is kept' "$(keep "vfo:439500000 $ON t:300 4 2 2 6 1 2 5 ok t:3000")" "$(echo "$K" | tr ',' ' ') "
check 'a frequency without TETRA is not' "$(keep "vfo:439500000 $ON t:300 4 2 5 5 ok t:9000")" 'x246=0 x249=0 x250=0 x251=0 x252=0 x253=0 '
check 'opens on the cell kept' "$(run "vfo:439500000 $ON t:6000 tetra" "$K")" 'scan 0 on 422612500 901-9999 q100|'
check 'Back, then a new search' "$(run "vfo:439500000 $ON t:3000 back * t:75000 tetra" "$K")" "scan 3 / $A / $B / $C|"
check 'band key: 430-440 next, and kept' "$(keep "vfo:439500000 $ON t:300 back # t:300" "$K")" 'x246=11 x249=127 x250=20 x251=142 x252=48 x253=25 '
check 'PTT refused while open, back to normal after' \
 "$(run "vfo:422612500 $ON t:1000 PTT rfhz PTTUP back tetra rfhz open:-1 t:500 PTT rfhz")" \
 '422612500 0 0|off|422612500 0 0|422612500 0 1|'
check 'left for the home screen: the receiver back' "$(run "vfo:422612500 $ON t:1000 open:-1 t:20 tetra")" 'off|'
# the calls: 424.6125 clear on talkgroup 1001, 424.8875 encrypted on 5551234; the tables are made up
export SIM_TETRA="424612500=$tmp/v,424887500=$tmp/e"
VON='st:0,424612500,-71 st:1,424887500,-88 open:252 t:100 0 t:4000 tcall t:1000 tcall'
calls() { SIM_TETRA_TABLES="$tmp/tab" run "$1" "${2:-}" | cut -d'|' -f"$3"; }
check 'a clear call plays' "$(calls "vfo:424612500 $VON" '' 2)" 'hears 1001 from 2048001 sound / 1001'
check 'without the speech tables it is shown only' "$(run "vfo:424612500 $VON" | cut -d'|' -f2)" 'hears 1001 from 2048001 silent / 1001'
check 'an encrypted call is shown, and silent' "$(calls "vfo:424887500 $VON" '' 2)" 'shows 5551234 from 0 enc silent / 5551234 enc'
check 'only the marked: this talkgroup is' "$(calls "vfo:424612500 $VON ok # t:1000 tcall" '' 3)" 'hears 1001 from 2048001 sound / 1001 * only'
check 'nothing marked: # does nothing' "$(calls "vfo:424612500 $VON # t:1000 tcall" '' 3)" 'hears 1001 from 2048001 sound / 1001'
# 1002 = 0xEA 0x03, marked before power-off, with "only the marked ones"
M='x230=234,x231=3,x233=127,x237=1,x241=127'
check 'marks are kept: another talkgroup is silent' "$(calls "vfo:424612500 $VON" "$M" 2)" 'shows 1001 from 2048001 silent / 1002 * / 1001 only'
check 'all again with #' "$(calls "vfo:424612500 $VON # t:1000 tcall" "$M" 3)" 'hears 1001 from 2048001 sound / 1002 * / 1001'
check 'marked with OK: kept' "$(SIM_FLASH="$tmp/no-flash.bin" SIM_DUMP=x230,x231,x233,x237,x241 "$sim" "t:100 vfo:424612500 $VON ok #" "$tmp/screen.rgb565" | tail -5 | tr '\n' ' ' | sed 's/.*|//')" 'x230=233 x231=3 x233=127 x237=1 x241=127 '
check 'closed and opened again: still marked' "$(calls "vfo:424612500 $VON ok # open:-1 t:100 open:252 t:4000 tcall" '' 3)" 'hears 1001 from 2048001 sound / 1001 * only'
check 'left: no sound any more' "$(calls "vfo:424612500 $VON open:-1 t:500 tcall" '' 3)" 'off'
check 'a band search plays nothing' "$(calls "vfo:424612500 $VON back * t:3000 tcall t:20000 tcall" '' 4 | grep -oE 'silent|sound')" 'silent'
# direct mode: 433.45 clear, 433.475 through repeater 677, 433.5 encrypted, and a network on 424.6125
"$gen" direct "$tmp/d1" 1001 2048001 && "$gen" direct "$tmp/d2" 1002 2048002 r && "$gen" direct "$tmp/d3" 1003 2048003 e || exit 1
export SIM_TETRA="433450000=$tmp/d1,433475000=$tmp/d2,433500000=$tmp/d3,424612500=$tmp/v"
DON='vfo:439500000 st:0,433450000,-71 st:1,433475000,-80 st:2,433500000,-88 st:3,424612500,-90 open:252 t:200'
check 'direct mode: a call plays' "$(calls "$DON 4 3 3 4 5 # t:3000 tcall" '' 1)" 'direct: hears 1001 from 2048001 sound / 1001'
check 'and its end: nobody talks' "$(calls "$DON 4 3 3 4 5 # t:4200 tcall t:300 tcall" '' 2)" 'direct: shows 1001 from 0 silent / 1001'
check 'through a repeater' "$(calls "$DON 4 3 3 4 7 5 # t:3000 tcall" '' 1)" 'direct via 677: hears 1002 from 2048002 sound / 1002'
check 'encrypted: silent' "$(calls "$DON 4 3 3 5 # t:3000 tcall" '' 1)" 'direct: shows 1003 from 2048003 enc silent / 1003 enc'
check 'a network there: no call, 0 goes to it' "$(calls "$DON 4 2 4 6 1 2 5 # t:4000 tcall 0 t:4000 tcall" '' 1-2)" 'direct: no call 0 from 0 silent|hears 1001 from 2048001 sound / 1001'
check '0: direct mode and back, each its own frequency' "$(calls "$DON 4 3 3 4 5 # t:500 4 2 4 6 1 2 5 ok t:3000 tetra 0 t:500 tetra 0 t:4000 tetra" '' 1-3)" 'scan 0 on 424612500 901-4321 q100|scan 0 on 433450000 direct|scan 0 on 424612500 901-4321 q100'
check 'the last call is gone on another cell' "$(calls "$DON 4 3 3 4 5 # t:4500 tlast 4 2 4 6 1 2 5 ok t:300 tlast" '' 1-2)" 'last 1001|last 0'
check 'only the marked in direct mode too' "$(calls "$DON 4 3 3 4 5 # t:3000 tcall" "$M" 1)" 'direct: shows 1001 from 2048001 silent / 1002 * / 1001 only'
# 433.45 = step 8552 (0x2168) + 1, 0x8000: last used
check 'direct mode is kept' "$(SIM_FLASH="$tmp/no-flash.bin" SIM_DUMP=x247,x248,x249 "$sim" "t:100 $DON 4 3 3 4 5 #" "$tmp/screen.rgb565" | tr '\n' ' ')" 'x247=105 x248=161 x249=127 '
check 'and TETRA opens in it' "$(calls "$DON t:3000 tcall" 'x246=5,x247=105,x248=161,x249=127' 1)" 'direct: hears 1001 from 2048001 sound / 1001'
# messages: a text (its accent folded) and a status, each sent again and again
"$gen" "$tmp/m" 901 4321 3 4242 984 3 0 0.5 m 1001 2048001 || exit 1
export SIM_TETRA="424612500=$tmp/m,424887500=$tmp/e"
MON='vfo:424612500 st:0,424612500,-71 st:1,424887500,-88 open:252 t:100'
TX='2048001>1001 status 32770 / 2048001>1001 Trein 1234'
check 'a text and a status, each once' "$(calls "$MON 0 t:5000 tmsg" '' 1)" "2, 2 new, data yes / $TX"
check 'shown: no longer new' "$(calls "$MON 0 t:5000 * tmsg * tmsg" '' 1-2 | tr -d ' ' | sed 's/data[^|]*//g')" '2,2new,|2,0new,'
check 'cleared with #' "$(calls "$MON 0 t:5000 * * # tmsg" '' 1)" '0, 0 new, data yes'
check 'Back from the messages: the calls, then the list' "$(calls "$MON 0 t:5000 * * back back * t:200 tetra" '' 1 | cut -c1-6)" 'scan 1'
check 'only the marked: messages to others are not shown' "$(calls "$MON 0 t:5000 tmsg" "$M" 1)" '0, 0 new, data yes'
check 'still there after TETRA was closed' "$(calls "$MON 0 t:5000 open:-1 t:100 tmsg" '' 1)" "2, 2 new, data no / $TX"
printf '%d of %d TETRA checks passed\n' $((count-fails)) "$count"
[ "$fails" = 0 ]
