#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Simulated 433.9200 MHz ISM433 & 403.000 MHz RSonde RF baseband signal tests in the PC simulator.
# Needs build/sim (make sim).
set -e
sim=${SIM:-build/sim}
fails=0; n=0

check() {
	n=$((n+1))
	got=$(SIM_FLASH=/nonexistent $sim "$2" "$4")
	case "$got" in
		*"$3"*) echo "ok   $1" ;;
		*) echo "FAIL $1"; echo "  got  $got"; echo "  want *$3*"; fails=$((fails+1)) ;;
	esac
}

# 1. ISM433 @ 433.9200 MHz (A_ISM433 = 47 -> open:247)
check "ISM433 433.9200 MHz Nexus-TH" \
	"open:247 ismair:nexus ismstat" \
	"ISM|Nexus-TH|0x42|225|50|1|1|" \
	"build/sim_ism433_nexus.rgb565"

check "ISM433 433.9200 MHz Oregon v2.1" \
	"open:247 ismair:oregon ismstat" \
	"ISM|Oregon-THGR122N|0xA4|225|50|1|1|" \
	"build/sim_ism433_oregon.rgb565"

check "ISM433 433.9200 MHz Prologue-TH" \
	"open:247 ismair:prologue ismstat" \
	"ISM|Prologue-TH|0x52|225|50|1|1|" \
	"build/sim_ism433_prologue.rgb565"

check "ISM433 433.9200 MHz EV1527" \
	"open:247 ismair:ev1527 ismstat" \
	"ISM|EV1527-Remote|0xA55A0|-32768|255|0|1|" \
	"build/sim_ism433_ev1527.rgb565"

# Switch to channel 8 (2-FSK 4k8): 2 steps up from ch 0 (wraps 0->9->8)
check "ISM433 433.9200 MHz 2-FSK 4800" \
	"open:247 up up ismair:fsk4800 ismstat" \
	"ISM|FSK-NB-TH|0x42|225|50|1|1|" \
	"build/sim_ism433_fsk.rgb565"

check "ISM433 433.9200 MHz History Page" \
	"open:247 down ismair:nexus down ismair:oregon down down down down down ismair:prologue p1 down ismhist" \
	"ISMHIST|3|Prologue-TH,Oregon-THGR122N,Nexus-TH|" \
	"build/sim_ism433_hist.rgb565"

check "ISM433 433.9200 MHz History Clear" \
	"open:247 ismair:nexus ismair:oregon p1 * ismhist" \
	"ISMHIST|0||" \
	"build/sim_ism433_hist_clr.rgb565"

# 2. RSonde @ 403.000 MHz (A_SONDE = 48 -> open:248)
check "RSonde 403.000 MHz RS41-SG" \
	"gpsat:44.4000,26.1000 open:248 sondeair:rs41 sondestat" \
	"SONDE|RS41-SG|S4310512|4442680|2610249|12449|11|1|" \
	"build/sim_sonde403_rs41.rgb565"

# Switch RSonde type: RS41(0) -> RS92(1) -> DFM(2) -> M10(3) via p2
check "RSonde 403.000 MHz DFM17" \
	"gpsat:44.4000,26.1000 open:248 p2 p2 sondeair:dfm sondestat" \
	"SONDE|DFM17|DFM-00074565|" \
	"build/sim_sonde403_dfm.rgb565"

check "RSonde 403.000 MHz M10" \
	"gpsat:44.4000,26.1000 open:248 p2 p2 p2 sondeair:m10 sondestat" \
	"SONDE|M10|M10-123456|4500000|2250000|12345|10|1|" \
	"build/sim_sonde403_m10.rgb565"

check "RSonde 403.000 MHz iMet-4" \
	"gpsat:44.4000,26.1000 open:248 p2 p2 p2 p2 p2 sondeair:imet4 sondestat" \
	"SONDE|iMet-4|iMet-4|4442679|2610250|5500|9|2|" \
	"build/sim_sonde403_imet4.rgb565"

check "RSonde 403.000 MHz History Page" \
	"gpsat:44.4000,26.1000 open:248 sondeair:rs41 p2 p2 sondeair:dfm p2 sondeair:m10 ok down sondehist" \
	"SONDEHIST|3|M10:M10-123456,DFM17:DFM-00074565,RS41-SG:S4310512|" \
	"build/sim_sonde403_hist.rgb565"

check "RSonde 403.000 MHz History Clear" \
	"gpsat:44.4000,26.1000 open:248 sondeair:rs41 ok * sondehist" \
	"SONDEHIST|0||" \
	"build/sim_sonde403_hist_clr.rgb565"

if [ "${SHOT:-0}" = "1" ]; then
	python3 tools/shot.py build/ism_sonde_sim_preview.png build/sim_ism433_nexus.rgb565 build/sim_sonde403_rs41.rgb565
fi

echo "$n checks, $fails failed"
[ $fails = 0 ]
