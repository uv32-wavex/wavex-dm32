// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: what may be sent where in the 2 m and 70 cm amateur bands, by the IARU band plan of the region
// (Region 1: VHF Handbook 10.03, February 2026; Region 2: its band plan of 2016; Region 3: R3-004 rev. 2, 2019). The radio's own kinds of transmission:
#pragma once
#include <stdint.h>
enum { BP_FM = 1, BP_DV = 2, BP_DATA = 4, BP_TONE = 8 };	// FM voice, digital voice, data (APRS, SSDV, text), FM tones (CW beacon, fox)
// 1: allowed. 0: not, and *why (if given) says which segment it is. wide: 25 kHz FM. automatic: sent by the radio
// itself (beacons, digipeating). Outside the region's plan (or region 0, not known) only the ITU band is checked
// elsewhere: this answers 1.
int bandplan_ok(int region, uint32_t hz, int kind, int wide, int automatic, const char **why);
