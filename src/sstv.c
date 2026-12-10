// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: SSTV receive. A C port of the PicoSSTV decoder (Copyright (c) 2025 Jonathan P Dawson, MIT
// licence) as the RT-950 port (Sarsat) uses it, with that port's additions: a start on noise given up after 8 lines,
// another mode's line syncs twice in a row starting a new picture. Changed for this radio: 8 kHz in (it was 15 kHz:
// the sync confirmation counts 21 samples, 2.6 ms, as its 40 did), the mode table worked out at compile time, the
// line kept at the screen's width, each line drawn at once (no picture in RAM: it doesn't fit).
// The audio is made analytic (shift by fs/4, half-band filter, shift back), its phase found by CORDIC, the frequency
// is the phase step; below 1400 Hz for 2.6 ms is a line sync; 1500..2300 Hz is black..white.
#include "sstv.h"
#include "mini.h"

#define FS 8000
#define SC 256				// the sample counts' fraction bits (x 256)
#define MS(ms) ((uint32_t)((ms) * (SC * FS / 1000.0)))	// milliseconds to samples x SC (compile time)
#define SYNC_N 21			// samples under 1400 Hz that make a sync (2.6 ms)
#define TIMEOUT (30u * FS)		// no line sync for 30 s: the picture is over

typedef struct { uint16_t w, h; uint32_t line, col, gap, px, hs; } smode_t;	// samples x SC
enum { MARTIN1, MARTIN2, SCOTTIE1, SCOTTIE2, SCOTTIEDX, PD50, PD90, PD120, PD180, SC260, SC2120, SC2180,
	ROBOT24, ROBOT36, ROBOT72, BW8, BW12, NMODES };
#define MARTIN(ct)  { 320, 256, MS((ct) * 3 + 0.572 * 4 + 4.862), MS((ct) + 0.572), MS(0.572), MS((ct) / 320), MS(4.862) }
#define SCOTTIE(ct) { 320, 256, MS((ct) * 3 + 1.5 * 3 + 9), MS((ct) + 1.5), MS(1.5), MS((ct) / 320), MS(9) }
#define PD(ct, w, h) { w, h, MS((ct) * 4 + 2.08 + 20), MS(ct), MS(2.08), MS((ct) / (w)), MS(20) }
#define SC2(ct)     { 320, 256, MS((ct) * 3 + 5), MS(ct), 0, MS((ct) / 320), MS(5) }
static const smode_t modes[NMODES] = {
	MARTIN(146.342), MARTIN(73.216), SCOTTIE(138.240), SCOTTIE(88.064), SCOTTIE(345.600),
	PD(91.520, 320, 128), PD(170.240, 320, 128), PD(121.600, 640, 248), PD(183.040, 640, 248),
	SC2(78.468), SC2(156.852), SC2(235.362),
	{ 160, 120, MS((46 + 4) * 4), MS(46), MS(1.5), MS(46.0 / 160), MS(4) },		// Robot 24
	{ 320, 240, MS(44 * 3 + 6 * 1.5 + 9), MS(44), MS(6), MS(44.0 / 320), MS(9) },	// Robot 36
	{ 320, 240, MS((69 + 6) * 4), MS(69), MS(1.5), MS(69.0 / 320), MS(6) },		// Robot 72
	{ 160, 120, MS(60 + 7), MS(60), 0, MS(60.0 / 160), MS(7) },			// B&W 8
	{ 160, 120, MS(93 + 7), MS(93), 0, MS(93.0 / 160), MS(7) },			// B&W 12
};
static const char *const names[NMODES] = { "Martin M1", "Martin M2", "Scottie S1", "Scottie S2", "Scottie DX",
	"PD 50", "PD 90", "PD 120", "PD 180", "SC2 60", "SC2 120", "SC2 180", "Robot 24", "Robot 36", "Robot 72",
	"B&W 8", "B&W 12" };

// ---- the frequency of each sample ----
static int16_t hb_i[64], hb_q[64]; static uint8_t hb_p;
static void halfband(int16_t *i, int16_t *q)	// 63 taps, every other one 0 (PicoSSTV's half_band_filter2)
{
	static const int16_t k[15] = { 1, -6, 16, -32, 60, -102, 164, -254, 381, -561, 818, -1209, 1876, -3347, 10387 };
	hb_i[hb_p] = *i; hb_q[hb_p] = *q;
	hb_p = (hb_p + 1) & 63;
	int32_t si = (int32_t)hb_i[(hb_p + 31) & 63] * 16384, sq = (int32_t)hb_q[(hb_p + 31) & 63] * 16384;
	for (int t = 0; t < 15; t++) {
		int a = (hb_p + 2 + 2 * t) & 63, b = (hb_p + 60 - 2 * t) & 63;
		si += ((int32_t)hb_i[a] + hb_i[b]) * k[t];
		sq += ((int32_t)hb_q[a] + hb_q[b]) * k[t];
	}
	*i = (int16_t)(si >> 15); *q = (int16_t)(sq >> 15);
}
static int16_t cordic_phase(int32_t i, int32_t q)	// 32768 = pi
{
	static const int16_t th[17] = { 8192, 4836, 2555, 1297, 651, 326, 163, 81, 41, 20, 10, 5, 3, 1, 1, 0, 0 };
	int16_t ph = 0;
	if (i < 0) { int32_t t = i; if (q > 0) { i = q; q = -t; ph = -16384; } else { i = -q; q = t; ph = 16384; } }
	for (int k = 0; k <= 16; k++) {
		int32_t t = i;
		if (q >= 0) { i += q >> k; q -= t >> k; ph = (int16_t)(ph - th[k]); }
		else { i -= q >> k; q += t >> k; ph = (int16_t)(ph + th[k]); }
	}
	return ph;
}
static uint8_t ssb_ph; static int16_t last_phase; static int32_t smooth;
static uint16_t freq_of(int16_t x)
{
	int16_t a = (int16_t)(x >> 1), ii, qq;
	ssb_ph = (ssb_ph + 1) & 3;
	switch (ssb_ph) { case 0: ii = a; qq = 0; break; case 1: ii = 0; qq = (int16_t)-a; break; case 2: ii = (int16_t)-a; qq = 0; break; default: ii = 0; qq = a; }	// shift by +fs/4
	halfband(&ii, &qq);
	int16_t si, sq;							// and back by -fs/4
	switch (ssb_ph) { case 0: si = (int16_t)-qq; sq = ii; break; case 1: si = (int16_t)-ii; sq = (int16_t)-qq; break; case 2: si = qq; sq = (int16_t)-ii; break; default: si = ii; sq = qq; }
	int16_t ph = cordic_phase(si, sq);
	int16_t d = (int16_t)(last_phase - ph);
	last_phase = ph;
	int32_t f = ((int32_t)d * FS) >> 16;				// Hz
	smooth += (f - smooth) >> 2;					// ~0.5 ms (PicoSSTV: 8 samples at 15 kHz)
	return (uint16_t)(smooth < 1000 ? 1000 : smooth > 2500 ? 2500 : smooth);
}

// ---- lines and pixels ----
static uint8_t st;			// 0 looking for a sync, 1 confirming the mode, 2 a picture
static uint8_t confirming, start_checked, alt_mode, alt_count, mode, busy, changed;
static uint16_t last_sample, last_x, last_y, good_syncs, pix_n, cur_y;
static uint32_t sync_counter, sample_no, last_hsync, confirmed_at, image_sample, spl_mean, sync_timeout, confirm_count, pix_acc, images;
static uint8_t line[SSTV_W][4];		// the line's colour parts, at the screen's width
static uint16_t row[SSTV_W];

const char *sstv_mode(void) { return mode < NMODES && (busy || images || st == 2) ? names[mode] : ""; }
int sstv_busy(void) { return busy; }
int sstv_pct(void) { int h = modes[mode].h; return h ? (cur_y + 1) * 100 / h : 0; }
uint32_t sstv_count(void) { return images; }
int sstv_new(void) { int c = changed; changed = 0; return c; }

static int near(uint32_t len, uint32_t ln) { return len > 99 * ln / (100 * SC) && len < 101 * ln / (100 * SC); }

static void to_pixel(uint16_t *x, uint16_t *y, uint8_t *c, int32_t s)	// the sample's colour part and place
{
	static const uint8_t gbr[4] = { 1, 2, 0, 4 };	// Martin and Scottie send g-b-r
	const smode_t *m = &modes[mode];
	int32_t spl = (int32_t)spl_mean;
	*x = 0; *y = 0; *c = 4;
	if (mode == MARTIN1 || mode == MARTIN2) {
		s += MS(2.0); s -= (int32_t)m->hs;		// (2 ms: the sync detection's delay)
		if (s < 0) return;
		*y = (uint16_t)(s / spl); s -= *y * spl;
		int k = s / (int32_t)m->col; s -= k * (int32_t)m->col;
		*c = gbr[k > 3 ? 3 : k]; *x = (uint16_t)(s / (int32_t)m->px);
	} else if (mode == ROBOT36) {
		s -= (int32_t)m->hs;
		if (s < 0) return;
		*y = (uint16_t)(s / spl); s -= *y * spl;
		if (s < (int32_t)(m->col * 2)) { *c = 0; *x = (uint16_t)(s / (int32_t)(m->px * 2)); }	// Y, twice as long
		else if (s < (int32_t)(m->col * 2 + m->gap)) { *c = 3; *x = (uint16_t)((s - (int32_t)m->col * 2) / (int32_t)m->px); }	// which chroma
		else if (s > (int32_t)(m->col * 2 + m->gap)) { *c = (uint8_t)(1 + (*y % 2)); s -= (int32_t)(m->col * 2 + m->gap); *x = (uint16_t)(s / (int32_t)m->px); }
	} else if (mode == ROBOT24 || mode == ROBOT72) {
		s += MS(5.0);
		*y = (uint16_t)(s / spl); s -= *y * spl;
		int32_t pc = (int32_t)(m->col + m->hs);
		if (s < 2 * pc) { *c = 0; s -= 2 * (int32_t)m->hs; *x = (uint16_t)(s < 0 ? 0 : s / (2 * (int32_t)m->px)); }
		else if (s < 3 * pc) { *c = 1; s -= (int32_t)m->hs + 2 * pc; *x = (uint16_t)(s < 0 ? 0 : s / (int32_t)m->px); }
		else if (s < 4 * pc) { *c = 2; s -= (int32_t)m->hs + 3 * pc; *x = (uint16_t)(s < 0 ? 0 : s / (int32_t)m->px); }
		else *c = 4;
		if (s < 0) { *x = 0; *y = 0; *c = 4; }
	} else if (mode == BW8 || mode == BW12) {
		s += MS(3.0);
		*y = (uint16_t)(s / spl); s -= *y * spl;
		if (s < (int32_t)(m->col + m->hs)) { *c = 0; s -= (int32_t)m->hs; *x = (uint16_t)(s < 0 ? 0 : s / (int32_t)m->px); }
		if (s < 0) { *x = 0; *y = 0; *c = 4; }
	} else if (mode == SCOTTIE1 || mode == SCOTTIE2 || mode == SCOTTIEDX) {
		s += MS(1.0);
		s -= (int32_t)(m->col + m->hs);		// the sync is mid-line, between blue and red
		if (s < 0) return;
		*y = (uint16_t)(s / spl); s -= *y * spl;
		int k;
		if (s < 2 * (int32_t)m->col) { k = s / (int32_t)m->col; s -= k * (int32_t)m->col; }
		else { s -= 2 * (int32_t)m->col + (int32_t)m->hs; k = 2 + s / (int32_t)m->col; }
		if (s < 0) { *y = 0; return; }
		*c = gbr[k > 3 ? 3 : k]; *x = (uint16_t)(s / (int32_t)m->px);
	} else if (mode >= PD50 && mode <= PD180) {
		s += MS(1.0); s -= (int32_t)m->hs;
		if (s < 0) return;
		*y = (uint16_t)(s / spl); s -= *y * spl;
		int k = s / (int32_t)m->col; s -= k * (int32_t)m->col;
		*c = (uint8_t)(k > 4 ? 4 : k); *x = (uint16_t)(s / (int32_t)m->px);
	} else {					// SC2
		s += MS(2.25); s -= (int32_t)m->hs;
		if (s < 0) return;
		*y = (uint16_t)(s / spl); s -= *y * spl;
		int k = s / (int32_t)m->col;
		if (k < 3) { *c = (uint8_t)k; s -= k * (int32_t)m->col; *x = (uint16_t)(s / (int32_t)m->px); }
	}
}

static uint16_t rgb565(int r, int g, int b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3)); }
static int clamp8(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static uint16_t ycc(int y, int cr, int cb)
{
	cr -= 128; cb -= 128;
	return rgb565(clamp8(y + 45 * cr / 32), clamp8(y - (11 * cb + 23 * cr) / 32), clamp8(y + 113 * cb / 64));
}
static void out_row(int y, int h)			// line y of h to the screen's rows
{
	int y0 = y * SSTV_H / h, y1 = (y + 1) * SSTV_H / h;
	if (y0 >= SSTV_H) return;
	if (y1 <= y0) y1 = y0 + 1;
	sstv_row(row, y0, y1);
}
static void emit_line(uint16_t y)			// a whole line: to RGB, then drawn
{
	const smode_t *m = &modes[mode];
	if (mode >= PD50 && mode <= PD180) {	// two lines a pass: Y1 Cr Cb Y2
		for (int x = 0; x < SSTV_W; x++) row[x] = ycc(line[x][0], line[x][1], line[x][2]);
		out_row(y * 2, m->h * 2);
		for (int x = 0; x < SSTV_W; x++) row[x] = ycc(line[x][3], line[x][1], line[x][2]);
		out_row(y * 2 + 1, m->h * 2);
	} else if (mode == ROBOT24 || mode == ROBOT72) {
		for (int x = 0; x < SSTV_W; x++) row[x] = ycc(line[x][0], line[x][1], line[x][2]);
		out_row(y, m->h);
	} else if (mode == ROBOT36) {			// Cr and Cb on alternate lines: which one, from the colour gap
		int n = 40 * SSTV_W / 320, cnt = 0, cr = 2, cb = 1;
		for (int x = 0; x < n; x++) if (line[x][3] > 128) cnt++;
		if ((cnt * 2 < n && y % 2 == 0) || (cnt * 2 > n && y % 2 == 1)) { cr = 1; cb = 2; }
		for (int x = 0; x < SSTV_W; x++) row[x] = ycc(line[x][0], line[x][cr], line[x][cb]);
		out_row(y, m->h);
	} else if (mode == BW8 || mode == BW12) {
		for (int x = 0; x < SSTV_W; x++) row[x] = rgb565(line[x][0], line[x][0], line[x][0]);
		out_row(y, m->h);
	} else {
		for (int x = 0; x < SSTV_W; x++) row[x] = rgb565(line[x][0], line[x][1], line[x][2]);
		out_row(y, m->h);
	}
	cur_y = y; changed = 1;
}

static void begin_image(void)
{
	st = 2; confirmed_at = sample_no;
	pix_acc = 0; pix_n = 0; last_x = 0; last_y = 0; image_sample = 0;
	sync_timeout = TIMEOUT; good_syncs = 0; start_checked = 0; alt_count = 0;
	memset(line, 0, sizeof line);
	busy = 1; cur_y = 0; changed = 1;
}
static void end_image(int whole)
{
	st = 0; sync_counter = 0;
	if (whole) images++;
	busy = 0; changed = 1;
}

static void decode(uint16_t s)
{
	int sync = 0; uint32_t len = 0;
	if (!confirming) { if (s < 1400 && last_sample >= 1400) { confirming = 1; sync_counter = 0; } }
	else {
		if (s < 1400) sync_counter++; else if (sync_counter) sync_counter--;
		if (sync_counter == SYNC_N) { sync = 1; len = sample_no - last_hsync; last_hsync = sample_no; confirming = 0; }
	}
	if (st == 0) {
		if (sync) {
			uint32_t least = 0xFFFFFFFFu;
			for (int k = 0; k < NMODES; k++) if (near(len, modes[k].line)) {
				int32_t e = (int32_t)len - (int32_t)(modes[k].line / SC); uint32_t ae = (uint32_t)(e < 0 ? -e : e);
				if (ae < least) { least = ae; mode = (uint8_t)k; spl_mean = modes[k].line; }
				confirm_count = 0; st = 1;
			}
		}
	} else if (st == 1) {
		if (sync) {
			if (near(len, modes[mode].line)) begin_image();
			else if (++confirm_count == 4) st = 0;
		}
	} else {
		const smode_t *m = &modes[mode];
		uint16_t x, y; uint8_t c;
		to_pixel(&x, &y, &c, (int32_t)image_sample);
		if (x != last_x && c < 4 && pix_n) {		// a pixel done
			uint8_t v = (uint8_t)(pix_acc / pix_n);
			if (y > last_y) emit_line(last_y);	// (the line before it is complete)
			if (last_x < m->w) {			// to the screen's columns it covers
				int c0 = last_x * SSTV_W / m->w, c1 = (last_x + 1) * SSTV_W / m->w;
				if (c1 <= c0) c1 = c0 + 1;
				for (int k = c0; k < c1 && k < SSTV_W; k++) line[k][c] = v;
			}
			pix_acc = 0; pix_n = 0; last_x = x; last_y = y;
		}
		if (y >= 256 || y >= m->h) { emit_line(last_y); end_image(1); goto next; }
		if (!start_checked && image_sample >= 8u * m->line) {	// a real picture has a sync at nearly every line
			start_checked = 1;
			if (good_syncs < 2) { end_image(0); goto next; }
		}
		if (sync) {
			if (near(len, m->line)) {		// slant correction: the line length from the syncs
				sync_timeout = TIMEOUT;
				if (good_syncs < 0xFFFF) good_syncs++;
				alt_count = 0;
				uint32_t since = sample_no - confirmed_at, nl = (SC * since + m->line / 2) / m->line;
				if (nl) spl_mean = spl_mean - (spl_mean >> 2) + ((SC * since / nl) >> 2);
			} else {				// another mode's line, twice in a row: a new picture began
				uint32_t own = m->line / SC; int multiple = 0;
				for (uint32_t k = 2; k <= 6; k++) if (len > 99 * k * own / 100 && len < 101 * k * own / 100) multiple = 1;
				int found = NMODES; uint32_t least = 0xFFFFFFFFu;
				for (int k = 0; k < NMODES && !multiple; k++) {
					if (k == mode || !near(len, modes[k].line)) continue;
					int32_t e = (int32_t)len - (int32_t)(modes[k].line / SC); uint32_t ae = (uint32_t)(e < 0 ? -e : e);
					if (ae < least) { least = ae; found = k; }
				}
				if (found == NMODES) { if (!multiple) alt_count = 0; }
				else {
					alt_count = (uint8_t)(alt_count && found == alt_mode ? alt_count + 1 : 1);
					alt_mode = (uint8_t)found;
					if (alt_count >= 2) { mode = (uint8_t)found; spl_mean = modes[found].line; begin_image(); goto next; }
				}
			}
		}
		if (!sync && !--sync_timeout) { end_image(0); goto next; }
		{ int b = 256 * ((int)s - 1500) / 800; pix_acc += (uint32_t)(b < 0 ? 0 : b > 255 ? 255 : b); }
		pix_n++;
		image_sample += SC;
	}
next:
	sample_no++;
	last_sample = s;
}

void sstv_reset(void)
{
	st = 0; confirming = 0; sync_counter = 0; busy = 0; changed = 1;
	memset(hb_i, 0, sizeof hb_i); memset(hb_q, 0, sizeof hb_q);
}
void sstv_samples(const int16_t *x, int n)
{
	for (int k = 0; k < n; k++) decode(freq_of(x[k]));
}
