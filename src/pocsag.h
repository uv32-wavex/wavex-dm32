// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: POCSAG pager decoding (512, 1200 and 2400 baud) from the flat discriminator audio
#pragma once
#include <stdint.h>
#define NPAGERMSG 12
typedef struct { uint32_t ric; uint8_t func, numeric, hour, minute, baud; char text[53]; } page_t;
extern page_t pages[NPAGERMSG];
extern int npages;
extern uint32_t pocsag_syncs;
void pocsag_samples(const int16_t *s, int n);
int pocsag_new(void);
int pocsag_busy(void);		// a decoder is inside a transmission (synced)
