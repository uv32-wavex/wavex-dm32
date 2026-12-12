// Copyright (C) 2026 Manuel - EA7JRS. SPDX-License-Identifier: GPL-3.0-or-later
// 406 MHz beacons on the PC: the message (the same identifications the APRS LoRa+ app gives for the same beacons), then
// over the air: the burst (160 ms of carrier, biphase-L +-1.1 rad with 150 us transitions) at 48 kHz, an offset, white
// noise at a carrier-to-noise ratio in 25 kHz, a 25 kHz channel filter, an FM discriminator, 3.4 kHz audio, 8 kHz.
// Usage: b406_test [-c] [cn_db ...]
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "b406.h"

static int fails, nchk;
static int b406_same(const b406_msg_t *m, const uint8_t *b) { for (int n = 0; n < 144; n++) if (((m->packed[n >> 3] >> (7 - (n & 7))) & 1) != b[n]) return 0; return 1; }
#define CHECK(c, ...) do { nchk++; if (!(c)) { printf("FAIL "); fails++; printf(__VA_ARGS__); printf("\n"); } } while (0)

static double gauss(void) { double u = (rand() + 1.0) / (RAND_MAX + 2.0), v = (rand() + 1.0) / (RAND_MAX + 2.0); return sqrt(-2 * log(u)) * cos(2 * M_PI * v); }
typedef struct { int n; double h[257], zr[257], zi[257]; int p; } fir_t;
static void fir_make(fir_t *f, int n, double fc, double fs)
{
	f->n = n; f->p = 0; double s = 0;
	for (int i = 0; i < n; i++) { double t = i - (n - 1) / 2.0, x = 2 * fc / fs;
		f->h[i] = (t == 0 ? x : sin(M_PI * x * t) / (M_PI * t)) * (0.54 - 0.46 * cos(2 * M_PI * i / (n - 1))); s += f->h[i]; }
	for (int i = 0; i < n; i++) f->h[i] /= s;
	memset(f->zr, 0, sizeof f->zr); memset(f->zi, 0, sizeof f->zi);
}
static void fir_run(fir_t *f, double *re, double *im)
{
	f->zr[f->p] = *re; f->zi[f->p] = im ? *im : 0;
	double a = 0, b = 0; int k = f->p;
	for (int i = 0; i < f->n; i++) { a += f->h[i] * f->zr[k]; b += f->h[i] * f->zi[k]; if (--k < 0) k = f->n - 1; }
	if (++f->p >= f->n) f->p = 0;
	*re = a; if (im) *im = b;
}

// one burst through the air; how many valid messages came out (and the last one)
static int air(const uint8_t *bits, int nbits, double cn_db, double offset, double rate_err, int seed, b406_msg_t *out)
{
	srand(seed);
	b406_reset();
	const double fs = 48000, spb = fs / (400.0 * (1 + rate_err));
	double noise = sqrt(pow(10, -cn_db / 10) * fs / 25000.0 / 2), ph = 0.7, lr = 1, li = 0;
	fir_t ch, au; fir_make(&ch, 97, 12500, fs); fir_make(&au, 97, 3400, fs);
	int carrier = (int)(0.16 * fs), lead = (int)(0.5 * fs), total = lead + carrier + (int)(nbits * spb) + lead;
	int16_t buf[64]; int on = 0, dec = 0; double mod = 0;
	for (int n = 0; n < total; n++) {
		double target = 0; int burst = n >= lead && n < total - lead;
		if (n >= lead + carrier && n < total - lead) {
			double t = (n - lead - carrier) / spb; int k = (int)t; if (k >= nbits) k = nbits - 1;
			target = (bits[k] == 1) == (t - k < 0.5) ? 1.1 : -1.1;
		}
		mod += (target - mod) * (1 - exp(-1 / (fs * 50e-6)));	// ~150 us to settle
		ph += 2 * M_PI * offset / fs;
		double re = burst ? cos(ph + mod) : 0, im = burst ? sin(ph + mod) : 0;
		re += noise * gauss(); im += noise * gauss();
		fir_run(&ch, &re, &im);
		double d = atan2(im * lr - re * li, re * lr + im * li) * fs / (2 * M_PI);
		lr = re; li = im;
		fir_run(&au, &d, 0);
		if (++dec == 6) { dec = 0; double v = d * 4; buf[on++] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); if (on == 64) { b406_samples(buf, on); on = 0; } }
	}
	if (on) b406_samples(buf, on);
	int got = 0;
	for (int i = 0; i < nb406; i++) { got += b406_list[i].bursts; if (out) *out = b406_list[i].m; }
	return got;
}

int main(int argc, char **argv)
{
	uint8_t b[144];
	b406_msg_t m;
	// the message: a long standard-location EPIRB (MMSI) of Spain off Tarifa, as the app builds and reads it
	b406_build_mmsi(b, 224, 123456, 3611667, -535000, 1, 0);
	b406_parse(b, 144, &m);
	CHECK(b406_valid(&m) && m.longmsg && !m.user && m.country == 224 && !strcmp(m.type, "EPIRB") && b406_distress(&m), "standard location: %s %s", m.proto, m.id);
	CHECK(!strcmp(m.hexid, "1C043C4800FFBFF") && !strcmp(m.hex, "8E021E24002420AB5F26379C260AD9"), "hex %s / %s (the app: 1C043C4800FFBFF / 8E021E24002420AB5F26379C260AD9)", m.hexid, m.hex);
	CHECK(m.has_pos && abs(m.lat_e5 - 3611667) < 120 && abs(m.lon_e5 + 535000) < 120 && m.src == 1 && m.homing == 2, "position %d %d", (int)m.lat_e5, (int)m.lon_e5);
	CHECK(!strcmp(m.id, "MMSI ...123456"), "id %s", m.id);
	uint8_t bad[144]; memcpy(bad, b, 144); bad[60] ^= 1; b406_parse(bad, 144, &m); CHECK(!b406_valid(&m), "BCH-1 catches an error");
	memcpy(bad, b, 144); bad[120] ^= 1; b406_parse(bad, 144, &m); CHECK(m.bch2 == 0, "BCH-2 catches an error");
	uint8_t st[144]; b406_build_mmsi(st, 224, 123456, 0, 0, 0, 1); b406_parse(st, 144, &m);
	CHECK(b406_valid(&m) && m.selftest && !b406_distress(&m) && !m.has_pos && !strcmp(m.hexid, "1C043C4800FFBFF") && !strcmp(m.hex, "8E021E24007FDFF979E0B783E0F66C"), "self-test %s %s", m.hexid, m.hex);

	int check = argc > 1 && !strcmp(argv[1], "-c");
	if (check) {
		b406_msg_t o;
		CHECK(air(b, 144, 30, 0, 0, 1, &o) == 1 && b406_same(&o, b), "clean, on frequency");
		CHECK(air(b, 144, 20, 5000, 0, 2, &o) == 1 && !strcmp(o.hexid, "1C043C4800FFBFF"), "5 kHz off (406.037 tuned at 406.031)");
		CHECK(air(b, 144, 20, -5000, 0.01, 3, &o) == 1, "-5 kHz off, the beacon's clock 1 %% fast");
		CHECK(air(b, 144, 20, 2000, -0.01, 4, &o) == 1, "the beacon's clock 1 %% slow");
		CHECK(air(st, 144, 20, 0, 0, 5, &o) == 1 && o.selftest, "a self-test");
		int ok = 0; for (int s = 0; s < 10; s++) ok += air(b, 144, 12, 3000, 0, 100 + s, 0) == 1;
		CHECK(ok >= 9, "C/N 12 dB: %d of 10", ok);
		int noise = 0; uint8_t z[144]; memset(z, 0, sizeof z);
		for (int s = 0; s < 5; s++) noise += air(z, 0, -100, 0, 0, 200 + s, 0);
		CHECK(noise == 0, "nothing out of noise (%d)", noise);
		printf("%d checks, %d failed\n", nchk, fails);
		return fails != 0;
	}
	double cn[16]; int n = 0;
	for (int i = 1; i < argc && n < 16; i++) cn[n++] = atof(argv[i]);
	if (!n) for (double c = 4; c <= 14; c += 2) cn[n++] = c;
	for (int i = 0; i < n; i++) {
		int ok = 0, tries = 40;
		for (int s = 0; s < tries; s++) ok += air(b, 144, cn[i], (s % 5 - 2) * 2500.0, (s % 3 - 1) * 0.008, 1000 + s, 0) == 1;
		printf("C/N %4.1f dB in 25 kHz: %2d of %d bursts decoded (syncs %u, bad %u)\n", cn[i], ok, tries, (unsigned)b406_syncs, (unsigned)b406_bad);
	}
	printf("%d checks, %d failed\n", nchk, fails);
	return fails != 0;
}
