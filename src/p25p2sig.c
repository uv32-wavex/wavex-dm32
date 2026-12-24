// SPDX-License-Identifier: GPL-3.0-or-later
// a signalling burst of a P25 Phase 2 time slot (TIA-102.BBAC): is the call it belongs to clear or encrypted, who
// talks and to which group. The burst is a Reed-Solomon word over GF(64), 28 parity symbols of which the last 9 (FACCH) or 6 (SACCH)
// aren't sent, with a CRC inside. (RadioFoundry reads these messages too, which gave the idea)
#include "p25p2.h"
#include "mini.h"
#define NP 28

static uint32_t mul(uint32_t a, uint32_t b)		// GF(64), x^6 + x + 1
{
	uint32_t r = 0;
	for (; b; b >>= 1) { if (b & 1) r ^= a; a <<= 1; if (a & 64) a ^= 0x43; }
	return r;
}
static uint32_t inv(uint32_t a) { uint32_t r = 1; for (int i = 0; i < 5; i++) { a = mul(a, a); r = mul(r, a); } return r; }	// a^62
static uint32_t at(const uint8_t *p, int n, uint32_t x) { uint32_t v = 0; while (n--) v = mul(v, x) ^ p[n]; return v; }	// p[0] + p[1] x ...
static int syndromes(const uint8_t *w, int n, int np, uint8_t *s)	// w[0] the highest power
{
	uint32_t x = 1, any = 0;
	for (int j = 0; j < np; j++) { uint32_t v = 0; x = mul(x, 2); for (int i = 0; i < n; i++) v = mul(v, x) ^ w[i]; s[j] = (uint8_t)v; any |= v; }
	return any != 0;
}
// Corrects w in place, its last `gone` symbols unknown: Euclid's algorithm on the syndromes (Sugiyama), the unknown
// places put in first. The symbols changed, at most `most`; -1 (w as it was) when it can't
int p25_rs(uint8_t *w, int n, int np, int gone, int most)
{
	uint8_t s[NP], old[58], g[NP + 2] = { 1 }, r0[NP + 2] = { 0 }, r1[NP + 2] = { 0 }, t0[NP + 2] = { 0 }, t1[NP + 2] = { 1 }, l[NP + 2] = { 0 };
	if (!syndromes(w, n, np, s)) return 0;
	memcpy(old, w, (size_t)n);
	uint32_t x = 1;
	for (int k = 0; k < gone; k++, x = mul(x, 2)) for (int i = k + 1; i > 0; i--) g[i] ^= (uint8_t)mul(g[i - 1], x);
	for (int i = 0; i < np; i++) for (int j = 0; j <= i && j <= gone; j++) r1[i] ^= (uint8_t)mul(g[j], s[i - j]);
	r0[np] = 1;
	int d0 = np, d1 = np - 1;
	for (;;) {
		while (d1 >= 0 && !r1[d1]) d1--;
		if (2 * d1 < np + gone) break;
		uint32_t q = inv(r1[d1]);
		while (d0 >= d1) {				// r0 -= c x^e r1, the same on the locators
			uint32_t c = mul(r0[d0], q); int e = d0 - d1;
			if (c) { for (int i = 0; i <= d1; i++) r0[i + e] ^= (uint8_t)mul(c, r1[i]); for (int i = 0; i + e < NP + 2; i++) t0[i + e] ^= (uint8_t)mul(c, t1[i]); }
			d0--;
		}
		for (int i = 0; i < NP + 2; i++) { uint8_t v = r0[i]; r0[i] = r1[i]; r1[i] = v; v = t0[i]; t0[i] = t1[i]; t1[i] = v; }
		int v = d0; d0 = d1; d1 = v;
	}
	int deg = 0, found = 0;
	for (int i = 0; i < NP + 2; i++) for (int j = 0; j <= gone && i + j < NP + 2; j++) l[i + j] ^= (uint8_t)mul(t1[i], g[j]);
	for (int i = 0; i < NP + 2; i++) if (l[i]) deg = i;
	x = 1;
	for (int i = n - 1; i >= 0; i--, x = mul(x, 2)) {
		uint32_t y = inv(x), dl = 0, y2 = mul(y, y), p = 1;
		if (at(l, deg + 1, y)) continue;
		for (int j = 1; j <= deg; j += 2) { dl ^= mul(l[j], p); p = mul(p, y2); }
		if (!dl) { found = -1; break; }
		w[i] ^= (uint8_t)mul(at(r1, np, y), inv(dl)); found++;
	}
	if (found == deg && found <= most + gone && !syndromes(w, n, np, s)) return found;
	memcpy(w, old, (size_t)n);
	return -1;
}
static uint32_t id24(const uint8_t *b) { return (uint32_t)b[0] << 16 | (uint32_t)b[1] << 8 | b[2]; }
int p25p2_sig(const uint8_t *d, int facch, p2sig_t *o)
{
	uint8_t w[58] = { 0 }, b[24] = { 0 };
	int gone = facch ? 9 : 6, n = facch ? 54 : 58, k = n - NP, i = 0;
	memset(o, 0, sizeof *o);
	for (int y = 11; y < 169; y++) if (y != 47 && y != 132 && !(facch && y > 78 && y < 100)) { w[i / 3] = (uint8_t)(w[i / 3] << 2 | (d[y] & 3)); i++; }
	if (p25_rs(w, n, NP, gone, 11) < 0) return -1;
	uint32_t c = 0;					// the CRC, sent inverted
	for (i = 0; i < 6 * k; i++) {
		uint32_t v = w[i / 6] >> (5 - i % 6) & 1;
		b[i >> 3] |= (uint8_t)(v << (7 - (i & 7)));
		if (i < 6 * k - 12) { uint32_t f = (c >> 11 ^ v) & 1; c = (c << 1 & 0xFFF) ^ (f ? 0x897 : 0); }
		else { if ((c >> 11 ^ v ^ 1) & 1) return -1; c <<= 1; }
	}
	int op = b[0] >> 5;
	const uint8_t *p = 0;							// where the talk group is, the radio's ID behind it
	if (op == P2_MAC_PTT) { o->crypt = b[10] == 0x80 ? 1 : 2; o->src = id24(b + 13); o->tg = (uint16_t)(b[16] << 8 | b[17]); }	// the algorithm: 80 is none
	if (op == P2_MAC_ACTIVE) {						// the voice channel's user, the first message: its service options
		int m = b[1];
		if (m == 1 || m == 0x21) p = b + 3;
		else if (m == 0x80 && b[2] == 0x90) { o->crypt = b[3] & 0x40 ? 2 : 1; o->src = id24(b + 6); }	// Motorola's, a patch: its group isn't the one granted
		else if (m == 2 || m == 0x22) { o->crypt = b[2] & 0x40 ? 2 : 1; o->src = id24(b + 6); }	// from one radio to another
		if (p) { o->crypt = p[-1] & 0x40 ? 2 : 1; o->tg = (uint16_t)(p[0] << 8 | p[1]); o->src = id24(p + 2); }
	}
	return op;
}
