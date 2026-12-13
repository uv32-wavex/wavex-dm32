// Copyright (C) 2026 Manuel - EA7JRS. SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: Golay (23,12) and (24,12) with soft decision (Chase), shared by the AMBE+2 voice (NXDN, dPMR), M17's
// LICH and P25. Code words as the firmware keeps them: the 12 data bits on top; (23,12) = data << 11 | parity (the
// polynomial 0xC75); (24,12) = that << 1 | the overall parity bit.
#pragma once
#include <stdint.h>
uint32_t golay23_e(uint32_t syn);	// the error pattern (weight <= 3) of a syndrome (golay23_tab.h)
uint32_t golay_par23(uint32_t d);	// the 11 parity bits of 12 data bits
// Soft decision: r[b] is how sure bit b of the received word y is (b = 0 the last bit; fsk4.c's scale, 0..15, 5 a clean
// symbol's; 0 / null: hard decision). The four least sure bits are tried both ways, each try is decoded, and the code
// word that needs the least sureness changed is kept. n: 23 or 24. Returns the 12 data bits; *sure gets how many bits
// it changed that were sure (GOLAY_SURE or more), *cost the sureness it changed in all
#ifndef GOLAY_SURE
#define GOLAY_SURE 3
#endif
#ifndef GOLAY_MAXCOST
#define GOLAY_MAXCOST 8			// changing more than this: the word is taken as damaged (the frame repeat rules)
#endif
uint32_t golay_chase(uint32_t y, int n, const uint8_t *r, int *sure, int *cost);
