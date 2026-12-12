#!/bin/sh
# Copyright (C) 2026 Manuel - EA7JRS. SPDX-License-Identifier: GPL-3.0-or-later
# Issue #74: the screens that change by themselves (each second or so) must not clear a part before drawing it again;
# the panel has no frame buffer, so a cleared part shows as a blink. SIM_FLICKER counts the pixels a redraw sets to a
# colour they had neither before nor after. Needs build/sim (make sim).
sim=${SIM:-build/sim}; fails=0; n=0
check() { n=$((n+1)); got=$(SIM_FLASH=/nonexistent SIM_FLICKER=1 $sim "$2" /tmp/flicker_test.rgb565 | tail -1)
	case "$got" in "flicker: 0 pixels"*) echo "ok   $1";; *) echo "FAIL $1: $got"; fails=$((fails+1));; esac; }
check "home, no GPS" "t:4000"
check "home with a fix (the GPS card each second)" "gps t:4000"
check "home, transmitting and back" "PTT t:2000 PTTUP t:1500"
check "home, scanning" "# t:3000"
check "Radio check" "open:109 t:4000"
check "GPS, searching" "open:217 t:4000"
check "GPS with a fix" "gps open:217 t:4000"
check "P25 app" "gps open:200 t:3000"
check "Clock and stopwatch" "gps open:214 ok t:3000"
check "DMR check" "open:110 t:3000"
echo "$n checks, $fails failed"; [ $fails = 0 ]
