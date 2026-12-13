// Copyright (C) 2026 Manuel - EA7JRS. SPDX-License-Identifier: GPL-3.0-or-later
// Soft-decision Golay on the PC (src/golay_soft.c, ambe_soft_fix in src/ambe.c, which NXDN and dPMR use):
// - a clean word or frame comes out as it went in, with nothing counted;
// - up to three errors anywhere, every bit as sure: corrected, as the hard decoder does;
// - four or five errors, all on the least sure bits (the slicer's doubtful symbols): corrected, where hard decision
//   fails (a Golay code corrects three) - what the four least sure bits tried both ways add;
// - a frame the soft decoder can't trust (sure bits changed) is counted as damaged for the repeat rules.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/golay_soft.h"
#include "../src/ambe.h"

static int fails, n;
static void check(int ok, const char *what) { n++; if (!ok) { printf("FAIL %s\n", what); fails++; } }
static uint32_t g24(uint32_t d) { uint32_t c = (d & 0xFFF) << 11 | golay_par23(d); return c << 1 | (uint32_t)(__builtin_popcount(c) & 1); }
static int air(int k) { return 4 * (k % 18) + k / 18; }		// (ambe.c: code word bit k on air)

int main(void)
{
	srand(7);
	int ok_clean = 1, ok3 = 1, soft45 = 0, hard45 = 0, tries = 0;
	for (int t = 0; t < 2000; t++) {
		uint32_t d = (uint32_t)rand() & 0xFFF, c = g24(d);
		uint8_t r[24]; for (int b = 0; b < 24; b++) r[b] = (uint8_t)(6 + rand() % 10);
		int s, k;
		if (golay_chase(c, 24, r, &s, &k) != d || s || k) ok_clean = 0;
		uint32_t y = c; for (int e = 0; e < 3; e++) y ^= 1u << (rand() % 24);
		uint8_t eq[24]; memset(eq, 10, sizeof eq);		// (every bit as sure: then it is the hard decoder)
		if (golay_chase(y, 24, eq, &s, &k) != d) ok3 = 0;
		// 4 or 5 errors on doubtful bits (the four least sure, and with 5 one more of the next ones)
		int ne = 4 + (t & 1); y = c;
		int pos[5], m = 0;
		while (m < ne) { int b = rand() % 24, dup = 0; for (int i = 0; i < m; i++) dup |= pos[i] == b; if (!dup) pos[m++] = b; }
		for (int i = 0; i < ne; i++) { y ^= 1u << pos[i]; r[pos[i]] = (uint8_t)(i < 4 ? 0 : 1); }
		if (ne == 5) { int b; do b = rand() % 24; while (b == pos[0] || b == pos[1] || b == pos[2] || b == pos[3] || b == pos[4]); r[b] = 1; }	// (a doubtful bit that is right)
		tries++;
		if (golay_chase(y, 24, r, &s, &k) == d) soft45++;
		if (golay_chase(y, 24, 0, &s, &k) == d) hard45++;
	}
	check(ok_clean, "clean words: unchanged, nothing counted");
	check(ok3, "three errors: corrected");
	printf("     4-5 errors on doubtful bits: soft %d of %d, hard %d\n", soft45, tries, hard45);
	check(soft45 > tries * 9 / 10 && hard45 < tries / 10, "4-5 errors on doubtful bits: soft corrects (over 90 %), hard doesn't");

	// AMBE+2 frames (NXDN, dPMR): four errors in C0 on its least sure bits
	int fixed = 0, hard = 0, clean_ok = 1;
	for (int t = 0; t < 500; t++) {
		uint8_t bits[49], f[9], g[9], back[49], rel[72];
		for (int i = 0; i < 49; i++) bits[i] = (uint8_t)(rand() & 1);
		ambe_encode(bits, f);
		for (int i = 0; i < 72; i++) rel[i] = (uint8_t)(6 + rand() % 10);
		memcpy(g, f, 9); int e0, r = ambe_soft_fix(g, rel, &e0);
		if (r != 0 || e0 != 0 || memcmp(g, f, 9)) clean_ok = 0;
		memcpy(g, f, 9);
		for (int e = 0; e < 4; e++) { int k = 3 + 5 * e, a = air(k); g[a >> 3] ^= (uint8_t)(0x80 >> (a & 7)); rel[a] = 0; }	// C0 bits 3, 8, 13, 18
		int he0; ambe_decode_e0(g, back, &he0);
		if (!memcmp(back, bits, 24)) hard++;
		r = ambe_soft_fix(g, rel, &e0); ambe_decode_e0(g, back, &he0);
		if (!memcmp(back, bits, 24) && r >= 0 && e0 < 3) fixed++;
	}
	check(clean_ok, "AMBE frame, clean: unchanged, no errors counted");
	printf("     AMBE C0 with 4 errors on doubtful bits: soft %d of 500, hard %d\n", fixed, hard);
	check(fixed == 500 && hard == 0, "AMBE C0 with 4 errors on doubtful bits: soft corrects them all, hard none");

	// sure bits wrong: damaged for the repeat rules (e0 3 or more, or -1)
	{
		uint8_t bits[49] = { 0 }, f[9], rel[72]; int e0;
		ambe_encode(bits, f); memset(rel, 12, sizeof rel);
		for (int e = 0; e < 3; e++) { int a = air(2 + 7 * e); f[a >> 3] ^= (uint8_t)(0x80 >> (a & 7)); }
		ambe_soft_fix(f, rel, &e0);
		check(e0 >= 3 || e0 < 0, "three sure bits changed in C0: damaged (repeat rules)");
	}
	printf("%d checks, %d failed\n", n, fails);
	return fails != 0;
}
