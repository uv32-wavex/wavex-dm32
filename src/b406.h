// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: Cospas-Sarsat 406 MHz distress beacons, first generation (EPIRB, ELT, PLB), from the flat discriminator
// audio (8 kHz), as the APRS LoRa+ app decodes them (its Beacon406). Second-generation beacons (spread spectrum) are not
// decoded.
#pragma once
#include <stdint.h>

#define B406_TUNE_HZ 406031000u		// with FM wide, 406.025 to 406.037 MHz (406.022 and 406.040 at the edges)
#define NB406 6				// beacons kept (one per identification)

typedef struct {
	uint8_t packed[18];		// the message's bits, bit 1 first (the top bit of packed[0])
	uint8_t longmsg, selftest, user, test, has_pos, src, homing;	// src: 0 none, 1 internal GNSS, 2 external
	uint8_t bch1, bch2, fixed;	// bch2: 2 = short message (none); fixed: bits corrected
	uint16_t country, code;
	int32_t lat_e5, lon_e5;		// degrees x 100000 (has_pos)
	char hexid[16], hex[37];	// the 15-hex identification; bits 25 to the end in hexadecimal
	const char *type, *proto;
	char id[24];
} b406_msg_t;

typedef struct { b406_msg_t m; uint16_t bursts; uint32_t first_s, last_s; } b406_beacon_t;	// seconds since start
extern b406_beacon_t b406_list[NB406];
extern int nb406;
extern uint32_t b406_syncs, b406_bad;	// frame syncs seen, messages that failed their BCH

void b406_parse(const uint8_t *bits, int nbits, b406_msg_t *m);	// bits from bit 1, 112 or 144
int b406_valid(const b406_msg_t *m);	// BCH right
int b406_distress(const b406_msg_t *m);	// a real alert: valid, not a self-test, not a test protocol
void b406_reset(void);
void b406_samples(const int16_t *x, int n);
void b406_tick_s(uint32_t s);		// the clock for first / last heard
int b406_new(void);			// index of a beacon heard since the last call (alerts first), or -1
void b406_inject(const uint8_t *bits, int nbits);	// a message as if heard (tests, pictures)
// tests (the PC): a message built and sealed (BCH), 144 bits from bit 1
void b406_build_mmsi(uint8_t *b, int country, uint32_t mmsi6, int32_t lat_e5, int32_t lon_e5, int has_pos, int selftest);
