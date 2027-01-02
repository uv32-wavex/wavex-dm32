// SPDX-License-Identifier: GPL-3.0-or-later
// Changed for WaveX, 2026-12-31 (PD2EMC): tetra_tables_room is weak, for the simulator
// The image's room for ETSI's speech codebooks (tetra_acelp.h): a header tools/tetra_tables.py looks for and erased
// bytes. In a file of its own, so no compiler reads the empty ones in their place
#include "tetra_acelp.h"

static const union {
	struct {
		uint32_t magic, version, len, crc;
		uint8_t erased[sizeof(tetra_tables_t) - 16];
	} empty;
	tetra_tables_t t;
} room = { .empty = { TETRA_TABLES_MAGIC, TETRA_TABLES_VERSION, sizeof(tetra_tables_t) - 16, 0xFFFFFFFFu,
		      { [0 ... sizeof(tetra_tables_t) - 17] = 0xFF } } };

// (WaveX: weak, so the simulator can bring made-up ones)
__attribute__((weak)) const tetra_tables_t *tetra_tables_room(void)
{
	const tetra_tables_t *t = &room.t;

	__asm__("" : "+r"(t));		// nothing about it is known from here on
	return t;
}
