// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the AMBE+2 voice codec of the radio's own Baofeng firmware. The installer carves it from the owner's
// firmware file on their PC and writes it to the codec slot (0x030E8000); WaveX runs it from RAM. No codec bytes are
// part of WaveX itself.
#pragma once
#include <stdint.h>
#define CODEC_FRAME 160			// samples per 20 ms frame, 8 kHz
int codec_start(void);			// 1 if the slot holds a codec and it ran its self-test
int codec_ready(void);
int codec_load_ms(void);		// how long codec_start took last (each time TETRA is left)
void *codec_lend(uint32_t *size);	// its RAM for something else (TETRA), voice off meanwhile; codec_start() loads it again
int codec_selftest(void);		// runs the codec once each way (Radio check)
const char *codec_status(void);		// for Radio check
void codec_decode(const uint8_t bits[49], int16_t pcm[CODEC_FRAME]);	// 49 parameter bits, one per byte
void codec_encode(const int16_t pcm[CODEC_FRAME], uint8_t bits[49]);
