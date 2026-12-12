// Copyright (C) 2026 Manuel - EA7JRS. SPDX-License-Identifier: GPL-3.0-or-later
// The IARU Region 1 band plan checks (bandplan.c) against VHF Handbook 10.03 sections 7.4 and 7.5
#include <stdio.h>
#include "bandplan.h"
static int fails, n;
static void ok(int c, const char *what) { n++; if (c) printf("ok   %s\n", what); else { fails++; printf("FAIL %s\n", what); } }
int main(void)
{
	const char *w = 0;
	ok(bandplan_ok(1, 145500000, BP_FM, 0, 0, 0), "FM voice on 145.500 (FM calling)");
	ok(bandplan_ok(1, 145375000, BP_DV, 0, 0, 0), "digital voice on 145.375 (DV calling)");
	ok(!bandplan_ok(1, 145500000, BP_FM, 1, 0, &w), "FM wide on 145.500: the plan says 12 kHz");
	ok(!bandplan_ok(1, 144300000, BP_FM, 0, 0, &w), "FM on 144.300: the SSB segment");
	ok(!bandplan_ok(1, 144050000, BP_TONE, 0, 1, 0), "a CW beacon (FM tone) on 144.050: not FM's");
	ok(!bandplan_ok(1, 144450000, BP_DATA, 0, 1, 0), "data in the beacon segment 144.400-144.490");
	ok(bandplan_ok(1, 144800000, BP_DATA, 0, 1, 0), "APRS on 144.800, by itself");
	ok(!bandplan_ok(1, 144800000, BP_FM, 0, 0, 0), "FM voice on 144.800: the data segment");
	ok(!bandplan_ok(1, 145000000, BP_DATA, 0, 1, 0), "APRS on a repeater input 145.000");
	ok(bandplan_ok(1, 145600000, BP_FM, 0, 0, 0), "FM to a repeater output channel 145.600 (simplex may stay)");
	ok(!bandplan_ok(1, 144600000, BP_DATA, 0, 1, 0), "an unattended station in the all-mode segment 144.600 (f)");
	ok(bandplan_ok(1, 144600000, BP_DATA, 0, 0, 0), "data by hand on 144.600 (data centre)");
	ok(bandplan_ok(1, 145825000, BP_DATA, 0, 1, 0), "APRS by satellite 145.825");
	ok(!bandplan_ok(1, 432200000, BP_FM, 0, 0, 0), "FM on 432.200: the SSB segment");
	ok(!bandplan_ok(1, 432450000, BP_TONE, 0, 1, 0), "a beacon on 432.450 (beacons exclusive, 500 Hz)");
	ok(bandplan_ok(1, 432500000, BP_DATA, 0, 1, 0), "APRS on 432.500");
	ok(bandplan_ok(1, 433500000, BP_FM, 1, 0, 0), "FM wide on 433.500 (no bandwidth limit there)");
	ok(!bandplan_ok(1, 433100000, BP_DATA, 0, 1, 0), "data on a repeater input 433.100");
	ok(bandplan_ok(1, 433400000, BP_DATA, 0, 0, 0), "SSTV / image data on 433.400");
	ok(bandplan_ok(1, 438500000, BP_DV, 0, 0, 0), "digital voice on 438.500");
	ok(bandplan_ok(1, 430500000, BP_DV, 0, 0, 0), "430.500 (national planning)");
	ok(!bandplan_ok(2, 144300000, BP_FM, 0, 0, 0), "Region 2: FM on 144.300 (SSB calling)");
	ok(bandplan_ok(2, 144390000, BP_DATA, 0, 1, 0), "Region 2: APRS on 144.390, by itself (ACDS)");
	ok(bandplan_ok(2, 146520000, BP_FM, 0, 0, 0), "Region 2: FM calling 146.520");
	ok(bandplan_ok(2, 146520000, BP_FM, 1, 0, 0), "Region 2: FM wide on 146.520 (12 kHz at -6 dB)");
	ok(!bandplan_ok(1, 145500000, BP_FM, 1, 0, 0), "Region 1: FM wide on 145.500 (12 kHz)");
	ok(!bandplan_ok(2, 146520000, BP_DATA, 0, 1, 0), "Region 2: data on 146.520");
	ok(bandplan_ok(2, 144490000, BP_FM, 0, 0, 0), "Region 2: FM to the ISS on 144.490 (note 2)");
	ok(!bandplan_ok(2, 145795000, BP_FM, 0, 0, 0), "Region 2: the guard band 145.790-145.800");
	ok(bandplan_ok(2, 145825000, BP_DATA, 0, 1, 0), "Region 2: APRS by satellite 145.825");
	ok(!bandplan_ok(2, 425000000, BP_FM, 0, 0, 0), "Region 2: 425 MHz is the ATV segment");
	ok(bandplan_ok(2, 446000000, BP_FM, 1, 0, 0), "Region 2: 446.000 (local option)");
	ok(!bandplan_ok(3, 144030000, BP_FM, 0, 0, 0), "Region 3: FM on 144.030 (EME / narrowband)");
	ok(bandplan_ok(3, 144390000, BP_DATA, 0, 1, 0), "Region 3: APRS on 144.390 (MARTS, RAST, ORARI)");
	ok(bandplan_ok(3, 144640000, BP_DATA, 0, 1, 0), "Region 3: APRS on 144.640");
	ok(bandplan_ok(3, 146500000, BP_FM, 1, 0, 0), "Region 3: FM wide on 146.500 (25 kHz)");
	ok(!bandplan_ok(3, 432000000, BP_DV, 0, 0, 0), "Region 3: DV on 432.000 (EME)");
	ok(bandplan_ok(3, 439000000, BP_DV, 0, 0, 0), "Region 3: DV on 439.000");
	ok(bandplan_ok(0, 144300000, BP_FM, 0, 0, 0), "region not known: not checked here");
	ok(bandplan_ok(1, 446006250, BP_FM, 0, 0, 0), "outside 144-146 / 430-440: not this plan's");
	printf("%d checks, %d failed\n", n, fails);
	return fails != 0;
}
