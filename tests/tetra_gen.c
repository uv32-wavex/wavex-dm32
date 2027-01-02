// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 PD2EMC
// A made-up TETRA cell as the 32 kHz tap gives it, for the simulator (SIM_TETRA in sim/sim_hw.c). The bursts are built
// as in tetra_test.c (Copyright (c) 2026 M17Forge contributors, EA1NK); no real network is in here.
//   tetra_gen file mcc mnc colour area carrier(25 kHz steps) offset(0..3) encryption(0/1) hiss(kHz) [s|c|e|m [group talker]]
// s: a carrier with sync bursts only, its SYSINFO in their second half
// c, e: a group call on timeslot 2 all the time, clear (made-up speech) or its signaling encrypted
// m: the text "Tr\xE9in 1234" (or the text given) and status 32770, from talker to group, again and again
//   tetra_gen direct file group talker [r|e|h]: a direct mode call (433 MHz or wherever the test puts it) with a pause, made-up
//   speech; r: through repeater 677, e: encrypted, h: its addresses too
//   tetra_gen tables file: made-up speech codebooks for SIM_TETRA_TABLES
#include <stdio.h>
#include "tetra_signal.h"
#include "tetra_speech_coder.h"
#include "tetra_direct_signal.h"
#include "../src/tetra/tetra_dl.h"
#define MARKER 20

#define BURSTS 288			// four multiframes: 4.08 s, played round
static uint8_t tx[BURSTS * 510];
static int16_t pcm[BURSTS * 510];
static uint32_t ntx, code;
// What the radio's receive chain does to the signal, upside down too: the inverse of tetra_radio.c's wide_eq (least
// squares, 32 taps at 32 kHz), so that filter is tested with it
static const int16_t chain[32] = { -62, 403, -501, -660, -391, -1871, -11053, -17688, -7536, 3104, -4691, 4076, -5519, 5449,
	-5391, 4640, -3786, 2704, -1738, 661, 309, -1140, 1759, -2180, 2379, -2395, 2241, -1979, 1572, -1205, 741, -717 };

static void aach(unsigned v, uint8_t *b)	// the access assignment, Reed-Muller (30,14)
{
	static const uint16_t row[14] = { 0x9B60, 0x2DE0, 0xFC20, 0xE03C, 0x983A, 0x5436, 0x2C2E, 0xFFDF, 0x8339, 0x42B5, 0x21AD,
		0x1273, 0x096B, 0x04E7 };
	uint16_t p = 0;
	for (unsigned i = 0; i < 14; i++) { b[i] = (v >> (13 - i)) & 1u; if (b[i]) p ^= row[i]; }
	bits_put(b, 14, p, 16);
	scramble(b, 30, code);
}
static uint8_t *burst_new(void)
{
	uint8_t *b = tx + ntx;
	for (unsigned i = 0; i < 510; i++) b[i] = rnd() & 1u;
	ntx += 510;
	return b;
}
// The call's announcement on the control timeslot, as in tetra_test.c: MAC-RESOURCE with the group, the usage marker, the
// channel (timeslot 2 of this carrier) and D-TX-GRANTED with the talker
static void announce(uint8_t *mr, uint32_t group, uint32_t talker, unsigned carrier, int enc)
{
	unsigned p;
	bits_put(mr, 13, 6, 3);
	p = bits_put(mr, 16, group, 24); p = bits_put(mr, p, MARKER, 6);
	p = bits_put(mr, p, 0, 2); p = bits_put(mr, p, 1, 1);
	p = bits_put(mr, p, 0, 2); p = bits_put(mr, p, 4, 4); p = bits_put(mr, p, 3, 2); p = bits_put(mr, p, 0, 2);
	p = bits_put(mr, p, carrier, 12); p = bits_put(mr, p, 0, 1); p = bits_put(mr, p, 1, 2); p = bits_put(mr, p, 2, 4);
	p = bits_put(mr, p, 2, 3); p = bits_put(mr, p, TETRA_D_TX_GRANTED, 5);
	p = bits_put(mr, p, 777, 14); p = bits_put(mr, p, 0, 5); p = bits_put(mr, p, 1, 1); p = bits_put(mr, p, 0, 1);
	p = bits_put(mr, p, 1, 1); p = bits_put(mr, p, 1, 2); p = bits_put(mr, p, talker, 24);
	if (p & 7u) { mr[2] = 1; mr[p++] = 1; while (p & 7u) p++; }
	bits_put(mr, 7, p / 8, 6);
	if (enc) bits_put(mr, 4, 2, 2);
}
// A message on the control timeslot (as in tetra_test.c): MAC-RESOURCE to the group, BL-UDATA, D-SDS-DATA or D-STATUS
static void message_new(uint8_t *mr, uint32_t to, uint32_t from, const char *text, unsigned status)
{
	unsigned p, n = text ? (unsigned)strlen(text) : 0;
	bits_put(mr, 13, 1, 3);
	p = bits_put(mr, 16, to, 24); p = bits_put(mr, p, 0, 3);
	p = bits_put(mr, p, 2, 4); p = bits_put(mr, p, 2, 3); p = bits_put(mr, p, text ? TETRA_D_SDS_DATA : TETRA_D_STATUS, 5);
	p = bits_put(mr, p, 1, 2); p = bits_put(mr, p, from, 24);
	if (text) {
		p = bits_put(mr, p, 3, 2); p = bits_put(mr, p, 16 + 8 * n, 11); p = bits_put(mr, p, 2, 8); p = bits_put(mr, p, 1, 8);
		for (unsigned i = 0; i < n; i++) p = bits_put(mr, p, (uint8_t)text[i], 8);
	} else p = bits_put(mr, p, status, 16);
	p = bits_put(mr, p, 0, 1);
	if (p & 7u) { mr[2] = 1; mr[p++] = 1; while (p & 7u) p++; }
	bits_put(mr, 7, p / 8, 6);
}
static void full_burst(const uint8_t *full, const uint8_t *speech, unsigned access)	// a whole timeslot: signaling or speech
{
	uint8_t *b = burst_new(), x[432], a[30];
	if (full) encode(full, 432, 103, code, x);
	else { for (unsigned i = 0; i < 432; i++) x[i] = bit(speech, i); scramble(x, 432, code); }
	memcpy(b + 14, x, 216); memcpy(b + 282, x + 216, 216);
	aach(access, a);
	memcpy(b + 230, a, 14); memcpy(b + 266, a + 14, 16);
	train(b + 244, 0x343A74u, 22);
}
static void speech_new(uint8_t slot[TETRA_SLOT_BYTES])
{
	uint8_t fr[2][TETRA_FRAME_BYTES];
	for (unsigned k = 0; k < sizeof fr; k++) fr[k / TETRA_FRAME_BYTES][k % TETRA_FRAME_BYTES] = (uint8_t)rnd16();
	fr[0][17] &= 0x80; fr[1][17] &= 0x80;
	speech_encode(fr, false, slot);
}
static void speech_direct(uint8_t s[432])
{
	uint8_t slot[TETRA_SLOT_BYTES];
	speech_new(slot);
	for (unsigned i = 0; i < 432; i++) s[i] = (uint8_t)bit(slot, i);
}
static int save(const char *file, const int16_t *in, unsigned n)	// through the radio's receive chain, round and round
{
	static int16_t out[SLOTS * 510];
	for (unsigned i = 0; i < n; i++) {	// (the start follows the end)
		double y = 0;
		for (unsigned k = 0; k < sizeof chain / sizeof *chain; k++) y += (double)in[(i + n - k) % n] * chain[k] / 16384;
		out[i] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
	}
	FILE *f = fopen(file, "wb");
	if (!f || fwrite(out, 2, n, f) != n) { perror(file); return 1; }
	return fclose(f) != 0;
}
static int direct(int c, char **v)
{
	static int16_t x[SLOTS * 510];
	who_t w = { .msg = SETUP, .dst = (uint32_t)atoi(v[3]), .src = (uint32_t)atoi(v[4]), .group = true, .hz = 700 };
	if (c > 5 && v[5][0] == 'r') w.comm = VIA_REPEATER;
	if (c > 5 && v[5][0] == 'e') w.e2e = true;
	if (c > 5 && v[5][0] == 'h') w.aie = 2;
	clear(); speech_bits = speech_direct; seed = 5; at = 4;
	call(w, 60, TX_CEASED);
	at = SLOTS;
	return save(v[2], x, modulate(bits, at * 510, amp, hz, 0.1, x, 1200, 200, 0));
}
int main(int c, char **v)
{
	if (c > 4 && !strcmp(v[1], "direct")) return direct(c, v);
	if (c == 3 && !strcmp(v[1], "tables")) {
		codebooks();
		FILE *f = fopen(v[2], "wb");
		return !f || fwrite(&tab, sizeof tab, 1, f) != 1 || fclose(f) != 0;
	}
	if (c < 10) { fprintf(stderr, "tetra_gen file mcc mnc colour area carrier offset encryption hiss\n"); return 2; }
	unsigned mcc = (unsigned)atoi(v[2]), mnc = (unsigned)atoi(v[3]), cc = (unsigned)atoi(v[4]);
	uint8_t si[124] = { 0 }, mr[268] = { 0 }, st[268] = { 0 };
	int kind = c > 10 ? v[10][0] : 0;
	code = ((mcc << 20 | mnc << 6 | cc) << 2) | 3u;
	bits_put(si, 0, 2, 2);			// broadcast, SYSINFO
	bits_put(si, 4, (uint32_t)atoi(v[6]), 12);
	bits_put(si, 16, 4, 4);			// 400 MHz band
	bits_put(si, 20, (uint32_t)atoi(v[7]), 2);
	bits_put(si, 82, (uint32_t)atoi(v[5]), 14);
	bits_put(si, 122 - 0, (uint32_t)atoi(v[8]), 1);	// the BS service details' air interface encryption bit
	if (kind == 'c' || kind == 'e') announce(mr, c > 11 ? (uint32_t)atoi(v[11]) : 1001, c > 12 ? (uint32_t)atoi(v[12]) : 2048001, (unsigned)atoi(v[6]), kind == 'e');
	if (kind == 'm') {
		message_new(mr, (uint32_t)atoi(v[11]), (uint32_t)atoi(v[12]), c > 13 ? v[13] : "Tr\xE9in 1234", 0);
		message_new(st, (uint32_t)atoi(v[11]), (uint32_t)atoi(v[12]), NULL, 32770);
	}
	seed = 5;
	for (unsigned i = 0; i < BURSTS; i++) {
		unsigned tn = i % 4 + 1, fn = i / 4 % 18 + 1, mn = i / 72 + 1;
		if (kind == 'm' && tn == 1 && i % 8 == 4) { full_burst(i < BURSTS / 2 ? mr : st, NULL, 0); continue; }
		if (kind != 'm' && mr[13] && tn == 1 && i % 8 == 4) { full_burst(mr, NULL, 0); continue; }
		if (kind != 'm' && mr[13] && tn == 2 && fn != 18) {		// (frame 18 is control on every timeslot)
			uint8_t slot[TETRA_SLOT_BYTES];
			speech_new(slot);
			full_burst(NULL, slot, 1u << 12 | MARKER << 6 | MARKER);
			continue;
		}
		uint8_t *b = burst_new(), a[30], d[60] = { 0 };
		if (kind == 's' || (tn == 1 && i % 8 == 0)) {
			bits_put(d, 4, cc, 6); bits_put(d, 10, tn - 1, 2); bits_put(d, 12, fn, 5); bits_put(d, 17, mn, 6);
			bits_put(d, 31, mcc, 10); bits_put(d, 41, mnc, 14);
			for (unsigned k = 0; k < 80; k++) b[14 + k] = k < 8 || k >= 72;	// the frequency correction field
			encode(d, 120, 11, 3, b + 94);
			encode(si, 216, 101, code, b + 282);
			train(b + 214, 0x30673A7067ull, 38);
			continue;
		}
		encode(si, 216, 101, code, b + 14);
		encode(si, 216, 101, code, b + 282);
		aach(0, a);
		memcpy(b + 230, a, 14); memcpy(b + 266, a + 14, 16);
		train(b + 244, 0x1E90DEu, 22);
	}
	unsigned n = modulate(tx, ntx, NULL, NULL, 0, pcm, 1200, 300, atof(v[9]));
	return save(v[1], pcm, n);
}
