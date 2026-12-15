// SPDX-License-Identifier: GPL-3.0-or-later
// Compact QR Code encoder (ISO/IEC 18004, Versions 1-6, Byte mode, ECC-L).
#include "qr.h"
#include "mini.h"

typedef struct {
	uint8_t size;		// 17 + 4*ver
	uint8_t data_cw;	// total data codewords
	uint8_t ecc_cw;		// ECC codewords per block
	uint8_t blocks;		// number of RS blocks (1 for V1-V5, 2 for V6)
	uint8_t align;		// second alignment center (0 for V1)
} qr_ver_t;

static const qr_ver_t qr_vers[6] = {
	{ 21,  19,  7, 1,  0 },	// V1: max 17 bytes
	{ 25,  34, 10, 1, 18 },	// V2: max 32 bytes
	{ 29,  55, 15, 1, 22 },	// V3: max 53 bytes
	{ 33,  80, 20, 1, 26 },	// V4: max 78 bytes
	{ 37, 108, 26, 1, 30 },	// V5: max 106 bytes
	{ 41, 136, 18, 2, 34 },	// V6: max 134 bytes (2 blocks x 68 data + 18 ecc)
};

static inline void bit_set(uint8_t *buf, int size, int x, int y, int v)
{
	int i = y * size + x;
	if (v) buf[i >> 3] |= (uint8_t)(1u << (i & 7));
	else   buf[i >> 3] &= (uint8_t)~(1u << (i & 7));
}

static inline int bit_get(const uint8_t *buf, int size, int x, int y)
{
	int i = y * size + x;
	return (buf[i >> 3] >> (i & 7)) & 1;
}

static uint8_t gf_mul(uint8_t a, uint8_t b)
{
	uint8_t r = 0;
	for (int i = 0; i < 8; i++) {
		if (b & 1) r ^= a;
		uint8_t hi = a & 0x80;
		a <<= 1;
		if (hi) a ^= 0x1D;
		b >>= 1;
	}
	return r;
}

static void rs_compute(const uint8_t *data, int dlen, uint8_t *ecc, int elen)
{
	uint8_t gen[32];
	memset(gen, 0, sizeof gen);
	gen[elen - 1] = 1;
	uint8_t root = 1;
	for (int i = 0; i < elen; i++) {
		for (int j = 0; j < elen; j++) {
			gen[j] = gf_mul(gen[j], root);
			if (j + 1 < elen) gen[j] ^= gen[j + 1];
		}
		root = gf_mul(root, 2);
	}
	memset(ecc, 0, (size_t)elen);
	for (int i = 0; i < dlen; i++) {
		uint8_t f = data[i] ^ ecc[0];
		for (int j = 0; j < elen - 1; j++) ecc[j] = ecc[j + 1];
		ecc[elen - 1] = 0;
		for (int j = 0; j < elen; j++) ecc[j] ^= gf_mul(gen[j], f);
	}
}

static void set_func(uint8_t *mod, uint8_t *fnc, int sz, int x, int y, int v)
{
	if (x < 0 || y < 0 || x >= sz || y >= sz) return;
	bit_set(mod, sz, x, y, v);
	bit_set(fnc, sz, x, y, 1);
}

static void draw_finder(uint8_t *mod, uint8_t *fnc, int sz, int cx, int cy)
{
	for (int dy = -4; dy <= 4; dy++) {
		for (int dx = -4; dx <= 4; dx++) {
			int x = cx + dx, y = cy + dy;
			if (x < 0 || y < 0 || x >= sz || y >= sz) continue;
			int d = (dx < 0 ? -dx : dx);
			int ay = (dy < 0 ? -dy : dy);
			if (ay > d) d = ay;
			set_func(mod, fnc, sz, x, y, d != 2 && d != 4);
		}
	}
}

static void draw_align(uint8_t *mod, uint8_t *fnc, int sz, int cx, int cy)
{
	for (int dy = -2; dy <= 2; dy++) {
		for (int dx = -2; dx <= 2; dx++) {
			int d = (dx < 0 ? -dx : dx);
			int ay = (dy < 0 ? -dy : dy);
			if (ay > d) d = ay;
			set_func(mod, fnc, sz, cx + dx, cy + dy, d != 1);
		}
	}
}

static void draw_format(uint8_t *mod, uint8_t *fnc, int sz, int mask)
{
	int data = (1 << 3) | (mask & 7);	// ECC-L = 01
	int rem = data;
	for (int i = 0; i < 10; i++) rem = (rem << 1) ^ ((rem >> 9) * 0x537);
	int bits = ((data << 10) | rem) ^ 0x5412;

	for (int i = 0; i <= 5; i++) set_func(mod, fnc, sz, 8, i, (bits >> i) & 1);
	set_func(mod, fnc, sz, 8, 7, (bits >> 6) & 1);
	set_func(mod, fnc, sz, 8, 8, (bits >> 7) & 1);
	set_func(mod, fnc, sz, 7, 8, (bits >> 8) & 1);
	for (int i = 9; i < 15; i++) set_func(mod, fnc, sz, 14 - i, 8, (bits >> i) & 1);

	for (int i = 0; i < 8; i++) set_func(mod, fnc, sz, sz - 1 - i, 8, (bits >> i) & 1);
	for (int i = 8; i < 15; i++) set_func(mod, fnc, sz, 8, sz - 15 + i, (bits >> i) & 1);
	set_func(mod, fnc, sz, 8, sz - 8, 1);	// dark module
}

static int mask_bit(int mask, int x, int y)
{
	switch (mask) {
	case 0: return ((x + y) & 1) == 0;
	case 1: return (y & 1) == 0;
	case 2: return (x % 3) == 0;
	case 3: return ((x + y) % 3) == 0;
	case 4: return (((y / 2) + (x / 3)) & 1) == 0;
	case 5: return ((x * y) % 2 + (x * y) % 3) == 0;
	case 6: return (((x * y) % 2 + (x * y) % 3) & 1) == 0;
	default: return (((x + y) % 2 + (x * y) % 3) & 1) == 0;
	}
}

static void apply_mask(uint8_t *mod, const uint8_t *fnc, int sz, int mask)
{
	for (int y = 0; y < sz; y++) {
		for (int x = 0; x < sz; x++) {
			if (!bit_get(fnc, sz, x, y) && mask_bit(mask, x, y)) {
				bit_set(mod, sz, x, y, !bit_get(mod, sz, x, y));
			}
		}
	}
}

static int penalty_score(const uint8_t *mod, int sz)
{
	int score = 0, dark = 0;
	// Rule 1: adjacent modules in row/col of same color
	for (int y = 0; y < sz; y++) {
		int run = 1, prev = bit_get(mod, sz, 0, y);
		if (prev) dark++;
		for (int x = 1; x < sz; x++) {
			int cur = bit_get(mod, sz, x, y);
			if (cur) dark++;
			if (cur == prev) {
				run++;
				if (run == 5) score += 3;
				else if (run > 5) score += 1;
			} else { run = 1; prev = cur; }
		}
	}
	for (int x = 0; x < sz; x++) {
		int run = 1, prev = bit_get(mod, sz, x, 0);
		for (int y = 1; y < sz; y++) {
			int cur = bit_get(mod, sz, x, y);
			if (cur == prev) {
				run++;
				if (run == 5) score += 3;
				else if (run > 5) score += 1;
			} else { run = 1; prev = cur; }
		}
	}
	// Rule 2: 2x2 blocks of same color
	for (int y = 0; y < sz - 1; y++) {
		for (int x = 0; x < sz - 1; x++) {
			int c = bit_get(mod, sz, x, y);
			if (c == bit_get(mod, sz, x + 1, y) &&
			    c == bit_get(mod, sz, x, y + 1) &&
			    c == bit_get(mod, sz, x + 1, y + 1)) score += 3;
		}
	}
	// Rule 4: balance of dark modules
	int total = sz * sz;
	int diff = dark * 20 - total * 10;
	if (diff < 0) diff = -diff;
	score += (diff / total) * 10;
	return score;
}

int qr_encode(qr_t *q, const char *text)
{
	q->size = 0;
	if (!text || !text[0]) return 0;
	int len = (int)strlen(text);
	if (len > QR_MAX_BYTES) return 0;

	int vi = -1;
	for (int i = 0; i < 6; i++) {
		if (len <= qr_vers[i].data_cw - 2) { vi = i; break; }
	}
	if (vi < 0) return 0;
	const qr_ver_t *v = &qr_vers[vi];
	int sz = v->size;

	// Build data codewords: 4-bit mode (0100) + 8-bit len + bytes + terminator + pad
	uint8_t dcw[136];
	memset(dcw, 0, v->data_cw);
	int bitpos = 0;
	// Helper lambda-style macro to append n bits (MSB first)
	#define PUT_BITS(val, n) do { \
		for (int _b = (n) - 1; _b >= 0; _b--) { \
			if (((val) >> _b) & 1) dcw[bitpos >> 3] |= (uint8_t)(0x80u >> (bitpos & 7)); \
			bitpos++; \
		} \
	} while (0)
	PUT_BITS(0x4, 4);
	PUT_BITS(len, 8);
	for (int i = 0; i < len; i++) PUT_BITS((uint8_t)text[i], 8);
	int max_bits = v->data_cw * 8;
	int term = max_bits - bitpos;
	if (term > 4) term = 4;
	PUT_BITS(0, term);
	while (bitpos & 7) PUT_BITS(0, 1);
	uint8_t pad = 0xEC;
	while (bitpos < max_bits) {
		PUT_BITS(pad, 8);
		pad = (pad == 0xEC) ? 0x11 : 0xEC;
	}
	#undef PUT_BITS

	// Compute RS ECC per block and interleave into final codeword stream
	uint8_t cw[172];
	int nblk = v->blocks;
	int bdata = v->data_cw / nblk;
	int becc = v->ecc_cw;
	uint8_t ecc[2][32];
	for (int b = 0; b < nblk; b++) rs_compute(dcw + b * bdata, bdata, ecc[b], becc);
	int out = 0;
	for (int i = 0; i < bdata; i++)
		for (int b = 0; b < nblk; b++) cw[out++] = dcw[b * bdata + i];
	for (int i = 0; i < becc; i++)
		for (int b = 0; b < nblk; b++) cw[out++] = ecc[b][i];

	// Place function patterns
	uint8_t fnc[QR_BUF_BYTES];
	memset(q->bits, 0, sizeof q->bits);
	memset(fnc, 0, sizeof fnc);

	for (int i = 0; i < sz; i++) {
		set_func(q->bits, fnc, sz, 6, i, (i & 1) == 0);
		set_func(q->bits, fnc, sz, i, 6, (i & 1) == 0);
	}
	draw_finder(q->bits, fnc, sz, 3, 3);
	draw_finder(q->bits, fnc, sz, sz - 4, 3);
	draw_finder(q->bits, fnc, sz, 3, sz - 4);
	if (v->align) draw_align(q->bits, fnc, sz, v->align, v->align);
	draw_format(q->bits, fnc, sz, 0);	// reserve format modules

	// Place data + ECC bits in zigzag columns
	int bi = 0, total_bits = out * 8;
	for (int right = sz - 1; right >= 1; right -= 2) {
		if (right == 6) right = 5;
		for (int vert = 0; vert < sz; vert++) {
			int y = (((right + 1) & 2) == 0) ? (sz - 1 - vert) : vert;
			for (int j = 0; j < 2; j++) {
				int x = right - j;
				if (!bit_get(fnc, sz, x, y)) {
					int bit = 0;
					if (bi < total_bits) bit = (cw[bi >> 3] >> (7 - (bi & 7))) & 1;
					bit_set(q->bits, sz, x, y, bit);
					bi++;
				}
			}
		}
	}

	// Pick best mask (0..7)
	int best_m = 0, best_p = 0x7FFFFFFF;
	for (int m = 0; m < 8; m++) {
		apply_mask(q->bits, fnc, sz, m);
		draw_format(q->bits, fnc, sz, m);
		int p = penalty_score(q->bits, sz);
		if (p < best_p) { best_p = p; best_m = m; }
		apply_mask(q->bits, fnc, sz, m);
	}
	apply_mask(q->bits, fnc, sz, best_m);
	draw_format(q->bits, fnc, sz, best_m);
	q->size = (uint8_t)sz;
	return sz;
}
