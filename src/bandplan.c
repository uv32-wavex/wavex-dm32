// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: the IARU band plans for 2 m and 70 cm: Region 1 (VHF Handbook 10.03, February 2026, sections 7.4
// and 7.5), Region 2 (IARU Region 2 band plan, in effect since 14 October 2016) and Region 3 (Document R3-004
// rev. 2, 3 September 2019). Each segment: its edges, the kinds of
// this radio's transmissions it takes, its widest signal (0: no limit) and whether the radio may send there by
// itself. The DM-32's FM and digital voice are 11 to 12.5 kHz wide (FM wide: 16 kHz), so the CW / SSB / MGM and beacon
// segments (500 Hz to 2.7 kHz) take none of them.
#include "bandplan.h"

typedef struct { uint32_t lo, hi; uint8_t kinds, autom; uint16_t bw_khz; const char *what; } seg_t;
#define ALL (BP_FM | BP_DV | BP_DATA | BP_TONE)
#define VOICE (BP_FM | BP_DV)
static const seg_t r1[] = {
	// 144-146 MHz (7.4)
	{ 144000000, 144500000, 0, 0, 0, "CW / SSB / beacons segment" },
	{ 144500000, 144794000, ALL, 0, 20, "All-mode segment (no unattended)" },	// (f) no unmanned stations
	{ 144794000, 144962500, BP_DATA, 1, 12, "Data segment (APRS 144.800)" },	// MGM and digital communications
	{ 144962500, 144975000, 0, 0, 0, "Guard (not in the plan)" },
	{ 144975000, 145194000, VOICE, 0, 12, "Repeater inputs (FM / DV)" },
	{ 145194000, 145206000, VOICE, 0, 12, "Space communication (FM / DV)" },	// 145.200 (p)
	{ 145206000, 145562500, VOICE | BP_TONE, 0, 12, "FM / DV simplex" },
	{ 145562500, 145575000, VOICE | BP_TONE, 0, 12, "FM / DV simplex" },	// (the plan's 145.5625 to 145.575)
	{ 145575000, 145793500, VOICE, 0, 12, "Repeater outputs (FM / DV)" },	// (d) established simplex on them may stay
	{ 145793500, 145806000, VOICE, 0, 12, "Space communication (FM / DV)" },	// 145.800 (p)
	{ 145806000, 146000001, ALL, 1, 12, "Satellite segment" },		// all mode; APRS by satellite 145.825
	// 430-440 MHz (7.5)
	{ 430000000, 432000000, ALL, 1, 0, "All modes (national planning)" },
	{ 432000000, 432500000, 0, 0, 0, "CW / SSB / beacons segment" },		// 2700 Hz; beacons and EMGM 500 Hz
	{ 432500000, 433000000, ALL, 1, 0, "All modes (APRS 432.500)" },
	{ 433000000, 433387500, VOICE, 0, 0, "Repeater inputs (FM / DV)" },
	{ 433387500, 433600000, VOICE | BP_TONE | BP_DATA, 0, 0, "FM / DV simplex (SSTV 433.400)" },
	{ 433600000, 435000000, ALL, 1, 0, "All modes" },				// digital communications, 434.000 experiments, LoRa
	{ 435000000, 438000000, ALL, 1, 0, "Satellite segment" },			// satellite service; 436-438 DATV / data too
	{ 438000000, 440000001, ALL, 1, 0, "All modes" },
};
#define NR1 ((int)(sizeof r1 / sizeof r1[0]))
// Region 2: "DM" (digital modes) is data; automatic data stations (ACDS) only where the plan names them, and the
// satellite and local-option segments; 144.490 takes FM voice up to the ISS (note 2). Its 12 kHz is the width at the
// -6 dB points, which 5 kHz FM (the 25 kHz channels of the Americas, 146.520) stays within: no FM-wide limit here.
static const seg_t r2[] = {
	{ 144000000, 144360000, 0, 0, 0, "CW / SSB / weak signal segment" },
	{ 144360000, 144400000, BP_DATA, 1, 0, "Data segment (APRS 144.390)" },	// DM, ACDS
	{ 144400000, 144487500, 0, 0, 0, "Beacons segment" },
	{ 144487500, 144492500, BP_FM, 0, 0, "ISS FM uplink" },			// note 2
	{ 144492500, 144500000, 0, 0, 0, "Beacons segment" },
	{ 144500000, 144600000, ALL, 1, 0, "Local option" },
	{ 144600000, 144900000, VOICE, 0, 0, "Repeater inputs (FM / DV)" },
	{ 144900000, 145000000, VOICE, 0, 0, "FM / DV weak signal" },
	{ 145000000, 145100000, ALL, 1, 0, "All modes (ACDS, gateways)" },
	{ 145100000, 145200000, ALL, 1, 0, "Local option" },
	{ 145200000, 145500000, VOICE, 0, 0, "Repeater outputs (FM / DV)" },
	{ 145500000, 145790000, ALL, 0, 0, "All modes" },
	{ 145790000, 145800000, 0, 0, 0, "Guard band" },
	{ 145800000, 146000000, ALL, 1, 0, "Satellite segment" },
	{ 146000000, 146390000, VOICE, 0, 0, "Repeater inputs (FM / DV)" },
	{ 146390000, 146600000, VOICE | BP_TONE, 0, 0, "FM / DV simplex (146.520)" },
	{ 146600000, 146990000, VOICE, 0, 0, "Repeater outputs (FM / DV)" },
	{ 146990000, 147400000, VOICE, 0, 0, "Repeater inputs (FM / DV)" },
	{ 147400000, 147590000, VOICE | BP_TONE, 0, 0, "FM / DV simplex" },
	{ 147590000, 148000001, VOICE, 0, 0, "Repeater outputs (FM / DV)" },
	{ 420000000, 432000000, 0, 0, 0, "ATV segment" },
	{ 432000000, 433000000, 0, 0, 0, "CW / SSB / weak signal segment" },
	{ 433000000, 433050000, BP_DATA, 1, 0, "Data segment (ACDS)" },
	{ 433050000, 433100000, ALL, 1, 0, "Internet voice gateways" },
	{ 433100000, 435000000, ALL, 1, 0, "Local option" },
	{ 435000000, 438000000, ALL, 1, 0, "Satellite segment" },
	{ 438000000, 450000001, ALL, 1, 0, "Local option" },
};
#define NR2 ((int)(sizeof r2 / sizeof r2[0]))

// Region 3, Document R3-004 rev. 2 (3 September 2019): 25 kHz all modes outside the narrow weak-signal slices.
// 144.390 / 144.640 (national APRS) and 144.800 / 145.825 (suggested APRS) all fall in all-mode segments.
static const seg_t r3[] = {
	{ 144000000, 144035000, 0, 0, 0, "Narrowband digimodes / EME (2.7 kHz)" },	// note 1: satellites keep 144.0025 clear
	{ 144035000, 145800000, ALL, 1, 0, "All modes" },
	{ 145800000, 146000000, ALL, 1, 0, "Satellite segment" },
	{ 146000000, 148000001, ALL, 1, 0, "All modes" },
	{ 430000000, 431900000, ALL, 1, 0, "All modes" },
	{ 431900000, 432240000, 0, 0, 0, "EME / weak signal (2.7 kHz)" },
	{ 432240000, 435000000, ALL, 1, 0, "All modes" },
	{ 435000000, 438000000, ALL, 1, 0, "Satellite segment" },	// note 2: non-interference basis
	{ 438000000, 440000001, ALL, 1, 0, "All modes" },
};
#define NR3 ((int)(sizeof r3 / sizeof r3[0]))

int bandplan_ok(int region, uint32_t hz, int kind, int wide, int automatic, const char **why)
{
	if (region < 1 || region > 3) return 1;		// region not known: only the bands are checked
	const seg_t *t = region == 1 ? r1 : region == 2 ? r2 : r3; int nt = region == 1 ? NR1 : region == 2 ? NR2 : NR3;
	for (int i = 0; i < nt; i++) {
		const seg_t *s = &t[i];
		if (hz < s->lo || hz >= s->hi) continue;
		const char *no = 0;
		if (!(s->kinds & kind)) no = s->what;
		else if (automatic && !s->autom) no = s->what;
		else if (wide && (kind & (BP_FM | BP_TONE)) && s->bw_khz && s->bw_khz < 16) no = "FM wide (25 kHz): the plan says 12 kHz";
		if (no && why) *why = no;
		return !no;
	}
	return 1;					// outside the plan's 2 m / 70 cm: not this plan's
}
