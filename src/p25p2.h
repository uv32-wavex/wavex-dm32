// SPDX-License-Identifier: GPL-3.0-or-later
// P25 Phase 2 receive (TDMA voice channels of a trunked system), in software from the 8 kHz FM tap
#pragma once
#include <stdint.h>
typedef struct {
	uint8_t lock, placed, clear, enc;	// on the slots' sync; the superframe position known; this voice proved clear / encrypted
	uint8_t voice;				// voice bursts on our slot now
	uint8_t sigs;				// signalling bursts read (counts round)
	uint32_t syncs, slots, lost, frames, bad, errs;	// frames: voice frames taken, bad: beyond correction, errs: bits corrected
} p25p2_t;
extern p25p2_t p25p2;
#define P25P2_RING 1024
void p25p2_mem(int16_t *m);			// before the first start: P25P2_RING samples to work in
void p25p2_start(uint32_t wacn, uint16_t sysid, uint16_t nac, int slot);	// a call on this time slot (0 / 1)
void p25p2_samples(const int16_t *x, int n);
// a signalling burst (p25p2sig.c): its MAC message, -1 unreadable; crypt: 1 it says clear, 2 encrypted, 0 nothing about it
enum { P2_MAC_PTT = 1, P2_MAC_END = 2, P2_MAC_IDLE = 3, P2_MAC_ACTIVE = 4, P2_MAC_HANG = 6 };
typedef struct { uint8_t crypt; uint16_t tg; uint32_t src; } p2sig_t;	// tg, src: 0 not said
int p25p2_sig(const uint8_t *d, int facch, p2sig_t *s);
int p25_rs(uint8_t *w, int n, int np, int gone, int most);	// GF(64) Reed-Solomon in place (Phase 1's link control too): symbols changed, -1 can't
extern uint16_t p25p2_tg; extern uint32_t p25p2_src;	// the call's, by its signalling (0: not heard yet)
int p25p2_frame(uint8_t f[9]);			// the next voice frame (as DMR's 72 bits), only once the voice is proved clear: 1, or 0
