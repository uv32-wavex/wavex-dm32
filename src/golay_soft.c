// Copyright (C) 2026 Manuel - EA7JRS. SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: Golay with soft decision (golay_soft.h)
#include "golay_soft.h"
#include "golay23_tab.h"

uint32_t golay23_e(uint32_t syn) { return golay23_err[syn & 0x7FF]; }
uint32_t golay_par23(uint32_t d)
{
	uint32_t r = (d & 0xFFF) << 11;
	for (int b = 22; b >= 11; b--) if (r & (1u << b)) r ^= 0xC75u << (b - 11);
	return r & 0x7FF;
}
static int ones(uint32_t v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }
static uint32_t fix23(uint32_t z) { return z ^ golay23_err[(z & 0x7FF) ^ golay_par23((z >> 11) & 0xFFF)]; }	// the nearest code word
static uint32_t code(uint32_t c23, int n) { return n == 24 ? c23 << 1 | (uint32_t)(ones(c23) & 1) : c23; }

uint32_t golay_chase(uint32_t y, int n, const uint8_t *r, int *sure, int *cost)
{
	uint32_t m = n == 24 ? 0xFFFFFFu : 0x7FFFFFu;
	y &= m;
	int lb[4] = { 0, 1, 2, 3 }, tries = 16;
	if (r) {
		for (int i = 0; i < 4; i++) for (int j = i + 1; j < 4; j++) if (r[lb[j]] < r[lb[i]]) { int t = lb[i]; lb[i] = lb[j]; lb[j] = t; }
		for (int b = 4; b < n; b++) if (r[b] < r[lb[3]]) {	// lb kept sorted, least sure first
			int k = 3; while (k > 0 && r[b] < r[lb[k - 1]]) { lb[k] = lb[k - 1]; k--; } lb[k] = b;
		}
	} else tries = 1;
	uint32_t best = 0; int bc = 1 << 30;
	for (int t = 0; t < tries; t++) {
		uint32_t z = y;
		for (int k = 0; k < 4; k++) if (t >> k & 1) z ^= 1u << lb[k];
		uint32_t c = code(fix23(n == 24 ? z >> 1 : z), n), dif = c ^ y;
		int cc = 0;
		while (dif) { int b = __builtin_ctz(dif); cc += r ? r[b] + 1 : 1; dif &= dif - 1; }
		if (cc < bc) { bc = cc; best = c; }
	}
	uint32_t dif = best ^ y; int s = 0;
	while (dif) { int b = __builtin_ctz(dif); if (!r || r[b] >= GOLAY_SURE) s++; dif &= dif - 1; }
	if (sure) *sure = s;
	if (cost) *cost = bc;
	return (best >> (n == 24 ? 12 : 11)) & 0xFFF;
}
