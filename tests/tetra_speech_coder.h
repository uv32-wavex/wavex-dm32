// SPDX-License-Identifier: GPL-3.0-or-later
// TETRA speech for the tests: made-up codebooks (ETSI's are not in this repository) and the channel coder, from
// DM32-NK's tetraVoiceTest.c (Copyright (c) 2026 M17Forge contributors)
#ifndef TETRA_SPEECH_CODER_H
#define TETRA_SPEECH_CODER_H
#include <string.h>
#include "../src/tetra/tetra_acelp.h"
#include "../src/tetra/tetra_speech.h"

static uint32_t seed;
static tetra_tables_t tab;

static uint32_t rnd16(void)
{
	seed = seed * 1103515245u + 12345u;
	return seed >> 16;
}

static uint32_t crc32(const uint8_t *p, uint32_t n)
{
	uint32_t c = ~0u;

	while (n--) {
		c ^= *p++;
		for (int i = 0; i < 8; i++)
			c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
	}
	return ~c;
}

static void codebooks(void)
{
	seed = 7;
	for (unsigned i = 0; i < 512; i++) {
		for (unsigned j = 0; j < 3; j++) {
			if (i < 256)
				tab.lsp1[i][j] = (int16_t)(31800 - 2600 * (int)j - (int)(rnd16() % 2500));
			tab.lsp2[i][j] = (int16_t)(22000 - 5500 * (int)j - (int)(rnd16() % 6000));
		}
		for (unsigned j = 0; j < 4; j++)
			tab.lsp3[i][j] = (int16_t)(1000 - 7500 * (int)j - (int)(rnd16() % 7000));
	}
	for (unsigned i = 0; i < 64; i++) {
		tab.gain[i][0] = (int16_t)((int)(rnd16() % 3000) - 600);
		tab.gain[i][1] = (int16_t)((int)(rnd16() % 3000) - 600);
	}
	tab.magic = TETRA_TABLES_MAGIC;
	tab.version = TETRA_TABLES_VERSION;
	tab.len = sizeof tab - 16;
	tab.crc = crc32((const uint8_t *)tab.lsp1, tab.len);
}

// ---- The channel coder, from the standard's description ----

static const uint8_t c0[51] = {
	35, 36, 37, 38, 39, 40, 41, 42, 43, 47, 48, 56, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 74, 75, 83, 88, 89, 90, 91,
	92, 93, 94, 95, 96, 97, 101, 102, 110, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 128, 129, 137 };
static const uint8_t c1[56] = {
	58, 85, 112, 54, 81, 108, 135, 50, 77, 104, 131, 45, 72, 99, 126, 55, 82, 109, 136, 5, 13, 34, 8, 16, 17, 22, 23, 24,
	25, 26, 6, 14, 7, 15, 60, 87, 114, 46, 73, 100, 127, 44, 71, 98, 125, 33, 49, 76, 103, 130, 59, 86, 113, 57, 84, 111 };
static const uint8_t c2[30] = {
	18, 19, 20, 21, 31, 32, 53, 80, 107, 134, 1, 2, 3, 4, 9, 10, 11, 12, 27, 28, 29, 30, 52, 79, 106, 133, 51, 78, 105,
	132 };

static unsigned bit(const uint8_t *p, unsigned i) { return (p[i >> 3] >> (7u - (i & 7u))) & 1u; }

static void speech_encode(uint8_t fr[2][TETRA_FRAME_BYTES], bool stolen, uint8_t slot[TETRA_SLOT_BYTES])
{
	static const uint64_t crc[8] = { 0x00B79CACC1B5D191, 0x016F3959836BA322, 0x02DE72B306D74644, 0x050B79CACC1B5D19,
					 0x0A16F3959836BA32, 0x042DE72B306D7464, 0x085BCE5660DAE8C8, 0x0F928B9BBF6CB08F };
	static const uint32_t crc1[4] = { 0x07AC8F59, 0x08F591EB, 0x11EB23D6, 0x23D647AC };
	unsigned F = stolen ? 1 : 2, n = 0, m = 0, reg = 0;
	uint8_t in[184], out[432];
	uint64_t w = 0;

	for (unsigned i = 0; i < 51 * F; i++)
		out[n++] = (uint8_t)bit(fr[stolen ? 1 : i % F], c0[i / F] - 1u);
	for (unsigned i = 0; i < 56 * F; i++)
		in[m++] = (uint8_t)bit(fr[stolen ? 1 : i % F], c1[i / F] - 1u);
	for (unsigned i = 0; i < 30 * F; i++) {
		in[m] = (uint8_t)bit(fr[stolen ? 1 : i % F], c2[i / F] - 1u);
		w |= (uint64_t)in[m++] << i;
	}
	for (unsigned j = 0; j < (stolen ? 4u : 8u); j++)
		in[m++] = (uint8_t)(__builtin_popcountll(w & (stolen ? crc1[j] : crc[j])) & 1);
	for (unsigned i = 0; i < 4; i++)
		in[m++] = 0;
	for (unsigned k = 0; k < m; k++) {
		unsigned p = k < 56 * F ? k & 7u : (k - 56 * F) & 7u;
		bool one = k < 56 * F;

		reg = (unsigned)in[k] << 4 | reg >> 1;
		out[n++] = (uint8_t)(__builtin_popcount(reg & 0x1F) & 1);
		if (!one || !(p & 1u))
			out[n++] = (uint8_t)(__builtin_popcount(reg & 0x1B) & 1);
		if (!one && (p == 0 || (p == 4 && !stolen)))
			out[n++] = (uint8_t)(__builtin_popcount(reg & 0x15) & 1);
	}
	memset(slot, 0x5A, TETRA_SLOT_BYTES);
	for (unsigned i = 0; i < n; i++) {
		unsigned at = stolen ? 216 + 101 * (i + 1) % 216 : i % 18 * 24 + i / 18;

		slot[at >> 3] = (uint8_t)((slot[at >> 3] & ~(0x80u >> (at & 7u))) | (unsigned)out[i] << (7u - (at & 7u)));
	}
}

#endif
