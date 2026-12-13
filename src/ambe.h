// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: AMBE+2 frames as DMR carries them: 72 bits on air (four code words, interleaved) <-> 49 voice bits
#pragma once
#include <stdint.h>
int ambe_decode(const uint8_t frame[9], uint8_t bits[49]);	// bit errors corrected (-1: C0 uncorrectable)
void ambe_encode(const uint8_t bits[49], uint8_t frame[9]);
int ambe_decode_e0(const uint8_t frame[9], uint8_t bits[49], int *e0);	// 1.4: the same, and C0's corrected errors
// EA7JRS: soft decision for the frames from the 4FSK receivers (NXDN, dPMR): rel[i] is how sure air bit i of the frame
// is (fsk4.c's scale, 0..15). C0 and C1 are decoded by Chase (golay_soft.h) and written back corrected into the frame; the
// return and *e0 count as ambe_decode_e0's do (for the frame repeat rules), from the bits changed that were sure
int ambe_soft_fix(uint8_t frame[9], const uint8_t rel[72], int *e0);
