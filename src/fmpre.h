// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: FM radio presets. 10 slots of 2 bytes in saved.x[205..224]: the frequency in 100 kHz (650..1080), 0 empty.
// Kept packed: slot n is empty from the first empty one on, so a list is just 0..count-1.
#pragma once
#include <stdint.h>
#define FMP_N 10
static inline int fmp_get(const uint8_t *x, int i) { return x[2 * i] | x[2 * i + 1] << 8; }
static inline int fmp_count(const uint8_t *x) { int n = 0; while (n < FMP_N && fmp_get(x, n)) n++; return n; }
// add a frequency (kHz): its place (1 on), -1 already there (as -place), 0 full or out of range
static inline int fmp_add(uint8_t *x, uint32_t khz)
{
	int v = (int)(khz / 100), n = fmp_count(x);
	if (v < 650 || v > 1080) return 0;
	for (int i = 0; i < n; i++) if (fmp_get(x, i) == v) return -(i + 1);
	if (n == FMP_N) return 0;
	x[2 * n] = (uint8_t)v; x[2 * n + 1] = (uint8_t)(v >> 8);
	return n + 1;
}
static inline void fmp_del(uint8_t *x, int i)
{
	int n = fmp_count(x);
	for (; i < n - 1; i++) { x[2 * i] = x[2 * i + 2]; x[2 * i + 1] = x[2 * i + 3]; }
	if (n) x[2 * n - 2] = x[2 * n - 1] = 0;
}
