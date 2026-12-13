// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the DMR AMBE+2 frame. Parameter bits 0-11 in C0, an extended Golay (24,12) word; bits 12-23 in C1, a
// Golay (23,12) word scrambled by a sequence seeded from C0's data; bits 24-34 in C2 and 35-48 in C3, unprotected.
// Code word bits are sent in order C0..C3, most significant first; the n-th goes to air bit 4 (n mod 18) + n / 18.
#include "ambe.h"
#include "golay_soft.h"
#include "mini.h"

#define POLY 0xC75u		// x^11 + x^10 + x^6 + x^5 + x^4 + x^2 + 1
static const uint8_t len[4] = { 24, 23, 11, 14 };

static int ones(uint32_t v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }
static uint32_t par23(uint32_t d)
{
	uint32_t r = (d & 0xFFF) << 11;
	for (int b = 22; b >= 11; b--) if (r & (1u << b)) r ^= POLY << (b - 11);
	return r & 0x7FF;
}
static uint32_t g23(uint32_t d) { return (d & 0xFFF) << 11 | par23(d); }
static uint32_t g24(uint32_t d) { uint32_t c = g23(d); return c << 1 | (ones(c) & 1); }

// Correct up to three errors in the data word by trying the error patterns that explain the syndrome
static int fixup(uint32_t d, uint32_t syn, int ext, uint32_t *out)
{
	uint32_t row[12];
	for (int i = 0; i < 12; i++) row[i] = ext ? g24(1u << i) & 0xFFF : par23(1u << i);
	if (ones(syn) <= 3) { *out = d; return ones(syn); }
	for (int i = 0; i < 12; i++) { uint32_t s = syn ^ row[i]; if (ones(s) <= 2) { *out = d ^ (1u << i); return 1 + ones(s); } }
	for (int i = 0; i < 12; i++) for (int j = i + 1; j < 12; j++) { uint32_t s = syn ^ row[i] ^ row[j]; if (ones(s) <= 1) { *out = d ^ (1u << i) ^ (1u << j); return 2 + ones(s); } }
	for (int i = 0; i < 12; i++) for (int j = i + 1; j < 12; j++) for (int k = j + 1; k < 12; k++)
		if (!(syn ^ row[i] ^ row[j] ^ row[k])) { *out = d ^ (1u << i) ^ (1u << j) ^ (1u << k); return 3; }
	*out = d;
	return -1;
}
static uint32_t mask(uint32_t c0d)	// the scrambling sequence for C1
{
	uint32_t x = 16u * (c0d & 0xFFF), m = 0;
	for (int k = 0; k < 23; k++) { x = (173u * x + 13849u) & 0xFFFF; m = m << 1 | x >> 15; }
	return m;
}
static int air(int n) { return 4 * (n % 18) + n / 18; }
static int bit(const uint8_t *b, int p) { return (b[p >> 3] >> (7 - (p & 7))) & 1; }

int ambe_decode(const uint8_t frame[9], uint8_t bits[49])
{
	uint32_t c[4];
	int n = 0;
	for (int w = 0; w < 4; w++) { uint32_t v = 0; for (int b = 0; b < len[w]; b++, n++) v = v << 1 | (uint32_t)bit(frame, air(n)); c[w] = v; }
	uint32_t d0, d1;
	int e0 = fixup((c[0] >> 12) & 0xFFF, (c[0] & 0xFFF) ^ (g24((c[0] >> 12) & 0xFFF) & 0xFFF), 1, &d0);
	uint32_t c1 = c[1] ^ mask(d0);
	int e1 = fixup((c1 >> 11) & 0xFFF, (c1 & 0x7FF) ^ par23((c1 >> 11) & 0xFFF), 0, &d1);
	for (int i = 0; i < 12; i++) { bits[i] = (uint8_t)((d0 >> (11 - i)) & 1); bits[12 + i] = (uint8_t)((d1 >> (11 - i)) & 1); }
	for (int i = 0; i < 11; i++) bits[24 + i] = (uint8_t)((c[2] >> (10 - i)) & 1);
	for (int i = 0; i < 14; i++) bits[35 + i] = (uint8_t)((c[3] >> (13 - i)) & 1);
	if (e0 < 0) return -1;
	return e0 + (e1 < 0 ? 4 : e1);
}

void ambe_encode(const uint8_t bits[49], uint8_t frame[9])
{
	uint32_t d0 = 0, d1 = 0, c2 = 0, c3 = 0;
	for (int i = 0; i < 12; i++) { d0 = d0 << 1 | bits[i]; d1 = d1 << 1 | bits[12 + i]; }
	for (int i = 0; i < 11; i++) c2 = c2 << 1 | bits[24 + i];
	for (int i = 0; i < 14; i++) c3 = c3 << 1 | bits[35 + i];
	uint32_t c[4] = { g24(d0), g23(d1) ^ mask(d0), c2, c3 };
	memset(frame, 0, 9);
	int n = 0;
	for (int w = 0; w < 4; w++) for (int b = len[w] - 1; b >= 0; b--, n++) if ((c[w] >> b) & 1) { int p = air(n); frame[p >> 3] |= (uint8_t)(0x80 >> (p & 7)); }
}

// 1.4: the same decode, also giving the errors corrected in C0 (e0; -1 beyond correction), for the frame repeat rules
// of NXDN, YSF and dPMR (conceal.c). A copy, so that ambe_decode (DMR's) stays as it was in 1.3
int ambe_decode_e0(const uint8_t frame[9], uint8_t bits[49], int *e0_out)
{
	uint32_t c[4];
	int n = 0;
	for (int w = 0; w < 4; w++) { uint32_t v = 0; for (int b = 0; b < len[w]; b++, n++) v = v << 1 | (uint32_t)bit(frame, air(n)); c[w] = v; }
	uint32_t d0, d1;
	int e0 = fixup((c[0] >> 12) & 0xFFF, (c[0] & 0xFFF) ^ (g24((c[0] >> 12) & 0xFFF) & 0xFFF), 1, &d0);
	uint32_t c1 = c[1] ^ mask(d0);
	int e1 = fixup((c1 >> 11) & 0xFFF, (c1 & 0x7FF) ^ par23((c1 >> 11) & 0xFFF), 0, &d1);
	for (int i = 0; i < 12; i++) { bits[i] = (uint8_t)((d0 >> (11 - i)) & 1); bits[12 + i] = (uint8_t)((d1 >> (11 - i)) & 1); }
	for (int i = 0; i < 11; i++) bits[24 + i] = (uint8_t)((c[2] >> (10 - i)) & 1);
	for (int i = 0; i < 14; i++) bits[35 + i] = (uint8_t)((c[3] >> (13 - i)) & 1);
	*e0_out = e0;
	if (e0 < 0) return -1;
	return e0 + (e1 < 0 ? 4 : e1);
}

// EA7JRS: soft decision (ambe.h). Errors for the repeat rules: the sure bits changed; a word that needed more sureness
// changed than GOLAY_MAXCOST counts at least 3 (damaged, as P25's), C0 with four or more sure bits changed as beyond
// correction (-1), C1's as 4 (the hard decoder's "beyond")
static void put(uint8_t *f, int n, int b) { int p = air(n); if (b) f[p >> 3] |= (uint8_t)(0x80 >> (p & 7)); else f[p >> 3] &= (uint8_t)~(0x80 >> (p & 7)); }
int ambe_soft_fix(uint8_t frame[9], const uint8_t rel[72], int *e0_out)
{
	uint32_t y0 = 0, y1 = 0;
	uint8_t r0[24], r1[23];
	for (int n = 0; n < 24; n++) { y0 = y0 << 1 | (uint32_t)bit(frame, air(n)); r0[23 - n] = rel[air(n)]; }
	for (int n = 24; n < 47; n++) { y1 = y1 << 1 | (uint32_t)bit(frame, air(n)); r1[46 - n] = rel[air(n)]; }
	int s0, k0, s1, k1;
	uint32_t d0 = golay_chase(y0, 24, r0, &s0, &k0);
	uint32_t d1 = golay_chase(y1 ^ mask(d0), 23, r1, &s1, &k1);
	uint32_t c0 = g24(d0), c1 = g23(d1) ^ mask(d0);
	for (int n = 0; n < 24; n++) put(frame, n, (int)(c0 >> (23 - n)) & 1);
	for (int n = 24; n < 47; n++) put(frame, n, (int)(c1 >> (46 - n)) & 1);
	int e0 = s0, e1 = s1;
	if (k0 > GOLAY_MAXCOST && e0 < 3) e0 = 3;
	if (k1 > GOLAY_MAXCOST && e1 < 3) e1 = 3;
	if (e1 > 4) e1 = 4;
	*e0_out = e0 >= 4 ? -1 : e0;
	return e0 >= 4 ? -1 : e0 + e1;
}
