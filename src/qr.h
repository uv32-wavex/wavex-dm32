// SPDX-License-Identifier: GPL-3.0-or-later
// Compact QR Code encoder (Versions 1-6, Byte mode, ECC-L, up to 134 bytes).
// Zero static RAM: all working state lives in the caller's qr_t struct or on the stack.
#pragma once
#include <stdint.h>

#define QR_MAX_SIZE 41			// Version 6: 41x41 modules
#define QR_MAX_BYTES 134		// Version 6 ECC-L byte mode capacity
#define QR_BUF_BYTES ((QR_MAX_SIZE * QR_MAX_SIZE + 7) / 8)

typedef struct {
	uint8_t size;			// 21, 25, 29, 33, 37, or 41 (0 on error)
	uint8_t bits[QR_BUF_BYTES];	// 1 = dark module, 0 = light module
} qr_t;

// Encode NUL-terminated text into q. Returns module size (21..41) or 0 if too long/empty.
int qr_encode(qr_t *q, const char *text);

// Read module (x, y) in [0, q->size): returns 1 for dark, 0 for light.
static inline int qr_get(const qr_t *q, int x, int y)
{
	int i = y * q->size + x;
	return (q->bits[i >> 3] >> (i & 7)) & 1;
}
