#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 PD2EMC
# The Pager (pager_view.c). Its channels: the list and the choice, kept in x[49] bits 3-7 beside the capcode filter's
# length (bits 0-2), and your own frequency back afterwards. Deleting pages (P2), with their copies in the inbox.
# Needs build/sim.
set -u
sim=${SIM:-build/sim}; fails=0; n=0
tmp=$(mktemp -d "${TMPDIR:-/tmp}/pager.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
run() { SIM_FLASH="$tmp/no-flash.bin" SIM_POKE="${2:-}" SIM_DUMP=x46,x49 "$sim" "t:100 vfo:145500000 t:100 $1" "$tmp/screen.rgb565" 2>/dev/null | tr '\n' ' '; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
P='open:212 t:200'
# ids: DAPNET 1 (x49 = 8), 466.050 2 (16), P2000 6 (48), KPN 7 (56), 152.0075 10 (80), your VFO 15 (120)
check 'nothing chosen: 152.0075 as before, nothing kept' "$(run "$P hz back hz")" '152007500|152007500|x46=0 x49=0 '
check 'the first time: the list, from the top' "$(run "$P down ok t:200 hz")" '466050000|x46=0 x49=16 '
check 'chosen: kept, and back on it' "$(run "$P hz" 'x49=48')" '169650000|x46=0 x49=48 '
check 'P1 opens the list on the channel in use' "$(run "$P p1 down ok t:200 hz" 'x49=48')" '172450000|x46=0 x49=56 '
check 'an id above 15: 466.230 (17)' "$(run "$P p1 up ok t:200 hz" 'x49=48')" '466230000|x46=0 x49=136 '
check 'and back on it, the filter with it: 465.970 (16)' "$(run "$P hz" 'x46=12,x49=130')" '465970000|x46=12 x49=130 '
check 'P1 and Back: nothing changes' "$(run "$P p1 down down back hz" 'x49=48')" '169650000|x46=0 x49=48 '
check 'the list goes round: your VFO above the first' "$(run "$P p1 up ok t:200 hz" 'x49=8')" '145500000|x46=0 x49=120 '
check 'your VFO frequency: kept as such' "$(run "$P hz" 'x49=120')" '145500000|x46=0 x49=120 '
check 'the filter leaves the channel alone' "$(run "$P 1 2 hz" 'x49=48')" '169650000|x46=12 x49=50 '
check 'the channel leaves the filter alone' "$(run "$P p1 down ok t:200 hz" 'x46=12,x49=50')" '172450000|x46=12 x49=58 '
check 'the filter of 1.8 and before: as it was' "$(run "$P hz" 'x46=12,x49=2')" '152007500|x46=12 x49=2 '
check 'an id this version does not know: 152.0075' "$(run "$P hz" 'x49=248')" '152007500|x46=0 x49=248 '
check 'a page while the list is open: the list stays' "$(run "$P pagedemo t:200 down ok t:200 hz")" '466050000|x46=0 x49=16 '
check 'closed: your own frequency back' "$(run "$P p1 down ok t:200 back t:200 hz" 'x49=48')" '145500000|x46=0 x49=56 '
# deleting: three pages (3 the newest) and a DMR text; "pages" prints the Pager's list / the inbox
D='dmrmsg:2431111,1234567,0,HI open:212 t:200 page:1 page:2 page:3 t:200'
del() { SIM_FLASH="$tmp/no-flash.bin" SIM_POKE=x49=8 "$sim" "t:100 myid:1234567 $D $1 t:100 pages" "$tmp/screen.rgb565" 2>/dev/null | tr -d '\n'; }
I=$(del '' | sed 's/.* 1 *//; s/|//')	# the DMR text's sender as the inbox has it
check 'three pages, each in the inbox too' "$(del '')" "3 2 1 / 3 2 1 $I|"
check 'P2 and OK: the chosen one, and its copy' "$(del 'down p2 ok')" "3 1 / 3 1 $I|"
check 'twice: the next one is chosen' "$(del 'down p2 ok p2 ok')" "3 / 3 $I|"
check 'P2 held (it repeats): nothing is deleted' "$(del 'p2 p2 p2 p2 p2 p2')" "3 2 1 / 3 2 1 $I|"
check 'P2 and Back: nothing, and still in the Pager' "$(del 'p2 back p2 ok')" "2 1 / 2 1 $I|"
check 'P2 and another key: nothing, and the key does nothing' "$(del 'p2 down p2 ok')" "2 1 / 2 1 $I|"
check 'P2 and #: all pages, the DMR text stays' "$(del 'p2 #')" "/ $I|"
check 'while reading one: that one' "$(del 'down ok t:100 p2 ok')" "3 1 / 3 1 $I|"
check 'reading one, a page comes in: still that one' "$(del 'down ok t:100 page:4 t:100 p2 ok')" "4 3 1 / 4 3 1 $I|"
check 'the question is up, a page comes in: gone, OK deletes nothing' "$(del 'down p2 page:4 ok')" "4 3 2 1 / 4 3 2 1 $I|"
check 'no pages: P2 does nothing' "$(del 'p2 # p2 ok page:5')" "5 / 5 $I|"
# no pages: under the icon, what the channel in use is (the screen's rows 166-186: 240 pixels of 2 bytes each)
card() { run "$1" "$2" >/dev/null; dd if="$tmp/screen.rgb565" bs=480 skip=166 count=20 2>/dev/null | cksum; }
kpn=$(card "$P" 'x49=56')
check 'no pages: the channel in use, not one text for all' "$([ "$kpn" != "$(card "$P" 'x49=48')" ] && echo differs)" differs
check 'another channel chosen: its text at once' "$(card "$P p1 down ok t:200" 'x49=48')" "$kpn"
check 'all pages deleted: the text of the channel' "$(card "$P page:1 t:200 p2 # t:200" 'x49=56')" "$kpn"
# the table: every id once, 1 to 31
ids=$(sed -n '/^static const pager_ch_t/,/^};/p' "$(dirname "$0")/../src/ui/pager_view.c" | sed -n 's/^	{ *[0-9]*, *\([0-9]*\),.*/\1/p')
check 'ids: each once' "$(echo "$ids" | sort | uniq -d)" ''
check 'ids: 1 to 31' "$(for i in $ids; do [ "$i" -ge 1 ] && [ "$i" -le 31 ] || echo "$i"; done)" ''
echo "pager_test: $((n - fails)) of $n passed"
[ "$fails" = 0 ]
