// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: the band scope, with what the SDR page of the APRS LoRa+ app has: a frequency scale, a marker to listen
// where you choose (not only on the strongest), a jump from signal to signal, the level in S units with the colours of
// the home S-meter, a peak hold, the noise floor, a waterfall scaled to that noise, and a pause. The radio measures one
// point every 10 ms with its own level reading, so a sweep of 41 points takes 0.4 s.
#include "sweep_tools.h"
#include "chrome.h"
#include "dmr.h"
#include "draw.h"
#include "dstar.h"
#include "fonts.h"
#include "format.h"
#include "home.h"
#include "m17.h"
#include "nxdn.h"
#include "p25.h"
#include "preferences.h"
#include "radio.h"
#include "rf.h"
#include "route.h"
#include "ui.h"
#include "language.h"

static const uint32_t spans[] = { 5000, 12500, 25000, 50000, 100000 };	// the step between points; 41 points
static const char *const span_names[] = { "100 kHz", "250 kHz", "500 kHz", "1 MHz", "2 MHz" };	// half the width
#define NSPANS ((int)(sizeof spans / sizeof spans[0]))
static int span_i = 1, scope_seen;
#define SC_X 9			// first bar; one every 5 pixels
#define SC_Y 54
#define SC_H 70			// the spectrum: -130 (bottom) to -40 dBm (top)
#define SC_SCALE_Y (SC_Y + SC_H + 2)
#define WF_Y (SC_SCALE_Y + 14)
#define WF_ROWS 64		// the waterfall: one row a sweep, newest on top
static union {
	uint8_t waterfall[WF_ROWS][SCOPE_N];
	ysf_wx_list_t rooms;
} workspace;
_Static_assert(sizeof workspace.rooms <= sizeof workspace.waterfall, "WIRES-X rooms fit in the waterfall");

ysf_wx_list_t *ui_wiresx_rooms(void) { return &workspace.rooms; }

static int wf_top, wf_n;
static int16_t sc_cur[SCOPE_N], sc_hold[SCOPE_N];	// the sweep shown (kept while paused) and the peaks held
static int16_t sc_noise = -125;			// the noise floor: the median of a sweep, smoothed
static int8_t sc_mk = SCOPE_N / 2;			// the marker, a point
static uint8_t sc_pause, sc_have;
static color_t wf_color(int v)	// 0..255 -> dark blue, cyan, green, yellow, red
{
	if (v < 64) return RGB(0, 0, 40 + v * 2);
	if (v < 128) return RGB(0, (v - 64) * 4, 168);
	if (v < 192) return RGB((v - 128) * 4, 255, 168 - (v - 128) * 2);
	return RGB(255, 255 - (v - 192) * 4, 40);
}
static int sc_y(int d) { int h = (d + 130) * SC_H / 90; return SC_Y + SC_H - (h < 0 ? 0 : h > SC_H ? SC_H : h); }
static int sc_seg(int d)		// the home S-meter's segment of a level (S9 = -93 dBm, 6 dB an S point, 10 dB above S9); -1 below S1
{
	if (d >= -93) { int s = 8 + (d + 93) / 10; return s > 14 ? 14 : s; }
	int s = 8 - (-93 - d + 5) / 6;
	return s < 0 ? -1 : s;
}
static char *put_slevel(char *p, int d)	// "S7", "S9+20", "S0"
{
	int s = sc_seg(d);
	*p++ = 'S';
	if (s <= 8) { *p++ = (char)('1' + (s < 0 ? -1 : s)); *p = 0; return p; }
	*p++ = '9'; *p++ = '+'; return put_u(p, (uint32_t)((s - 8) * 10), 1, ' ');
}
static uint32_t sc_hz(int i) { return scope_center() + (uint32_t)((i - SCOPE_N / 2) * (int)scope_step()); }
static int sc_signal(int i)		// a signal: above the noise by 10 dB and the top of its own hill
{
	int d = sc_cur[i];
	if (d < sc_noise + 10) return 0;
	return (i == 0 || d >= sc_cur[i - 1]) && (i == SCOPE_N - 1 || d > sc_cur[i + 1]);
}
static void scope_restart(void)		// a new window: what was shown and held is no longer there
{
	scope_start(scope_center(), spans[span_i]);
	for (int i = 0; i < SCOPE_N; i++) sc_hold[i] = sc_cur[i] = -160;
	sc_have = 0; wf_n = 0;
}
static void scope_bars(void)
{
	for (int i = 0; i < SCOPE_N; i++) {
		int d = sc_cur[i], y = sc_y(d), x = SC_X + i * 5, s = sc_seg(d);
		gfx_fill(x, SC_Y, 4, y - SC_Y, C_CARD);
		if (y < SC_Y + SC_H) gfx_fill(x, y, 4, SC_Y + SC_H - y, s < 0 ? C_SEP : s_col[s]);
		int hy = sc_y(sc_hold[i]);
		if (sc_hold[i] > d + 2 && hy < SC_Y + SC_H) gfx_fill(x, hy, 4, 1, C_TEXT);	// the peak held
	}
	// the S points (dotted) and the noise floor (dashed), over the bars' background
	static const int8_t sp[5] = { -117, -105, -93, -73, -53 };	// S5, S7, S9, +20, +40
	static const char *const sl[5] = { "5", "7", "9", "+20", "+40" };
	for (int k = 0; k < 5; k++) {
		int y = sc_y(sp[k]);
		for (int i = 0; i < SCOPE_N; i++) if (sc_y(sc_cur[i]) > y) gfx_fill(SC_X + i * 5 + 1, y, 1, 1, C_SEP);
		tiny_num(SC_X + 1, y - 6, sl[k], k == 2 ? s_col[8] : C_DIM);
	}
	int ny = sc_y(sc_noise);
	for (int i = 0; i < SCOPE_N; i++) if (sc_y(sc_cur[i]) > ny || i % 2) gfx_fill(SC_X + i * 5, ny, 3, 1, i % 2 ? C_CARD : C_GRAY);
	// the marker: a dotted amber line through the spectrum
	int mx = SC_X + sc_mk * 5 + 1;
	for (int y = SC_Y; y < SC_Y + SC_H; y += 3) gfx_fill(mx, y, 2, 1, C_ORANGE);
}
static void scope_scale(void)		// the frequencies under the spectrum: the two ends, the centre and the marker
{
	char t[16];
	gfx_fill(10, SC_SCALE_Y, 202, 13, C_CARD);
	for (int k = 0; k < 5; k++) gfx_fill(SC_X + k * 50 + 1, SC_SCALE_Y, 1, k == 2 ? 4 : 2, C_DIM);
	gfx_fill(SC_X + sc_mk * 5, SC_SCALE_Y, 4, 2, C_ORANGE);
	put_freq(t, sc_hz(0), 3); gfx_text(&f_tiny, 12, SC_SCALE_Y + 1, t, C_DIM, C_CARD);
	put_freq(t, scope_center(), 3); gfx_text_c(&f_tiny, SAFE_W / 2, SC_SCALE_Y + 1, t, C_CYAN, C_CARD);
	put_freq(t, sc_hz(SCOPE_N - 1), 3); gfx_text_r(&f_tiny, 210, SC_SCALE_Y + 1, t, C_DIM, C_CARD);
}
static void scope_waterfall(void)
{
	int mx = SC_X + sc_mk * 5;
	for (int r = 0; r < wf_n; r++) {
		const uint8_t *row = workspace.waterfall[(wf_top + r) % WF_ROWS];
		for (int i = 0; i < SCOPE_N; i++) gfx_fill(SC_X + i * 5, WF_Y + r, 5, 1, wf_color(row[i]));
	}
	if (wf_n < WF_ROWS) gfx_fill(SC_X, WF_Y + wf_n, SCOPE_N * 5, WF_ROWS - wf_n, C_CARD);
	gfx_fill(mx + 2, WF_Y + WF_ROWS, 1, 3, C_ORANGE);	// where the marker is, under the waterfall
}
static void scope_info(void)
{
	char t[48], *p;
	int d = sc_cur[sc_mk], n = 0;
	for (int i = 0; i < SCOPE_N; i++) n += sc_signal(i);
	gfx_fill(0, 214, SAFE_W, 36, C_BG);
	p = put_freq(t, sc_hz(sc_mk), 4); p = put_s(p, "   ");
	if (sc_have) { p = put_slevel(p, d); p = put_s(p, "  "); p = put_fix(p, d, 0); put_s(p, " dBm"); } else put_s(p, "...");
	gfx_text_c(&f_small, SAFE_W / 2, 214, t, sc_have && sc_seg(d) >= 0 ? s_col[sc_seg(d)] : C_TEXT, C_BG);
	p = put_s(t, sc_pause ? ui_tr(TXT_SCOPE_PAUSED) : "+/- "); p = put_s(p, span_names[span_i]);
	if (!sc_pause) { p = put_s(p, ui_tr(TXT_SCOPE_NOISE_PREFIX)); p = put_slevel(p, sc_noise); }
	p = put_s(p, "  "); p = put_u(p, (uint32_t)n, 1, ' '); put_s(p, n == 1 ? ui_tr(TXT_SCOPE_SIGNAL_SUFFIX) : ui_tr(TXT_SCOPE_SIGNALS_SUFFIX));
	gfx_text_c(&f_tiny, SAFE_W / 2, 234, t, sc_pause ? C_ORANGE : C_DIM, C_BG);
}
static void scope_draw_part(int full)
{
	if (full) {
		app_title(ui_tr(TXT_SCOPE_TITLE));
		gfx_round(CARD_X, SC_Y - 4, CARD_W, WF_Y + WF_ROWS + 6 - (SC_Y - 4), 12, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 254, ui_tr(TXT_SCOPE_MARKER_KEYS), C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, ui_tr(TXT_SCOPE_SPAN_KEYS), C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, ui_tr(TXT_SCOPE_MOVE_KEYS), C_DIM, C_BG);
		scope_waterfall();
	}
	scope_bars();
	scope_scale();
	scope_info();
}
static void scope_sweep(void)		// a sweep is done: shown, held, the noise, a waterfall row
{
	if (sc_pause) return;
	int16_t s[SCOPE_N];
	for (int i = 0; i < SCOPE_N; i++) { sc_cur[i] = s[i] = scope_dbm[i]; sc_hold[i] = (int16_t)(sc_hold[i] - 1 > s[i] ? sc_hold[i] - 1 : s[i]); }
	for (int i = 1; i < SCOPE_N; i++) { int16_t v = s[i]; int j = i; while (j > 0 && s[j - 1] > v) { s[j] = s[j - 1]; j--; } s[j] = v; }
	int med = s[SCOPE_N / 2];
	sc_noise = (int16_t)(sc_have ? (3 * sc_noise + med) / 4 : med); sc_have = 1;
	wf_top = (wf_top + WF_ROWS - 1) % WF_ROWS;	// the waterfall from the noise (dark) to 50 dB over it (red)
	for (int i = 0; i < SCOPE_N; i++) { int v = (sc_cur[i] - sc_noise + 5) * 255 / 55; workspace.waterfall[wf_top][i] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
	if (wf_n < WF_ROWS) wf_n++;
	scope_waterfall();
	scope_draw_part(0);
}
void scope_app_open(void) { scope_seen = 0; sc_pause = 0; sc_mk = SCOPE_N / 2; scope_start(rv.hz, spans[span_i]); scope_restart(); }
void scope_app_key(int k)
{
	if (k == K_UP || k == K_DOWN) { scope_start(scope_center() + (k == K_UP ? 10 : -10) * spans[span_i], spans[span_i]); scope_restart(); sc_pause = 0; }
	else if (k == K_1 || k == K_3) {	// narrower / wider, round the marker
		uint32_t hz = sc_hz(sc_mk);
		int ni = span_i + (k == K_3 ? 1 : -1);
		if (ni < 0 || ni >= NSPANS) return;
		span_i = ni; scope_start(hz, spans[span_i]); scope_restart(); sc_mk = SCOPE_N / 2; sc_pause = 0;
	}
	else if (k == K_5) { uint32_t hz = sc_hz(sc_mk); scope_start(hz, spans[span_i]); scope_restart(); sc_mk = SCOPE_N / 2; sc_pause = 0; }
	else if (k == K_STAR || k == K_HASH) { int m = sc_mk + (k == K_HASH ? 1 : -1); if (m < 0 || m >= SCOPE_N) return; sc_mk = (int8_t)m; }
	else if (k == K_P1 || k == K_P2) {	// the next signal that way (round the end)
		for (int n = 1; n < SCOPE_N; n++) {
			int i = (sc_mk + (k == K_P2 ? n : SCOPE_N - n)) % SCOPE_N;
			if (sc_signal(i)) { sc_mk = (int8_t)i; break; }
		}
	}
	else if (k == K_0) sc_pause ^= 1;
	else if (k == K_OK) {
		uint32_t hz = sc_hz(sc_mk);
		int was = vfo_clean();
		scope_stop(); radio_vfo(hz); ui_open_home(); vfo_clean_note(was);
		return;
	}
	else return;
	if (k == K_STAR || k == K_HASH || k == K_P1 || k == K_P2 || k == K_0) { scope_bars(); scope_scale(); scope_info(); gfx_fill(SC_X, WF_Y + WF_ROWS, SCOPE_N * 5, 3, C_CARD); gfx_fill(SC_X + sc_mk * 5 + 2, WF_Y + WF_ROWS, 1, 3, C_ORANGE); }
	else scope_draw_part(1);
}

void scope_app_draw(void) { scope_draw_part(1); }

void scope_app_refresh(void)
{
	if (scope_pass() != scope_seen) {
		scope_seen = scope_pass();
		scope_sweep();
	}
}

// ---- hunt: find a nearby transmitter (a sweep of VHF and UHF, then a fine one round the strongest), or fox-hunt
// on the current frequency (the signal big, with its peak) ----
static int hunt_mode;			// 0 find, 1 fox
static int hunt_win, hunt_fine, hunt_seen;
static uint32_t hunt_best_hz, hunt_found_hz;
static int16_t hunt_best, hunt_found = -200, fox_peak = -200;
#define HUNT_STEP 50000u		// coarse: 41 points 50 kHz apart (1.8, #201: 100 kHz missed signals between the points, GMRS 462.5625 among them), on round frequencies
#define HUNT_WIN (41u * HUNT_STEP)
#define HUNT_VHF ((38000000u + HUNT_WIN - 1) / HUNT_WIN)	// windows over 136-174
#define HUNT_WINS (HUNT_VHF + (80000000u + HUNT_WIN - 1) / HUNT_WIN)	// and 400-480 MHz
static uint32_t hunt_center(int w)
{
	if (w < (int)HUNT_VHF) return 136000000u + 20u * HUNT_STEP + (uint32_t)w * HUNT_WIN;	// 1.8: the points on multiples of 50 kHz
	return 400000000u + 20u * HUNT_STEP + (uint32_t)(w - (int)HUNT_VHF) * HUNT_WIN;
}
static void hunt_start(void) { scope_settle(0); hunt_win = 0; hunt_fine = 0; hunt_best = -200; scope_start(hunt_center(0), HUNT_STEP); hunt_seen = scope_pass(); }
// 1.5 (Discord, Eric): what the fine sweeps found, the strongest first: up to six frequencies with the strongest reading
// of each (one within 15 kHz of another is the same signal); 1-6 listens there, * clears the list
static struct { uint32_t hz; int16_t dbm; } hunt_list[6];
static int hunt_n;
static void hunt_note(uint32_t hz, int dbm)
{
	int i = 0;
	while (i < hunt_n && (hz > hunt_list[i].hz ? hz - hunt_list[i].hz : hunt_list[i].hz - hz) > 15000u) i++;
	if (i < hunt_n) { if (dbm > hunt_list[i].dbm) { hunt_list[i].dbm = (int16_t)dbm; hunt_list[i].hz = hz; } }
	else if (hunt_n < 6) { hunt_list[hunt_n].hz = hz; hunt_list[hunt_n].dbm = (int16_t)dbm; hunt_n++; }
	else if (dbm > hunt_list[5].dbm) { hunt_list[5].hz = hz; hunt_list[5].dbm = (int16_t)dbm; }
	for (int a = 1; a < hunt_n; a++)
		for (int b = a; b > 0 && hunt_list[b].dbm > hunt_list[b - 1].dbm; b--) { __typeof__(hunt_list[0]) t = hunt_list[b]; hunt_list[b] = hunt_list[b - 1]; hunt_list[b - 1] = t; }
}
static void hunt_render(int full)
{
	char t[80], *p;
	if (full) {
		app_title(ui_tr(TXT_HUNT_TITLE));
		gfx_text_c(&f_tiny, SAFE_W / 2, 278, hunt_mode ? ui_tr(TXT_HUNT_FOX_KEYS) : ui_tr(TXT_HUNT_FIND_KEYS), C_DIM, C_BG);	// 1.7: two lines, "att" written out
		gfx_text_c(&f_tiny, SAFE_W / 2, 293, ui_tr(TXT_HUNT_ATT_HINT), C_DIM, C_BG);
	}
	// 1.5: the card once; what changes is painted in place, each pixel once (it was cleared each time: issue #74)
	if (full) gfx_round(CARD_X, 52, CARD_W, 210, 14, C_CARD, C_BG);
	if (hunt_mode) {			// fox: the signal on this frequency (redrawn in place 5 times a second)
		int d = rf.dbm;
		if (d > fox_peak) fox_peak = (int16_t)d;
		p = put_freq(t, rv.hz, 4); put_s(p, rf_atten_on() ? " MHz  ATT" : " MHz");	// 1.5: the attenuator (0)
		if (full) gfx_text_c(&f_small, SAFE_W / 2, 60, t, C_DIM, C_CARD);
		p = put_s(t, d < 0 ? "-" : ""); put_u(p, (uint32_t)(d < 0 ? -d : d), 1, ' ');
		int nw = gfx_text_w(&f_freq, t), uw = gfx_text_w(&f_small, " dBm"), x0 = SAFE_W / 2 - (nw + uw) / 2;
		{ gfx_item_t it[2] = { { &f_freq, (int16_t)x0, 90, d > -80 ? C_GREEN : d > -105 ? C_ORANGE : C_TEXT, t }, { &f_small, (int16_t)(x0 + nw), 108, C_DIM, " dBm" } };
		  gfx_text_panel(14, 88, 192, 46, C_CARD, it, 2); }
		int w = (d + 130) * 190 / 90; if (w < 0) w = 0; if (w > 190) w = 190;
		int pw = (fox_peak + 130) * 190 / 90; if (pw < 0) pw = 0; if (pw > 190) pw = 190;
		{	// the bar and the peak mark, a row at a time
			color_t row[192], bc = d > -80 ? C_GREEN : d > -105 ? C_ORANGE : C_TEAL;
			for (int y = 154; y < 188; y++) {
				for (int x = 0; x < 192; x++) {
					int bx = x - 1;		// (the bar from x 15, the row from x 14)
					color_t c = C_CARD;
					if (y >= 160 && y < 182 && bx >= 0 && bx < 190) c = bx < w ? bc : C_GROUP;
					if (pw > 0 && y >= 156 && y < 186 && bx >= pw - 2 && bx < pw + 1) c = C_RED;
					row[x] = c;
				}
				gfx_row(14, y, row, 192);
			}
		}
		p = put_s(t, ui_tr(TXT_HUNT_PEAK_PREFIX)); p = put_s(p, fox_peak < 0 ? "-" : ""); p = put_u(p, (uint32_t)(fox_peak < 0 ? -fox_peak : fox_peak), 1, ' '); put_s(p, " dBm");
		gfx_text_box(&f_small, 14, 198, 192, 22, SAFE_W / 2 - gfx_text_w(&f_small, t) / 2 - 14, 2, t, C_TEXT, C_CARD);
		return;
	}
	{ const char *h = hunt_fine ? (rf_atten_on() ? ui_tr(TXT_HUNT_FINE_ATT) : ui_tr(TXT_HUNT_FINE)) : (rf_atten_on() ? ui_tr(TXT_HUNT_SWEEP_ATT) : ui_tr(TXT_HUNT_SWEEP)); gfx_text_box(&f_tiny, 14, 56, 192, 16, 0, 2, h, C_DIM, C_CARD); }
	int done = hunt_fine ? (int)HUNT_WINS : hunt_win, dw = done * 190 / (int)HUNT_WINS;
	if (dw > 0) gfx_fill(15, 76, dw, 6, C_CYAN);
	if (dw < 190) gfx_fill(15 + dw, 76, 190 - dw, 6, C_GROUP);
	char t2[80]; gfx_item_t it[2]; int n = 1;
	if (hunt_found > -200) {
		p = put_freq(t, hunt_found_hz, 4); put_s(p, " MHz");
		it[0] = (gfx_item_t){ &f_med, (int16_t)(SAFE_W / 2 - gfx_text_w(&f_med, t) / 2), 110, C_TEXT, t };
		p = put_s(t2, hunt_found < 0 ? "-" : ""); p = put_u(p, (uint32_t)(hunt_found < 0 ? -hunt_found : hunt_found), 1, ' '); put_s(p, ui_tr(TXT_HUNT_STRONGEST_SUFFIX));
		it[1] = (gfx_item_t){ &f_small, (int16_t)(SAFE_W / 2 - gfx_text_w(&f_small, t2) / 2), 146, hunt_found > -90 ? C_GREEN : C_DIM, t2 }; n = 2;
	} else if (hunt_best > -100) {		// something well over the noise already
		p = put_s(t, ui_tr(TXT_HUNT_STRONGEST_PREFIX)); put_freq(p, hunt_best_hz, 3);
		it[0] = (gfx_item_t){ &f_small, (int16_t)(SAFE_W / 2 - gfx_text_w(&f_small, t) / 2), 120, C_ORANGE, t };
	} else it[0] = (gfx_item_t){ &f_small, (int16_t)(SAFE_W / 2 - gfx_text_w(&f_small, ui_tr(TXT_HUNT_WAITING)) / 2), 120, C_DIM, ui_tr(TXT_HUNT_WAITING) };
	gfx_text_panel(10, 100, 200, 70, C_CARD, it, n);
	if (hunt_n) {				// 1.5: the list, each box painted once (it covers the two lines below)
		gfx_text_box(&f_tiny, 14, 182, 192, 16, 0, 0, ui_tr(TXT_HUNT_FOUND_ORDER), C_DIM, C_CARD);
		for (int i = 0; i < 6; i++) {		// the key's digit dim, then the frequency and the reading
			char n[2] = { (char)('1' + i), 0 }, c[32], *q = c;
			int x = 14 + (i & 1) * 96, y = 198 + (i >> 1) * 16, d = i < hunt_n ? hunt_list[i].dbm : 0;
			q = put_freq(q, i < hunt_n ? hunt_list[i].hz : 0, 3); *q++ = ' ';
			q = put_s(q, d < 0 ? "-" : ""); put_u(q, (uint32_t)(d < 0 ? -d : d), 1, ' ');
			gfx_item_t it[2] = { { &f_tiny, (int16_t)x, (int16_t)y, C_DIM, n }, { &f_tiny, (int16_t)(x + 11), (int16_t)y, C_TEXT, c } };
			gfx_text_panel(x, y, 96, 16, C_CARD, it, i < hunt_n ? 2 : 0);
		}
	} else if (full) {
		gfx_text_c(&f_tiny, SAFE_W / 2, 190, ui_tr(TXT_HUNT_HELP_1), C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 206, ui_tr(TXT_HUNT_HELP_2), C_DIM, C_CARD);
	}
}
static void hunt_tick(void)		// a sweep finished: the next window, then the fine sweep round the best
{
	if (scope_pass() == hunt_seen) return;
	hunt_seen = scope_pass();
	int best = 0, sum = 0;
	for (int i = 0; i < SCOPE_N; i++) { sum += scope_dbm[i]; if (scope_dbm[i] > scope_dbm[best]) best = i; }
	int avg = sum / SCOPE_N, peak = scope_dbm[best];
	uint32_t hz = scope_center() + (uint32_t)((best - SCOPE_N / 2) * (int)scope_step());
	if (hunt_fine) {			// the fine sweep's peak is the answer; then round again
		hunt_found = (int16_t)peak; hunt_found_hz = hz;
		if (peak > -105) hunt_note(hz, peak);	// 1.5: the list (a reading in the noise is not one)
		hunt_start();
	} else {
		// the strongest reading of the whole sweep wins: a radio close by overloads the front end, so it also shows
		// (weaker) all over the band, and the first window that "stands out" was often the wrong one
		(void)avg;
		if (peak > hunt_best) { hunt_best = (int16_t)peak; hunt_best_hz = hz; }
		if (++hunt_win < (int)HUNT_WINS) scope_start(hunt_center(hunt_win), HUNT_STEP);
		else if (hunt_best > -120) { hunt_fine = 1; scope_settle(1); scope_start(hunt_best_hz, 10000); }	// 1.8: +-200 kHz round it, each point read settled (the coarse peak can sit a few points low)
		else hunt_start();		// nothing above the noise: round again
		hunt_seen = scope_pass();
	}
	if (ui_is_app(A_HUNT)) hunt_render(0);
}

// ---- which mode a signal is (after Hunt finds it): each digital mode tried for 0.8 s while the signal is on, the
// first whose frames are found is kept; none: FM ----
static const uint8_t det_modes[] = { 1, 3, 2, 6, 7, 8, 4 };	// Settings' Mode values: DMR, P25, NXDN, YSF, M17, D-STAR, NXDN96
static int det_i = -1; static uint32_t det_ms, det_proof0, det_bursts;
// 1.4 (GitHub uv32 #115): frames that passed their own check (an NID, a CRC, the FEC), not syncs: two syncs in 0.8 s
// were the test, and noise finds NXDN's short one that often, so Hunt landed on NXDN on an empty frequency
static uint32_t det_proof(int m)
{
	switch (m) {
	case 3: return p25.ldus;				// P25: LDUs whose NID decoded
	case 2: case 4: return nxdn.ids + nxdn.voice;		// NXDN: a VCALL (CRC) and the voice of a proven call
	case 6: return ysf.frames - ysf.bad;			// YSF: frames whose FICH passed its CRC
	case 7: return m17.lsf_ok * 2 + m17.voice / 8;		// M17: the LSF (CRC) or a run of voice (0.8 s holds 40)
	case 8: return dstar.headers * 2 + dstar.voice / 4;	// D-STAR: a header (FCS) or a run of voice (0.8 s holds 40)
	default: return 0;
	}
}
static void detect_try(void)
{
	ui_setting(SET_MODE)->v = det_modes[det_i]; settings_apply(SET_MODE);
	det_ms = 0; det_proof0 = det_proof(det_modes[det_i]); det_bursts = dmr_stats.bursts;
	if (ui_screen_current() == S_HOME) home_live();
}
static void detect_start(void) { det_i = 0; ui_toast(ui_tr(TXT_HUNT_DETECT_MODE)); detect_try(); }
void hunt_detection_tick(uint32_t ms)
{
	if (det_i < 0) return;
	uint32_t pr = det_proof(det_modes[det_i]);
	if (pr < det_proof0) det_proof0 = pr;		// the decoder started over after the mode change: its counts from 0
	if ((det_ms += ms) < 800) return;
	int got = det_modes[det_i] == 1 ? dmr_stats.bursts - det_bursts >= 4 || dmr_call.active : pr - det_proof0 >= 2;
	if (got) { char t[80], *p = put_s(t, ui_tr(TXT_HUNT_MODE_FOUND)); put_s(p, ui_setting_value(SET_MODE, det_modes[det_i])); ui_toast(t); det_i = -1; return; }
	if (++det_i < (int)sizeof det_modes) { detect_try(); return; }
	det_i = -1; ui_setting(SET_MODE)->v = 0; settings_apply(SET_MODE); if (ui_screen_current() == S_HOME) home_live(); ui_toast(ui_tr(TXT_HUNT_MODE_FM));
}


static void hunt_listen(uint32_t hz)
{
	vfo_clean();
	scope_stop();
	radio_vfo(hz);
	ui_open_home();
	detect_start();
}

void hunt_key(int k)
{
	if (k == K_HASH) { hunt_mode = !hunt_mode; if (hunt_mode) { scope_stop(); fox_peak = -200; } else hunt_start(); hunt_render(1); return; }
	if (k == K_STAR && hunt_mode) { fox_peak = -200; hunt_render(0); return; }
	if (k == K_OK && !hunt_mode && hunt_found > -200) { hunt_listen(hunt_found_hz); return; }
	if (k >= K_1 && k <= K_6 && !hunt_mode && k - K_1 < hunt_n) { hunt_listen(hunt_list[k - K_1].hz); return; }	// 1.5
	if (k == K_STAR && !hunt_mode && hunt_n) { hunt_n = 0; hunt_render(1); ui_toast(ui_tr(TXT_HUNT_LIST_CLEARED)); return; }
	if (k == K_0) {				// 1.5 (Discord, Eric): the attenuator, for a strong transmitter close by
		rf_atten(!rf_atten_on());
		if (hunt_mode) rf_quick_tune(rv.hz);	// (the sweep takes it at its next step)
		fox_peak = -200;
		ui_toast(rf_atten_on() ? ui_tr(TXT_HUNT_ATT_ON) : ui_tr(TXT_HUNT_ATT_OFF));
		hunt_render(1);
		return;
	}
}

void hunt_open(void) { if (hunt_mode) fox_peak = -200; else hunt_start(); }
void hunt_draw(void) { hunt_render(1); }
int hunt_is_sweeping(void) { return !hunt_mode; }

void hunt_leave(void)
{
	rf_atten(0);
	scope_stop();
}

void hunt_guard_attenuator(void)
{
	if (rf_atten_on() && !ui_is_app(A_HUNT)) {
		rf_atten(0);
		radio_retune();
	}
}

void hunt_refresh(void)
{
	static int fox_ticks;
	if (!hunt_mode) hunt_tick();
	else if (++fox_ticks >= 2) {
		fox_ticks = 0;
		hunt_render(0);
	}
}
