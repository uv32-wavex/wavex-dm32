// SPDX-License-Identifier: GPL-3.0-or-later
// Made-up TETRA direct mode calls for the tests: each radio with its own carrier offset and the channel silent in
// between. From DM32-NK's tetraDmoTest.c (Copyright (c) 2026 M17Forge contributors)
#ifndef TETRA_DIRECT_SIGNAL_H
#define TETRA_DIRECT_SIGNAL_H
#include "tetra_signal.h"

#define SLOTS	400
#define GROUP	1234567u
#define ALICE	7654321u
#define BOB	7654322u
#define MNI	(901u << 14 | 9999u)
#define REPEATER	677u

enum { DIRECT, VIA_REPEATER };
enum { SETUP = 8, SETUP_PRES = 9, OCCUPIED = 13, RELEASE = 14, TX_CEASED = 15 };

static uint8_t bits[SLOTS * 510];
static float amp[SLOTS * 255], hz[SLOTS * 255];
static unsigned at;			// the timeslot being written: 1 of frame 1 at 0
static uint8_t spoken[SLOTS][432];	// each traffic timeslot, in order
static unsigned n_spoken;
static void (*speech_bits)(uint8_t s[432]);	// what is said; NULL: random bits
typedef struct {
	unsigned comm, aie, msg;
	uint32_t dst, src;
	bool group, e2e;
	float hz;
} who_t;

static void clear(void)
{
	memset(bits, 0, sizeof bits);
	memset(amp, 0, sizeof amp);
	memset(hz, 0, sizeof hz);
	at = 0;
	n_spoken = 0;
}

static uint32_t call_code(const who_t *w)
{
	uint32_t key = w->comm == DIRECT ? MNI : REPEATER;

	return ((key & 63u) << 24 | w->src) << 2 | 3u;
}

// A burst on the air in the timeslot k
static uint8_t *key(unsigned k, float off)
{
	for (unsigned i = 0; i < 235; i++) {
		amp[k * 255 + 17 + i] = 1;
		hz[k * 255 + 17 + i] = off;
	}
	for (unsigned i = 0; i < 12; i++)
		bits[k * 510 + 34 + i] = rnd() & 1u;
	return bits + k * 510 + 34;
}

// Addresses and the message, from bit p on
static unsigned message(uint8_t *d, unsigned p, const who_t *w)
{
	p = bits_put(d, p, 0, 2);
	p = bits_put(d, p, w->dst, 24);
	p = bits_put(d, p, 0, 2);
	p = bits_put(d, p, w->src, 24);
	p = bits_put(d, p, MNI, 24);
	p = bits_put(d, p, w->msg, 5);
	p += 21;
	if (w->aie == 0) {
		p = bits_put(d, p, w->e2e, 1);
		p = bits_put(d, p, w->group, 1);
	}
	return p + 1;
}

// Synchronization burst in timeslot k, which a repeater's slave link numbers three less
static void sync(unsigned k, const who_t *w, bool slave)
{
	uint8_t s[60] = { 0 }, h[124] = { 0 }, *b = key(k, w->hz);
	unsigned n = slave ? k - 3 : k;

	bits_put(s, 0, 13, 4);
	bits_put(s, 6, w->comm, 2);
	bits_put(s, 8, w->comm == VIA_REPEATER && !slave, 1);
	bits_put(s, 12, n % 4, 2);
	bits_put(s, 14, n / 4 % 18 + 1, 5);
	bits_put(s, 19, w->aie, 2);
	if (w->comm)
		bits_put(h, 0, REPEATER, 10);
	message(h, 14, w);
	for (unsigned i = 0; i < 80; i++)
		b[14 + i] = i < 8 || i >= 72;
	encode(s, 120, 11, 3, b + 94);
	train(b + 214, 0x30673A7067ull, 38);
	encode(h, 216, 101, 3, b + 252);
}

static void traffic(unsigned k, const who_t *w, const uint8_t *speech)
{
	uint8_t c[432], *b = key(k, w->hz);

	memcpy(c, speech, 432);
	scramble(c, 432, call_code(w));
	memcpy(b + 14, c, 216);
	train(b + 230, 0x343A74u, 22);
	memcpy(b + 252, c + 216, 216);
}

// Both half timeslots signaling
static void stolen(unsigned k, const who_t *w)
{
	uint8_t d[124] = { 0 }, *b = key(k, w->hz);

	bits_put(d, 3, 1, 1);			// the second half too
	bits_put(d, 8, w->aie, 2);
	message(d, 10, w);
	encode(d, 216, 101, call_code(w), b + 14);
	train(b + 230, 0x1E90DEu, 22);
	encode(d, 216, 101, call_code(w), b + 252);
}

// Set-up on two frames, then frames of speech with the call's synchronization in 6, 12 and 18, then msg
static void call(who_t w, unsigned frames, unsigned last)
{
	bool rep = w.comm == VIA_REPEATER;

	at = (at + 3) / 4 * 4;
	for (unsigned i = 0; i < 8; i++)
		sync(at + i, &w, false);
	at += 8;
	if (rep) {
		for (unsigned i = 0; i < 8; i++)
			sync(at + i, &w, true);
		at += 8;
	}
	w.msg = OCCUPIED;
	for (unsigned f = 0; f < frames; f++, at += 4) {
		unsigned fn = at / 4 % 18 + 1;

		if (fn == 18) {
			sync(at, &w, false);
		} else {
			uint8_t *s = spoken[n_spoken++];

			for (unsigned i = 0; i < 432; i++)
				s[i] = rnd() & 1u;
			if (speech_bits)
				speech_bits(s);
			traffic(at, &w, s);
			if (rep)
				traffic(at + 3, &w, s);
		}
		if (fn % 6 == 0)
			sync(at + 2, &w, false);
	}
	w.msg = last;
	stolen(at, &w);
	if (rep)
		stolen(at + 3, &w);
	stolen(at + 4, &w);
	at += 8;
}

#endif
