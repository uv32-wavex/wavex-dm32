// SPDX-License-Identifier: GPL-3.0-or-later
// P25 Phase 2 receive. The outbound channel is H-DQPSK at 6000 symbols/s: each symbol turns the phase by +-45 or
// +-135 degrees, so an FM discriminator gives four levels, and the 8 kHz tap has just enough of them (1.33 samples a
// symbol). One table interpolates and equalizes at once (p25p2_tab.h). Time runs in 1/96 sample: a symbol is 128, a
// time slot 180 symbols. A slot: 20 symbols of sync (or the inter-slot signalling) around its start, then the burst;
// its type is in four symbols of its own; the rest is XORed with a sequence made from WACN, system and NAC (every
// receiver of the system knows it: not encryption). The voice frames are laid out as DMR's. Voice is handed over only
// when its signalling (p25p2sig.c) or its encryption sync says clear; encrypted voice is counted and dropped.
#include "p25p2.h"
#include "mini.h"
#include "p25p2_tab.h"

#define SYM	128u
#define SLOT	(180u * SYM)
#define RING	P25P2_RING			// 128 ms of samples
#define HOLD	40				// voice frames kept: 24 (480 ms) while the encryption sync is awaited, and those to play
p25p2_t p25p2;
static int16_t *ring;				// P25P2_RING samples of someone else's memory (p25p2_mem)
void p25p2_mem(int16_t *m) { ring = m; }
static uint32_t wr;				// samples in
static uint32_t at_t, hunt_t;			// the time (1/96 sample) of the current slot's sync; of the hunt
static int32_t yh[80];				// the hunt's symbol waveform, 4 a symbol
static int32_t gain, dc;			// one level's step, and the middle
static uint32_t best_t; static int32_t best_c; static int best_n;
static int miss, sf, sync_n;			// slots since a sync; superframe position (0..11) of the current slot; hunt fill
static uint8_t place[12];
uint16_t p25p2_tg; uint32_t p25p2_src;
static int mark_off;				// a marker's place that isn't ours, once: + 1
static uint8_t mask[SLOT / SYM * 12 / 4];	// two bits a symbol, 2160 symbols
static int my_slot, ess_n, gap, said;		// said: our slot's bursts since its signalling told of the encryption
static uint8_t ess[12];
static uint8_t q[HOLD][9]; static uint32_t q_h, q_t, q_ok;	// in, out, and up to where the voice is proved clear

// 01 +3, 00 +1, 10 -1, 11 -3; the sync 575D57F7FF (its levels add up to zero)
static const int8_t sync_lv[20] = { 3, 3, 3, -3, 3, 3, -3, 3, 3, 3, 3, -3, -3, -3, 3, -3, -3, -3, -3, -3 };

static int32_t y_at(uint32_t t)
{
	uint32_t i = t / 96u; const int16_t *h = p2_tab[t % 96u / 3u];
	int32_t a = 0;
	for (uint32_t k = 0; k < P2_TAPS; k++) a += (ring[(i - 9u + k) & (RING - 1)] * h[k]) >> 5;
	return a >> 10;
}
// how well the sync fits at t: the correlation squared, 0..1024; the level step and the middle there
static int32_t fit(const int32_t *y, int step, int32_t *g, int32_t *m)
{
	int32_t s = 0, d = 0; int64_t e = 0;
	for (int k = 0; k < 20; k++) { int32_t v = y[k * step]; s += v; d += v * sync_lv[k]; e += (int64_t)v * v; }
	*g = d / 180; *m = s / 20;
	if (d <= 0) return 0;
	int64_t var = e - (int64_t)s * s / 20;
	if (var <= 0) return 0;
	return (int32_t)((int64_t)d * d / 180 * 1024 / var);
}
static int32_t fit_at(uint32_t t, int32_t *g, int32_t *m)
{
	int32_t y[20];
	for (uint32_t k = 0; k < 20; k++) y[k] = y_at(t + k * SYM);
	return fit(y, 1, g, m);
}
#define SAID_KEEP 12			// two superframes: a call told of but not heard isn't taken for the next one
static void voice_reset(void) { q_h = q_ok; ess_n = -1; p25p2.clear = p25p2.enc = 0; }

void p25p2_start(uint32_t wacn, uint16_t sysid, uint16_t nac, int slot)
{
	memset(&p25p2, 0, sizeof p25p2);
	uint32_t hi = (wacn >> 8) & 0xFFF, lo = wacn << 24 | (uint32_t)(sysid & 0xFFF) << 12 | (nac & 0xFFF);	// 44 bits
	memset(mask, 0, sizeof mask);
	for (int i = 0; i < 4320; i++) {
		uint32_t o = hi >> 11 & 1;
		if (o) mask[i >> 3] |= (uint8_t)(0x80 >> (i & 7));
		uint32_t b = (o ^ hi >> 1 ^ lo >> 19 ^ lo >> 14 ^ lo >> 8 ^ lo >> 3) & 1;
		hi = (hi << 1 | lo >> 31) & 0xFFF; lo = lo << 1 | b;
	}
	my_slot = slot; wr = 0; hunt_t = 10 * 96; sync_n = 0; best_c = 0; gap = 0; said = 0; mark_off = 0; p25p2_tg = 0; p25p2_src = 0;
	memset(place, 0, sizeof place);
	q_h = q_t = q_ok = 0; voice_reset();
}

static uint32_t mask_at(int k, int i) { int n = k * 180 + i; return mask[n >> 2] >> (6 - 2 * (n & 3)) & 3u; }
static int ones8(uint32_t v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }
static void take36(uint8_t f[9], const uint8_t *d, int k, int at)
{
	for (int i = 0; i < 9; i++) {
		uint32_t b = 0;
		for (int j = 0; j < 4; j++) b = b << 2 | (d[at + 4 * i + j] ^ mask_at(k, at + 4 * i + j));
		f[i] = (uint8_t)b;
	}
}
// C0 of a voice frame is a Golay word: is it whole? (the scrambler's position shows by this)
static int whole(const uint8_t f[9])
{
	uint32_t c = 0;
	for (int n = 0; n < 24; n++) { int p = 4 * (n % 18) + n / 18; c = c << 1 | (uint32_t)(f[p >> 3] >> (7 - (p & 7)) & 1); }
	if (ones8(c) & 1) return 0;
	for (int b = 23; b >= 12; b--) if (c >> b & 1) c ^= 0xC75u << (b - 11);
	return !(c & 0xFFE);
}
// The marker before every third pair of time slots (the others have the sync): 9 bits in a (40,9) code, two of them the
// logical channel, two the third of the superframe. The slot's place 0..11, -1 none. The code's rows are the standard's
// (TIA-102.BBAC), their numbers taken from RadioFoundry's source (MIT)
static int marker(int32_t lim)
{
	static const uint8_t row[9][5] = {	// the bits 100, 80 ... 1
		{ 0x88, 0x16, 0xCE, 0x36, 0xD7 }, { 0x20, 0x1D, 0xFD, 0x4F, 0x64 }, { 0x10, 0x0F, 0x4B, 0x17, 0x58 }, { 0x0C, 0x00, 0xDE, 0xD1, 0x8E },
		{ 0x02, 0x08, 0x07, 0xF7, 0xFF }, { 0x09, 0x04, 0x8D, 0x9B, 0x72 }, { 0x00, 0x9D, 0xA3, 0xA1, 0x71 }, { 0x00, 0x58, 0xCB, 0xAA, 0x4E },
		{ 0x00, 0x34, 0x3D, 0x85, 0x97 } };
	uint8_t w[5] = { 0x18, 0x42, 0x29, 0xD4, 0x61 };
	int best = 6, at = -1;
	for (uint32_t k = 0; k < 20; k++) { int32_t v = y_at(at_t + k * SYM) - dc; w[k >> 2] ^= (uint8_t)((v > 0 ? (v > lim ? 1 : 0) : v < -lim ? 3 : 2) << (6 - 2 * (k & 3))); }
	for (int i = 0; i < 88; i++) {		// (the top two bits are 0; the channel 0 or 1, the third 0 to 2)
		if ((i >> 3 & 3) == 3 || i >> 5 > 1) continue;
		int n = 0;
		for (int b = 0; b < 5; b++) { uint8_t x = w[b]; for (int r = 0; r < 7; r++) if (i >> r & 1) x ^= row[8 - r][b]; n += ones8(x); }
		if (n < best) { best = n; at = 4 * (i >> 3 & 3) + (i >> 5); }
	}
	return at;
}
static void burst(void)				// the slot at at_t: its symbols are in
{
	uint8_t d[170];
	uint32_t t = at_t + 10 * SYM;
	int32_t lim = 2 * gain;
	for (int i = 0; i < 170; i++, t += SYM) { int32_t v = y_at(t) - dc; d[i] = v > 0 ? (v > lim ? 1 : 0) : v < -lim ? 3 : 2; }
	uint32_t ty = (uint32_t)(d[10] << 6 | d[47] << 4 | d[132] << 2 | d[169]);
	int v4 = ones8(ty) <= 1, v2 = ones8(ty ^ 0x65) <= 1;
	p25p2.slots++;
	int mk = marker(lim);			// our place by the site's marker: at once when not known, else when two agree
	if (mk >= 0) {
		int off = (mk - sf + 12) % 12;
		if (off && (!p25p2.placed || mark_off == off + 1)) { sf = mk; if (p25p2.placed) voice_reset(); mark_off = 0; } else mark_off = off ? off + 1 : 0;
		if (sf == mk && !p25p2.placed) { p25p2.placed = 1; memset(place, 0, sizeof place); place[0] = 4; }
	}
	uint8_t f[9];
	if (v4) {				// where in the superframe? the scrambler that makes the voice code words whole
		for (int k = 0; k < 12; k++) {
			int s = (sf + k) % 12, n = 0;
			for (int j = 0; j < 4; j++) { static const uint8_t a[4] = { 11, 48, 96, 133 }; take36(f, d, s, a[j]); n += whole(f); }
			place[k] = (uint8_t)(place[k] - (place[k] >> 2) + n);
			if (p25p2.placed && k == 0) { if (n) break; }		// right where we are: the others needn't be tried
		}
		int b = 0; for (int k = 1; k < 12; k++) if (place[k] > place[b]) b = k;
		if (place[b] >= 3 && b) { sf = (sf + b) % 12; memset(place, 0, sizeof place); place[0] = 4; voice_reset(); }
		if (place[0] >= 3) p25p2.placed = 1;
	}
	if (!p25p2.placed) return;
	int ch = sf < 10 ? sf & 1 : 11 - sf;	// (the last two time slots change places)
	if (ch != my_slot) return;
	if (!v4 && !v2) {			// no voice: a new stretch has to prove itself again
		if (++gap == 3) { p25p2.voice = 0; voice_reset(); }	// (what is proved still plays out)
		if (++said > SAID_KEEP && gap > 3) voice_reset();
		// what the signalling says: a transmission begins (its algorithm), or goes on (its service options), or is over
		int facch = ones8(ty ^ 0x9A) <= 1 || ones8(ty ^ 0xFF) <= 1, sacch = ones8(ty ^ 0x39) <= 1 || ones8(ty ^ 0xC6) <= 1;
		if (!facch && !sacch) return;
		if (ones8(ty ^ 0x9A) <= 1 || ones8(ty ^ 0x39) <= 1) for (int i = 11; i < 169; i++) d[i] ^= (uint8_t)mask_at(sf, i);
		p2sig_t sg; int op = p25p2_sig(d, facch, &sg), crypt = sg.crypt;
		if (op < 0) return;
		p25p2.sigs++;
		if (op == P2_MAC_PTT || op == P2_MAC_END || op == P2_MAC_IDLE || op == P2_MAC_HANG) voice_reset();	// voice held from before is another's
		if (sg.tg) p25p2_tg = sg.tg;
		if (sg.src) p25p2_src = sg.src;
		if (crypt) said = 0;
		if (crypt == 1 && !p25p2.enc) { p25p2.clear = 1; q_ok = q_h; }
		else if (crypt == 2) { p25p2.enc = 1; p25p2.clear = 0; q_t = q_h = q_ok; }
		return;
	}
	gap = 0; p25p2.voice = 1;
	// the encryption sync: 24 bits in each of the four 4-frame bursts after a 2-frame one: algorithm, key, then the
	// message indicator. Clear voice has 80, 0000 and zeros
	if (v2) ess_n = 0;
	else if (ess_n >= 0) {
		for (int i = 0; i < 3; i++) { uint32_t b = 0; for (int j = 0; j < 4; j++) { int a = 84 + 4 * i + j; b = b << 2 | (d[a] ^ mask_at(sf, a)); } ess[3 * ess_n + i] = (uint8_t)b; }
		if (++ess_n == 4) {
			int w = ones8(ess[0] ^ 0x80u), h = 0; for (int i = 1; i < 12; i++) { h += ones8(ess[i]); }
			int first = w + ones8(ess[1]) + ones8(ess[2]);
			if (w + h <= 16 && first <= 5) { p25p2.clear = 1; p25p2.enc = 0; q_ok = q_h; }
			else if (w + h >= 30) { p25p2.enc = 1; p25p2.clear = 0; q_t = q_h = q_ok; }
			ess_n = -1;
		}
	}
	static const uint8_t a[4] = { 11, 48, 96, 133 };
	for (int j = 0; j < (v4 ? 4 : 2); j++) {
		p25p2.frames++;
		if (p25p2.enc) continue;
		if (q_h - q_ok >= 24) { for (uint32_t k = q_ok; k + 1 < q_h; k++) memcpy(q[k % HOLD], q[(k + 1) % HOLD], 9); q_h--; }	// unproved for long: the oldest goes
		if (q_h - q_t >= HOLD) continue;
		take36(q[q_h % HOLD], d, sf, a[j]); q_h++;
		if (p25p2.clear) q_ok = q_h;
	}
}
int p25p2_frame(uint8_t f[9])
{
	if (q_t == q_ok) return 0;
	memcpy(f, q[q_t % HOLD], 9); q_t++;
	return 1;
}

static void run(void)
{
	for (;;) {
		uint32_t have = (wr - 12u) * 96u;			// y can be made up to here
		if (wr < 40) return;
		if (!p25p2.lock) {					// hunting: 4 points a symbol
			if ((int32_t)(have - hunt_t) <= 0) return;
			for (int i = 0; i < 79; i++) yh[i] = yh[i + 1];
			yh[79] = y_at(hunt_t);
			if (++sync_n < 80) { hunt_t += SYM / 4; continue; }
			int32_t g, m, c = fit(yh + 3, 4, &g, &m);	// its first symbol: 76 points back
			if (c > 760 && g > 100 && c > best_c) { best_c = c; best_t = hunt_t - 19 * SYM; best_n = 0; }
			hunt_t += SYM / 4;
			if (!best_c || ++best_n < 4) continue;
			best_c = 0; uint32_t b = best_t; int32_t bc = 0;	// finer
			for (int o = -32; o <= 32; o += 8) { c = fit_at(best_t + (uint32_t)o, &g, &m); if (c > bc) { bc = c; b = best_t + (uint32_t)o; gain = g; dc = m; } }
			at_t = b; p25p2.lock = 1; p25p2.syncs++; miss = 0; sf = 0; p25p2.placed = 0; memset(place, 0, sizeof place);
			continue;
		}
		// the slot's burst and the next slot's sync are in
		if ((int32_t)(have - (at_t + SLOT + 21 * SYM)) <= 0) return;
		burst();
		// the next slot: its sync (half of them have one) keeps the time, the level and the middle
		at_t += SLOT; sf = (sf + 1) % 12;
		int32_t bc = 0, bg = 0, bm = 0; int bo = 0;
		for (int o = -24; o <= 24; o += 8) { int32_t g, m, c = fit_at(at_t + (uint32_t)o, &g, &m); if (c > bc) { bc = c; bg = g; bm = m; bo = o; } }
		if (bc > 640 && bg > gain / 2 && bg < gain * 2) {
			at_t += (uint32_t)(bo / 2); gain += (bg - gain) / 4; dc += (bm - dc) / 4; miss = 0; p25p2.syncs++;
		} else if (++miss > 12) { p25p2.lock = 0; p25p2.lost++; p25p2.voice = 0; hunt_t = at_t; sync_n = 0; best_c = 0; }
	}
}
void p25p2_samples(const int16_t *x, int n)
{
	for (int i = 0; i < n; i++) { ring[wr & (RING - 1)] = x[i]; wr++; if ((wr & 63) == 0) run(); }
}
