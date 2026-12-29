// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 host test: the speaker side of digital voice (src/voice.c) against a model of the prompt FIFO: the level
// and its limiter, the lead time that keeps a call from running dry, and the beeps, which start at once.
//   gcc -O1 -w -Isrc -o build/voice_test tests/voice_test.c && ./build/voice_test
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define pin_out hw_pin_out		// (the header's own writes to the real port)
#include "../src/hw.h"
#undef pin_out
void pin_out(int pin, int v);
#undef REG
#undef WX_SYNC
static uint32_t regs[2], now_us;		// the modem's 0x080, and everything else
static volatile uint32_t *host_reg(uint32_t a) { return a == 0x11000080u ? &regs[0] : &regs[1]; }
#define REG(a) (*host_reg((uint32_t)(a)))
#define WX_SYNC() do {} while (0)
static uint8_t fifo[64];
#define FIFO ((volatile uint8_t *)fifo)
#include "../src/voice.c"

// ---- the board: time, the amplifier, the DAC's gain. The FIFO holds two chunks of 4 ms ----
static int amp, dac0, fails, checks, starts, gaps, peak, pushed;
static uint32_t start_us, play_end;
uint32_t board_ticks(void) { static uint32_t spin; return now_us * 84u + (spin += 84); }	// (t2_isr waits 200 us on it)
void pin_out(int pin, int v) { if (pin == PIN_AMP) { if (v && !amp) { starts++; start_us = now_us; play_end = 0; } amp = v; } }
void irq_set(int n, void (*f)(void)) {} void irq_enable(int n, int on) {} void irq_on(void) {}
void c7_audio_pump(void) {}
void c7_voice_gain(int on) { dac0 = on; }
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL voice_test:%d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int loud;	// a call is on: the speaker running dry is a gap
static void run_ms(int ms)
{
	for (int i = 0; i < ms; i += 2) {
		now_us += 2000;
		if (amp && loud && play_end && (int32_t)(now_us - play_end) > 0) { gaps++; play_end = 0; }
		int full = play_end && (int32_t)(play_end - now_us) > 4000;
		regs[0] = full ? regs[0] | 1u << 31 : regs[0] & ~(1u << 31);
		uint32_t t = tail;
		t2_isr();
		if (tail != t) {
			pushed++;
			for (int k = 0; k < 32; k++) { int v = abs((int16_t)(fifo[2 * k] | fifo[2 * k + 1] << 8)); if (v > peak) peak = v; }
			play_end = (play_end && (int32_t)(play_end - now_us) > 0 ? play_end : now_us) + 4000;
		}
	}
}
static void fresh(void) { loud = 0; voice_stop(); run_ms(300); starts = gaps = peak = pushed = 0; }
static void tone(int16_t *p, int a) { for (int i = 0; i < 160; i++) p[i] = (int16_t)((i / 8) & 1 ? a : -a); }
// a call of n bursts, the main loop late[] ms behind on each
static void call(int n, int frames, int late_ms, int every)
{
	int16_t p[160]; tone(p, 4000);
	int ms = frames * 20, left = 0;
	for (int b = 0; b < n; b++) {
		int late = every && b % every == every - 1 ? late_ms : 0;
		for (int t = 0; t < ms; t += 2) {
			if (t == late) for (int f = 0; f < frames; f++) voice_out(p);
			if (t >= late) voice_idle_check();
			run_ms(2);
			if (amp) loud = 1;
		}
	}
	loud = 0;
}

int main(void)
{
	int16_t p[160];
	// the level: +12 dB, never past full scale, the DAC at 0 dB only while our samples play
	fresh(); CHECK(!dac0, "the FM audio's DAC gain when idle");
	tone(p, 4000); for (int i = 0; i < 6; i++) voice_out(p);
	run_ms(70); voice_idle_check(); CHECK(amp && dac0, "playing at 0 dB");
	run_ms(100); CHECK(peak > 15800 && peak < 16000, "+12 dB: %d", peak);
	run_ms(400); voice_idle_check(); CHECK(!amp && !dac0, "off, and the DAC's gain back");
	for (int g = -6; g <= 12; g += 3) for (int agc = 0; agc < 2; agc++) {
		voice_gain_db(g); voice_agc(agc); fresh();
		tone(p, 32000); for (int i = 0; i < 8; i++) voice_out(p);
		run_ms(70); voice_idle_check(); run_ms(160);
		CHECK(peak > 12000 && peak <= 28000, "loud voice at %+d dB, AGC %d: %d", g, agc, peak);
	}
	voice_agc(0);
	voice_gain_db(-6); fresh(); tone(p, 4000); for (int i = 0; i < 6; i++) voice_out(p);
	run_ms(70); voice_idle_check(); run_ms(100); CHECK(peak > 7800 && peak < 8100, "RX gain -6 dB: %d", peak);
	voice_gain_db(0);

	// the lead time, and no gap with the main loop late: DMR's 60 ms bursts, P25's 180 ms
	fresh(); uint32_t t0 = now_us; call(20, 3, 0, 0);
	CHECK(starts == 1 && start_us - t0 >= 58000 && start_us - t0 <= 64000, "starts %d, after %u us", starts, start_us - t0);
	CHECK(gaps == 0, "steady DMR: %d gaps", gaps);
	fresh(); call(50, 3, 40, 4); CHECK(gaps == 0, "DMR, 40 ms late every 4th burst: %d gaps", gaps);
	fresh(); call(12, 9, 40, 3); CHECK(gaps == 0, "P25, 40 ms late every 3rd LDU: %d gaps", gaps);
	CHECK(pushed >= 11 * 9 * 5, "nothing dropped: %d chunks", pushed);

	// one frame alone still plays, and a stop drops what waits
	fresh(); tone(p, 4000); voice_out(p); run_ms(70); voice_idle_check(); run_ms(40); CHECK(pushed == 5, "a single frame: %d chunks", pushed);
	fresh(); voice_out(p); voice_stop(); run_ms(100); voice_idle_check(); run_ms(40); CHECK(pushed == 0 && !starts, "stopped before it began: %d", pushed);

	// beeps: after two frames, as before
	fresh(); voice_beep(p); CHECK(!amp, "one frame waits"); voice_beep(p); CHECK(amp, "two start it");
	if (fails) { printf("voice_test: %d of %d checks FAILED\n", fails, checks); return 1; }
	printf("voice_test: %d checks passed (level and limiter, lead time, beeps)\n", checks);
	return 0;
}
