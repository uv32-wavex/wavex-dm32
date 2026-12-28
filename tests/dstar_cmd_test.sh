#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# DIGITAL > Reflectors > Send Command on a D-STAR channel through a gateway (GitHub #283, needs build/sim): the URCALL sent.
# Rows: 0 Route (OK: Gateway), 4 Link reflector, 5 Send Command, 6 Unlink. Down in the command: REF > XRF > DCS > XLX > any.
sim=${SIM:-build/sim}; fails=0; n=0; tmp=$(mktemp -d); trap 'rm -r "$tmp"' EXIT
C="down down down down down ok"
run() { SIM_FLASH=/nonexistent SIM_POKE="v0=8,f=1" "$sim" "mycall vfo:438500000 open:245 t:300 ok t:200 $1" "$tmp/s" | tr -d '\n'; }
ur() { run "$1 t:300 dstartx" | sed 's/.*|\([^|]*\)|$/\1/'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2', want '$3'"; fails=$((fails+1)); fi; }
N="$(ur "")"					# nothing sent
check "REF 030 C: linked, the L added" "$(ur "$C 0 3 0 2 2 2 ok")" "REF030CL"
check "digits are digits, the same one twice too" "$(ur "$C 0 0 1 2 ok")" "REF001AL"
check "the module's key like the last digit's" "$(ur "$C 0 3 3 3 ok")" "REF033DL"
check "down: XRF" "$(ur "$C down 0 1 2 2 2 ok")" "XRF012BL"
check "down down: DCS" "$(ur "$C down down 0 0 6 2 2 ok")" "DCS006BL"
check "three down: XLX" "$(ur "$C down down down 3 0 7 3 ok")" "XLX307DL"
check "P2 and P1 pick too" "$(ur "$C p2 p2 p1 0 1 2 2 ok")" "XRF012AL"
check "the kind changed after typing keeps the digits" "$(ur "$C 0 3 0 2 down ok")" "XRF030AL"
check "another module key replaces the letter" "$(ur "$C 0 3 0 2 4 ok")" "REF030GL"
check "# deletes" "$(ur "$C 0 3 1 # 0 2 # 3 ok")" "REF030DL"
check "no module: not sent" "$(ur "$C 0 3 0 ok")" "$N"
check "two digits: not sent" "$(ur "$C 0 3 ok")" "$N"
check "any: U alone goes in the 8th place" "$(ur "$C up 8 8 ok")" "       U"
check "any: I and E too" "$(ur "$C up 4 4 4 ok")$(ur "$C up 3 3 ok")" "       I       E"
check "any: other text from the 1st place" "$(ur "$C up 2 2 2 7 7 ok")" "CQ      "
check "any: empty not sent" "$(ur "$C up ok")" "$N"
# a transmission takes about 4 s to end here; Unlink from the row below in between shows that the last one is a new one
W="t:6000"
check "after sending, the list is on Command again: down is Unlink" "$(ur "$C 0 3 0 2 ok $W down ok")" "       U"
check "after sending it starts empty: OK alone sends nothing" "$(ur "$C 0 3 0 2 ok $W down ok $W up ok ok")" "       U"
check "and takes a new one, from REF again" "$(ur "$C down 0 3 0 2 ok $W ok 0 0 1 3 ok")" "REF001DL"
check "any: empty again too" "$(ur "$C up 2 2 2 ok $W ok up 8 8 ok")" "       U"
check "a hint gone: still typing" "$(ur "$C 0 3 0 ok $W 2 ok")" "REF030AL"
check "Back leaves it: empty the next time, on the same row" "$(ur "$C 0 3 0 2 back ok 0 0 1 3 ok")" "REF001DL"
check "the rows below still work: Unlink" "$(ur "down $C")" "       U"
check "opened again: from the first row" "$(ur "$C 0 3 0 2 ok $W open:245 down down down down down down ok")" "       U"
echo "dstar_cmd_test: $n checks, $fails failed"; exit $((fails > 0))
