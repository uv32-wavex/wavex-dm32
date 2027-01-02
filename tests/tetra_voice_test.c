// SPDX-License-Identifier: GPL-3.0-or-later
// From DM32-NK (Copyright (c) 2026 M17Forge contributors), with its paths changed; the coder is in tetra_speech_coder.h
// TETRA voice (src/tetra/tetra_speech.c, tetra_acelp.c, and their use in tetra_rx.c). The codebooks are made up here:
// ETSI's are not in this repository. The PCM hashes are mbelib-neo's for the same frames and the same made-up codebooks
#include <stdio.h>
#include <string.h>
#include "tetra/tetra_rx.h"
#include "tetra/tetra_speech.h"
#include "tetra_speech_coder.h"

static int checks, failures;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint32_t fnv(uint32_t h, const int16_t *x, unsigned n)
{
	for (; n--; x++) {
		h = (h ^ ((uint16_t)*x & 0xFFu)) * 16777619u;
		h = (h ^ ((uint16_t)*x >> 8)) * 16777619u;
	}
	return h;
}

static void testDecoder(void)
{
	static const struct { unsigned change, lost; uint32_t hash; } run[] = {
		{ 1, 0, 0xf3543e1f },		// every bit random in every frame
		{ 20, 0, 0x683fe6f5 },		// one in 20 changes
		{ 20, 4, 0xacc4a5c0 },		// and one frame in 4 is lost
	};
	static tetra_acelp_t m;
	int16_t pcm[TETRA_PCM_SAMPLES];

	CHECK(tetra_tables_ok(&tab), "good codebooks");
	tab.gain[5][1] ^= 1;
	CHECK(!tetra_tables_ok(&tab), "a wrong one");
	tab.gain[5][1] ^= 1;
	for (unsigned r = 0; r < 3; r++) {
		uint8_t f[TETRA_FRAME_BYTES] = { 0 };
		uint32_t h = 2166136261u;

		seed = 100 + r;
		tetra_acelp_reset(&m, &tab);
		for (unsigned i = 0; i < 2000; i++) {
			bool bad = run[r].lost && (i < 3 || rnd16() % run[r].lost == 0);

			for (unsigned k = 0; k < 137; k++)
				if (rnd16() % run[r].change == 0)
					f[k >> 3] = (uint8_t)(f[k >> 3] ^ ((rnd16() & 1u) << (7 - (k & 7))));
			tetra_acelp_decode(&m, f, bad, pcm);
			h = fnv(h, pcm, TETRA_PCM_SAMPLES);
		}
		CHECK(h == run[r].hash, "run %u: %08x", r, h);
	}
	// Loss fades to nothing
	for (unsigned i = 0; i < 60; i++)
		tetra_acelp_decode(&m, NULL, true, pcm);
	for (unsigned i = 0; i < TETRA_PCM_SAMPLES; i++)
		CHECK(pcm[i] > -100 && pcm[i] < 100, "still %d after 1.8 s lost", pcm[i]);
}

static void frames(uint8_t fr[2][TETRA_FRAME_BYTES])
{
	for (unsigned i = 0; i < 2 * TETRA_FRAME_BYTES; i++)
		fr[i / TETRA_FRAME_BYTES][i % TETRA_FRAME_BYTES] = (uint8_t)rnd16();
	fr[0][17] &= 0x80;
	fr[1][17] &= 0x80;
}

static void testChannel(void)
{
	uint8_t fr[2][TETRA_FRAME_BYTES], got[2][TETRA_FRAME_BYTES], slot[TETRA_SLOT_BYTES];
	uint16_t surv[TETRA_SPEECH_SURV];
	unsigned caught = 0;
	bool bad[2];

	seed = 1;
	for (unsigned r = 0; r < 200; r++) {
		bool stolen = r & 1u;

		frames(fr);
		speech_encode(fr, stolen, slot);
		tetra_speech_decode(slot, stolen, surv, got, bad);
		CHECK(!bad[1] && bad[0] == stolen, "run %u: bad %d %d", r, bad[0], bad[1]);
		CHECK(!memcmp(got[1], fr[1], sizeof fr[1]) && (stolen || !memcmp(got[0], fr[0], sizeof fr[0])), "run %u", r);
		// Noise instead: the CRC says so, but for one in 256 (16 when stolen)
		for (unsigned i = 0; i < sizeof slot; i++)
			slot[i] = (uint8_t)rnd16();
		tetra_speech_decode(slot, stolen, surv, got, bad);
		caught += bad[1];
	}
	CHECK(caught > 180, "%u of 200 noise slots told", caught);
	// A burst of errors spread over the slot by the interleaving, in the protected classes
	frames(fr);
	speech_encode(fr, false, slot);
	for (unsigned i = 102; i < 432; i += 33) {
		unsigned at = i % 18 * 24 + i / 18;

		slot[at >> 3] ^= (uint8_t)(0x80u >> (at & 7u));
	}
	tetra_speech_decode(slot, false, surv, got, bad);
	CHECK(!bad[0] && !bad[1] && !memcmp(got, fr, sizeof fr), "10 errors corrected");
}

// ---- In the receiver ----

static unsigned heard;

static void tune(void *ctx, uint32_t hz) { (void)ctx; (void)hz; }

static void on_pcm(void *ctx, const int16_t *pcm)
{
	(void)ctx;
	(void)pcm;
	heard++;
}

static void testReceiver(void)
{
	static tetra_rx_t m;
	const tetra_tables_t *none = tetra_tables_room();
	uint8_t fr[2][TETRA_FRAME_BYTES], slot[TETRA_SLOT_BYTES];
	uint32_t now = 1000;
	tetra_view_t v;

	seed = 3;
	frames(fr);
	speech_encode(fr, false, slot);
	CHECK(tetra_rx_open(&m, 32000, 349, NULL, 0, tune, NULL), "open");
	CHECK(!tetra_rx_voice(&m, none, on_pcm, NULL), "no codebooks, no voice");
	tetra_rx_view(&m, &v);
	CHECK(!v.voice && !m.dl.on_slot, "and the slots are not even read");
	CHECK(tetra_rx_voice(&m, &tab, on_pcm, NULL), "voice");
	tetra_rx_start(&m, 391012500, now);
	for (unsigned i = 0; i < 10; i++) {
		tetra_res_t r = { .ssi = 10, .usage_marker = 20, .addr_type = 6, .pdu = TETRA_D_SETUP, .service = 0x04 };

		m.dl.valid = true;
		m.dl.bursts++;
		m.dl.um_seen[0] |= 1u << 20;
		if (i == 5)
			m.dl.on_res(m.dl.res_ctx, &r);
		tetra_rx_tick(&m, now += 20, -80);
	}
	m.dl.on_slot(m.dl.res_ctx, 21, slot, false);
	CHECK(heard == 0, "another call's slot");
	m.dl.on_slot(m.dl.res_ctx, 20, slot, false);
	CHECK(heard == 2 && m.acelp.good_seen, "two frames a slot");
	tetra_rx_view(&m, &v);
	CHECK(v.voice && v.playing, "the view");
	tetra_dl_retune(&m.dl, false);
	CHECK(m.dl.on_slot, "voice stays after a change of cell");
}

int main(void)
{
	codebooks();
	testDecoder();
	testChannel();
	testReceiver();
	printf("%d checks, %d failed\n", checks, failures);
	return failures != 0;
}
