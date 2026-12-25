#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# The country of a DMR ID (format.c, dmr_cty: the first 3 of 7 digits): the ITU mobile country codes, and the extra
# blocks RadioID hands out beyond them (USA 110-115 and 320-329, Canada 102, Italy 223-224, ...). One ID per block.
# "cty:<id>" prints "CC Name|", "-|" if not known. Needs build/sim.
sim=${SIM:-build/sim}; fails=0; n=0
check() { n=$((n+1)); got=$(SIM_FLASH=/nonexistent $sim "cty:$2" /tmp/country_test.rgb565 2>/dev/null | tr -d '\n'); if [ "$got" = "$3|" ]; then echo "ok   $1"; else echo "FAIL $1: got $got, want $3"; fails=$((fails+1)); fi; }
check "an ITU code" 2041234 "NL Netherlands"
check "USA 310" 3101234 "US USA"
check "USA 110-115" 1101234 "US USA"
check "USA 115" 1151234 "US USA"
check "USA 320-329" 3201234 "US USA"
check "USA 323" 3231234 "US USA"
check "USA 329" 3291234 "US USA"
check "Canada 102" 1021234 "CA Canada"
check "Spain 215" 2151234 "ES Spain"
check "Italy 223" 2231234 "IT Italy"
check "Italy 224" 2241234 "IT Italy"
check "UK 236" 2361234 "GB UK"
check "UK 237" 2371234 "GB UK"
check "UAE 430" 4301234 "AE UAE"
check "UAE 431" 4311234 "AE UAE"
check "China 461" 4611234 "CN China"
check "Guam 535" 5351234 "GU Guam"
check "Kiribati 545" 5451234 "KI Kiribati"
check "Cook Islands 548" 5481234 "CK Cook Islands"
check "Micronesia 550" 5501234 "FM Micronesia"
check "Palau 552" 5521234 "PW Palau"
check "Central Africa 623" 6231234 "CF Central Africa"
check "Equatorial Guinea 627" 6271234 "GQ Eq. Guinea"
check "Seychelles 633" 6331234 "SC Seychelles"
check "Djibouti 638" 6381234 "DJ Djibouti"
check "Ascension 658" 6581234 "SH Ascension"
check "376 is the US Virgin Islands in the ID list" 3761234 "VI US Virgin Is."
check "Macao stays 455" 4551234 "MO Macao"
check "a 6-digit ID has no country" 310123 "-"
check "an unused block" 1001234 "-"
echo "country_test: $((n - fails)) of $n passed"
[ "$fails" = 0 ]
