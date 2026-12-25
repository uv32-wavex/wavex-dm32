#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# The DMR talker alias of a caller not in the ID list, read as callsign and name (alias_call, format.c): its first word
# is a callsign when it looks like one, the rest is the name; other text is not. "ta:<alias>" prints "CALL=name|", or
# "-|" when the first word is no callsign; _ stands for a space. Needs build/sim.
sim=${SIM:-build/sim}; fails=0; n=0
run() { SIM_FLASH=/nonexistent $sim "ta:$1" /tmp/alias_test.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); got=$(run "$2"); if [ "$got" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $got, want $3"; fails=$((fails+1)); fi; }
check "callsign and name" "N0CALL_Joe" "N0CALL=Joe|"
check "a dash between them" "PD2EMC_-_Einstein" "PD2EMC=Einstein|"
check "/P and a comma" "DL1ABC/P,Hans" "DL1ABC/P=Hans|"
check "a country prefix in front" "PA/DL1ABC_Hans" "PA/DL1ABC=Hans|"
check "a callsign alone" "2E0ABC" "2E0ABC=|"
check "a digit first" "3DA0XX_Sipho" "3DA0XX=Sipho|"
check "lower case: the callsign in capitals" "pd2emc_einstein" "PD2EMC=einstein|"
check "an APRS-style SSID is no name" "PD2EMC-9_Einstein" "PD2EMC=Einstein|"
check "spaces in front, a colon" "__K1ABC:Bob" "K1ABC=Bob|"
check "a name of two words" "VK2ABC_John_Smith" "VK2ABC=John Smith|"
check "three characters" "N0C" "N0C=|"
check "not a callsign: a digit at the end" "MOBILE2" "-|"
check "not a callsign: no letter after the digits" "BOB123_x" "-|"
check "not a callsign: a talk group" "TG91_net" "-|"
check "not a callsign: a name" "Joe" "-|"
check "not a callsign: an ID" "1234567" "-|"
check "not a callsign: free text" "Repeater_2" "-|"
check "not a callsign: a long part after the slash" "PA/DL1ABC/MOBILE_Hans" "-|"
check "not a callsign: eight characters" "AB1CDEFG_Joe" "-|"
echo "alias_test: $((n - fails)) of $n passed"
[ "$fails" = 0 ]
