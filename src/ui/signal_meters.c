// SPDX-License-Identifier: GPL-3.0-or-later
#include "support_tools.h"
#include "board.h"
#include "boot.h"
#include "chrome.h"
#include "contacts.h"
#include "draw.h"
#include "fmath.h"
#include "fonts.h"
#include "format.h"
#include "gfx.h"
#include "gps.h"
#include "icons.h"
#include "mini.h"
#include "overlay.h"
#include "preferences.h"
#include "radio.h"
#include "rf.h"
#include "route.h"
#include "settings.h"
#include "ui.h"
#include "tonefind.h"

// ---- S-meter: an analog needle, S1 to S9+40, with a peak marker ----
#define SM_CX (SAFE_W / 2)
#define SM_CY 210
#define SM_R 92
static int sm_ang, sm_peak = -999, sm_ref = -999; static uint32_t sm_peak_ms;	// sm_ref: antenna check, antenna A's level
static int sm_angle(int dbm) { int a = (dbm + 141) * 1000 / 100; return a < 0 ? 0 : a > 1000 ? 1000 : a; }	// -141..-41 dBm over the arc (0-1000)
static void sm_xy(int a, int r, int *x, int *y) { double t = M_PI_D * (0.9 - 0.8 * a / 1000.0); *x = SM_CX + (int)(r * m_cos(t)); *y = SM_CY - (int)(r * m_sin(t)); }
static void smeter_scale(void)
{
	static const char *const lab[] = { "1", "3", "5", "7", "9", "+20", "+40" };
	static const int db[] = { -141, -129, -117, -105, -93, -73, -53 };
	gfx_round(CARD_X, 50, CARD_W, 196, 14, C_CARD, C_BG);
	for (int a = 0; a <= 1000; a += 10) { int x, y; sm_xy(a, SM_R, &x, &y); gfx_fill(x, y, 2, 2, a > 480 ? C_RED : C_DIM); }
	for (int i = 0; i < 7; i++) {
		int a = sm_angle(db[i]), x0, y0, x1, y1;
		sm_xy(a, SM_R, &x0, &y0); sm_xy(a, SM_R - 8, &x1, &y1); line(x0, y0, x1, y1, 2, i > 4 ? C_RED : C_TEXT);
		sm_xy(a, SM_R + 12, &x0, &y0); gfx_text_c(&f_tiny, x0, y0 - 7, lab[i], i > 4 ? C_RED : C_TEXT, C_CARD);
	}
	gfx_text_c(&f_tiny, SM_CX, 62, "S", C_DIM, C_CARD);
}
void smeter_draw(int full)
{
	char t[80], *p;
	int d = rf.dbm;
	if (full) { app_title("S-meter"); smeter_scale(); sm_ang = -1; sm_peak = -999; gfx_text_c(&f_tiny, SAFE_W / 2, 278, "OK: peak    #: antenna check", C_DIM, C_BG); }
	int a = sm_angle(d);
	if (d > sm_peak) { sm_peak = d; sm_peak_ms = 0; }
	if (a != sm_ang) {
		int x, y;
		int xs, ys;				// 1.5: the needle from outside the hub, so the hub isn't painted over and back (issue #74)
		if (sm_ang >= 0) { sm_xy(sm_ang, SM_R - 12, &x, &y); sm_xy(sm_ang, 9, &xs, &ys); line(xs, ys, x, y, 3, C_CARD); }
		for (int k = 0; k <= 1000; k += 10) { int x2, y2; sm_xy(k, SM_R, &x2, &y2); gfx_fill(x2, y2, 2, 2, k > 480 ? C_RED : C_DIM); }
		sm_xy(a, SM_R - 12, &x, &y); sm_xy(a, 9, &xs, &ys); line(xs, ys, x, y, 3, C_ORANGE);
		if (sm_ang < 0) gfx_round(SM_CX - 6, SM_CY - 6, 12, 12, 6, C_TEXT, C_CARD);
		sm_ang = a;
	}
	// 1.5: the figures each painted once (cleared first ten times a second: issue #74)
	p = put_s(t, d < 0 ? "-" : ""); p = put_u(p, (uint32_t)(d < 0 ? -d : d), 1, ' '); p = put_s(p, " dBm   peak ");
	p = put_s(p, sm_peak < 0 ? "-" : ""); put_u(p, (uint32_t)(sm_peak < 0 ? -sm_peak : sm_peak), 1, ' ');
	gfx_text_box(&f_small, CARD_X + 8, 222, CARD_W - 16, 20, SAFE_W / 2 - gfx_text_w(&f_small, t) / 2 - (CARD_X + 8), 0, t, C_TEXT, C_CARD);
	t[0] = 0;
	if (sm_ref > -999) {			// antenna check: this antenna against antenna A (the same signal, swap antennas)
		int df = d - sm_ref;
		p = put_s(t, "vs antenna A: "); *p++ = df < 0 ? '-' : '+'; p = put_u(p, (uint32_t)(df < 0 ? -df : df), 1, ' '); put_s(p, " dB");
	}
	gfx_text_box(&f_small, 0, 252, SAFE_W, 20, (SAFE_W - gfx_text_w(&f_small, t)) / 2, 0, t, sm_ref > -999 && d - sm_ref >= 0 ? C_GREEN : C_ORANGE, C_BG);
}


// ---- Signal graph: dBm on this frequency over the last 20 s, even with the squelch shut (antenna pointing) ----
#define GR_X 34			// 1.7: the scale is left of the graph (it was in it, and the sweep wiped it each time round)
#define GR_Y 96
#define GR_W 180
#define GR_H 150
static int gr_x, gr_scale_auto, gr_lo = -130, gr_hi = -40, gr_win = 3;	// window: 2, 5, 10, 20, 30 s
static const uint8_t gr_secs[5] = { 2, 5, 10, 20, 30 };
static int16_t gr_v[GR_W];
static int gr_y(int dbm) { int y = GR_Y + GR_H - 1 - (dbm - gr_lo) * (GR_H - 1) / (gr_hi - gr_lo); return y < GR_Y ? GR_Y : y > GR_Y + GR_H - 1 ? GR_Y + GR_H - 1 : y; }
static void graph_labels(void)
{
	char t[80];
	gfx_fill(0, GR_Y - 10, GR_X - 3, GR_H + 20, C_BG);
	for (int d = -120; d <= -40; d += 20) if (d > gr_lo && d < gr_hi) {
		int y = gr_y(d);
		t[0] = '-'; put_u(t + 1, (uint32_t)-d, 1, ' '); gfx_text_r(&f_tiny, GR_X - 5, y - 8, t, C_DIM, C_BG);
	}
}
static void graph_grid_col(int x)		// one column of the card with its grid lines (the sweep clears as it goes)
{
	int y0 = GR_Y;				// 1.5: the card between the grid dots, each pixel once (issue #74)
	for (int d = -40; d >= -120; d -= 20) if (d > gr_lo && d < gr_hi) {
		int y = gr_y(d);
		if (y > y0) gfx_fill(GR_X + x, y0, 1, y - y0, C_CARD);
		if (y >= y0) { gfx_fill(GR_X + x, y, 1, 1, C_GROUP); y0 = y + 1; }
	}
	if (y0 < GR_Y + GR_H) gfx_fill(GR_X + x, y0, 1, GR_Y + GR_H - y0, C_CARD);
}
static void graph_frame(void)
{
	gfx_round(GR_X - 2, GR_Y - 2, GR_W + 4, GR_H + 4, 6, C_CARD, C_BG);
	for (int d = -120; d <= -40; d += 20) if (d > gr_lo && d < gr_hi) gfx_fill(GR_X, gr_y(d), GR_W, 1, C_GROUP);
	graph_labels();
}
void graph_draw(int full)
{
	char t[80], *p;
	int d = rf.dbm;
	if (full) {
		app_title("Signal graph");
		p = put_freq(t, rv.hz, 4); put_s(p, " MHz");
		gfx_text_c(&f_small, SAFE_W / 2, 52, t, C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, gr_scale_auto ? "OK: fixed scale   (auto now)" : "OK: auto scale   (fixed now)", C_DIM, C_BG);
		{ char w[80], *q = put_s(w, "Up Dn: "); q = put_u(q, gr_secs[gr_win], 1, ' '); put_s(q, " s across"); gfx_text_c(&f_tiny, SAFE_W / 2, 286, w, C_DIM, C_BG); }
		graph_frame();
		for (int i = 0; i < GR_W; i++) gr_v[i] = -200;
		gr_x = 0;
	}
	// the value now, big, on the right of the frequency line (1.5: painted once, not cleared first: issue #74)
	p = put_s(t, d < 0 ? "-" : ""); p = put_u(p, (uint32_t)(d < 0 ? -d : d), 1, ' '); put_s(p, " dBm");
	gfx_text_box(&f_med, 0, 70, SAFE_W, 24, (SAFE_W - gfx_text_w(&f_med, t)) / 2, 0, t, d > -80 ? C_GREEN : d > -105 ? C_ORANGE : C_TEXT, C_BG);
	if (full) return;
	// a sweep: this column drawn, the next few cleared (no full redraw, no flicker)
	gr_v[gr_x] = (int16_t)d;
	graph_grid_col((gr_x + 3) % GR_W);	// (1.5: the two before it were cleared already, the last times)
	int prev = gr_v[(gr_x + GR_W - 1) % GR_W], y = gr_y(d), y0 = prev > -200 ? gr_y(prev) : y;
	int top = y < y0 ? y : y0, h = (y < y0 ? y0 - y : y - y0) + 2;
	{	// 1.5: this column in one pass, the card and its grid dots round the trace (issue #74)
		color_t bar = d > -80 ? C_GREEN : d > -105 ? C_ORANGE : C_CYAN, run = 0; int rs = GR_Y, gy[5], ng = 0;
		for (int g = -120; g <= -40; g += 20) if (g > gr_lo && g < gr_hi) gy[ng++] = gr_y(g);
		for (int yy = GR_Y; yy <= GR_Y + GR_H; yy++) {
			color_t c = 0;
			if (yy < GR_Y + GR_H) { c = yy >= top && yy < top + h ? bar : C_CARD; if (c == C_CARD) for (int k = 0; k < ng; k++) if (gy[k] == yy) c = C_GROUP; }
			if (yy == GR_Y) run = c;
			else if (yy == GR_Y + GR_H || c != run) { gfx_fill(GR_X + gr_x, rs, 1, yy - rs, run); rs = yy; run = c; }
		}
		if (top + h > GR_Y + GR_H) gfx_fill(GR_X + gr_x, GR_Y + GR_H, 1, top + h - (GR_Y + GR_H), bar);	// (as before: the trace's last 2 rows)
	}
	gr_x = (gr_x + 1) % GR_W;
	if (gr_scale_auto && gr_x == 0) {	// auto: the next sweep fitted to what this one saw
		int lo = 0, hi = -200;
		for (int i = 0; i < GR_W; i++) if (gr_v[i] > -200) { if (gr_v[i] < lo) lo = gr_v[i]; if (gr_v[i] > hi) hi = gr_v[i]; }
		if (hi > lo) { gr_lo = lo - 5; gr_hi = hi + 5 > gr_lo + 20 ? hi + 5 : gr_lo + 20; graph_frame(); }
	}
}

// ---- Tone: which CTCSS tone or DCS code the other station sends; OK keeps it ----
// (Copyright (C) 2026 Manuel - EA7JRS.) It tried the 50 tones one after another with the chip's tone squelch, which
// seldom got there in a short transmission, and knew no DCS. Now the flat discriminator audio goes to tonefind.c (the
// detector of the APRS LoRa+ app), which names the tone or the code in a second or two. Nothing is heard meanwhile.
// OK keeps what was found as the receive and the transmit tone or code (Settings > FM > CTCSS / DCS for one way only).
// saved.x[45] bit 0: DCS audio upside down (1.5: x[9] is a P25 scan system).
static uint32_t ts_ms;
static int ts_dbm = -160;
void tone_draw(int full)
{
	char t[80], *p;
	if (full) {
		app_title("Tone");
		gfx_round(CARD_X, 52, CARD_W, 150, 14, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 222, "OK: keep (receive and transmit)", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 238, "Back: leave it   *: again", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 254, "#: DCS the other way up", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "Nothing is heard while it listens", C_DIM, C_BG);
	}
	gfx_fill(12, 56, 198, 142, C_CARD);
	p = put_freq(t, rv.hz, 4); put_s(p, " MHz");
	gfx_text_c(&f_small, SAFE_W / 2, 60, t, C_DIM, C_CARD);
	if (tonefind.kind == 1) {
		gfx_text_c(&f_small, SAFE_W / 2, 92, "CTCSS found", C_GREEN, C_CARD);
		p = put_s(t, v_ctcss[tonefind.index]); put_s(p, " Hz");
		gfx_text_c(&f_big, SAFE_W / 2, 116, t, C_TEXT, C_CARD);
	} else if (tonefind.kind == 2) {
		gfx_text_c(&f_small, SAFE_W / 2, 92, "DCS found", C_GREEN, C_CARD);
		p = put_s(t, "D"); *p++ = (char)('0' + (tonefind.value >> 6)); *p++ = (char)('0' + ((tonefind.value >> 3) & 7)); *p++ = (char)('0' + (tonefind.value & 7)); *p++ = tonefind.inverted ? 'I' : 'N'; *p = 0;
		gfx_text_c(&f_big, SAFE_W / 2, 116, t, C_TEXT, C_CARD);
	} else if (ts_dbm < -112) {
		gfx_text_c(&f_small, SAFE_W / 2, 110, "Waiting for a signal", C_DIM, C_CARD);
	} else {
		gfx_text_c(&f_small, SAFE_W / 2, 92, "Listening", C_ORANGE, C_CARD);
		gfx_text_c(&f_small, SAFE_W / 2, 120, tonefind.windows >= 3 ? "No tone or code so far" : "Have them talk", C_DIM, C_CARD);
	}
	{	// the signal, as a bar from -125 to -65 dBm
		int w = (ts_dbm + 125) * 3; if (w < 0) w = 0; if (w > 180) w = 180;
		gfx_fill(20, 168, 180, 5, C_GROUP); gfx_fill(20, 168, w, 5, tonefind.kind ? C_GREEN : C_CYAN);
		p = put_fix(t, ts_dbm, 0); put_s(p, " dBm");
		gfx_text_c(&f_tiny, SAFE_W / 2, 178, t, C_DIM, C_CARD);
	}
}
void tone_open(void)
{
	if (!radio_is_vfo()) radio_vfo(rv.hz);	// the VFO on this frequency: its tone is ours to change
	ts_ms = 0; ts_dbm = -160;
	tonefind_dcs_swap = saved.x[45] & 1;
	radio_tone_find(1);
}
void tone_tick(uint32_t ms)
{
	static uint8_t shown; static uint16_t shown_w;
	if ((ts_ms += ms) < 250) return;
	ts_ms = 0;
	int d = rf_level();
	if (d != ts_dbm || tonefind.kind != shown || tonefind.windows != shown_w) { ts_dbm = d; shown = tonefind.kind; shown_w = tonefind.windows; tone_draw(0); }
}
static void tone_set(int tx, int rx, uint8_t v) { ui_setting(tx)->v = ui_setting(rx)->v = v; *slot(tx) = *slot(rx) = v; }
void tone_leave(int keep)
{
	int kind = tonefind.kind, index = tonefind.index, inv = tonefind.inverted;
	radio_tone_find(0);
	if (!keep || !kind) return;		// (the finder never touched the VFO's own tones)
	if (kind == 1) { tone_set(SET_DCS, SET_RDCS, 0); tone_set(SET_TONE, SET_RTONE, (uint8_t)index); radio_set_tone(ctcss[index]); radio_set_rtone(ctcss[index]); }
	else { tone_set(SET_TONE, SET_RTONE, 0); tone_set(SET_DCS, SET_RDCS, (uint8_t)(index + 1 + (inv ? 104 : 0))); settings_apply(SET_DCS); settings_apply(SET_RDCS); }
	settings_dirty();
}
void tone_key(int k)
{
	if (k == K_OK) { int f = tonefind.kind; tone_leave(1); ui_toast(f ? "Kept: receive and transmit" : "Nothing found"); open_app(A_TOOLS); return; }
	if (k == K_STAR) tonefind_reset();
	else if (k == K_HASH) { saved.x[45] ^= 1; tonefind_dcs_swap = saved.x[45] & 1; settings_dirty(); tonefind_reset(); ui_toast(saved.x[45] & 1 ? "DCS read upside down" : "DCS read as it comes"); }
	else return;
	tone_draw(0);
}


void graph_key(int k)
{
	if (k == K_OK) { gr_scale_auto = !gr_scale_auto; if (!gr_scale_auto) { gr_lo = -130; gr_hi = -40; } graph_draw(1); }
	if (k == K_UP || k == K_DOWN) { gr_win = (gr_win + (k == K_UP ? 1 : 4)) % 5; graph_draw(1); }
}

void smeter_key(int k)
{
	if (k == K_OK) { sm_peak = -999; smeter_draw(0); }
	if (k == K_HASH) { if (sm_ref > -999) { sm_ref = -999; ui_toast("Antenna check off"); } else { sm_ref = rf.dbm; ui_toast("Antenna A saved: swap"); } smeter_draw(0); }
}

void smeter_tick(uint32_t ms)
{
	static uint32_t elapsed;
	if ((elapsed += ms) >= 100) { elapsed = 0; smeter_draw(0); }
}

void graph_tick(uint32_t ms)
{
	static uint32_t elapsed;
	if ((elapsed += ms) >= (uint32_t)gr_secs[gr_win] * 1000u / GR_W) { elapsed = 0; graph_draw(0); }
}
