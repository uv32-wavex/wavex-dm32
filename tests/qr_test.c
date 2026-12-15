// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "qr.h"

static void check_finder(const qr_t *q, int ox, int oy)
{
	for (int dy = 0; dy < 7; dy++) {
		for (int dx = 0; dx < 7; dx++) {
			int border = dx == 0 || dx == 6 || dy == 0 || dy == 6;
			int inner  = dx >= 2 && dx <= 4 && dy >= 2 && dy <= 4;
			int expect = border || inner;
			assert(qr_get(q, ox + dx, oy + dy) == expect);
		}
	}
}

int main(void)
{
	qr_t q;

	// Empty and oversized strings rejected
	assert(qr_encode(&q, "") == 0);
	assert(qr_encode(&q, NULL) == 0);
	char big[QR_MAX_BYTES + 2];
	memset(big, 'A', QR_MAX_BYTES + 1);
	big[QR_MAX_BYTES + 1] = 0;
	assert(qr_encode(&q, big) == 0);

	// Test every version boundary (V1..V6)
	const int lens[6] = { 10, 25, 45, 70, 95, 134 };
	const int sizes[6] = { 21, 25, 29, 33, 37, 41 };
	for (int i = 0; i < 6; i++) {
		char s[140];
		memset(s, 'X', (size_t)lens[i]);
		s[lens[i]] = 0;
		int sz = qr_encode(&q, s);
		assert(sz == sizes[i]);
		assert(q.size == sizes[i]);
		// Check 3 finder patterns
		check_finder(&q, 0, 0);
		check_finder(&q, sz - 7, 0);
		check_finder(&q, 0, sz - 7);
		// Check timing patterns
		for (int k = 8; k < sz - 8; k++) {
			assert(qr_get(&q, k, 6) == ((k & 1) == 0));
			assert(qr_get(&q, 6, k) == ((k & 1) == 0));
		}
		// Check dark module at (8, sz - 8)
		assert(qr_get(&q, 8, sz - 8) == 1);
	}

	// Realistic MECARD payload
	const char *mc = "MECARD:N:Srinivasan;TEL:+919876543210;EMAIL:vu2abc@example.com;NOTE:VU2ABC BLR MK82;;";
	int sz = qr_encode(&q, mc);
	assert(sz == 37);	// V5 (85 bytes)
	check_finder(&q, 0, 0);
	check_finder(&q, sz - 7, 0);
	check_finder(&q, 0, sz - 7);

	printf("qr_test: OK (V1-V6 + MECARD verified)\n");
	return 0;
}
