// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: Tools > VOR, as the VOR list of the APRS LoRa+ app. The VOR nearest to you (OurAirports, src/vor_db.h)
// with distance, bearing and whether it is over the radio horizon; OK tunes one (AM, the air band) with the Morse
// decoder on; its page compares the ident heard with the one expected, draws the expected one in dots and dashes, and
// gives the radial you are on and the way to it, worked out from the GPS (the radio can't measure a radial: that needs
// the 30 Hz tone and the 9960 Hz subcarrier, which its 8 kHz voice-filtered audio doesn't carry). # sends the compass
// there (GO TO). Without a position: the ident heard on the frequency tuned, as before.
#include "receiver_tools.h"
#include "analog.h"
#include "chrome.h"
#include "fmath.h"
#include "fonts.h"
#include "format.h"
#include "geo.h"
#include "gps.h"
#include "mini.h"
#include "morse.h"
#include "navigation.h"
#include "preferences.h"
#include "radio.h"
#include "rf.h"
#include "route.h"
#include "settings.h"
#include "vor_rec.h"
#include "language.h"

#define VOR_NEAR 20
static int16_t vor_near[VOR_NEAR];	// the nearest, nearest first
static uint8_t vor_nn, vor_page;	// how many; 0 the list, 1 a VOR's page
static int vor_sel = -1;		// the VOR on its page (an index into vor_db), -1: none known
static int32_t vor_at_la = 0x7FFFFFFF, vor_at_lo;	// where the list was made
static uint32_t vor_seq;
static int vor_pos(int32_t *la, int32_t *lo)
{
	if (gps.fix) { *la = gps.lat_e5; *lo = gps.lon_e5; return 1; }
	if (saved.last_lat != 0x7FFFFFFF) { *la = saved.last_lat; *lo = saved.last_lon; return 1; }
	return 0;
}
static void vor_find(void)		// the nearest VOR (vor_rec.h)
{
	int32_t la, lo;
	vor_nn = 0;
	if (!vor_pos(&la, &lo)) return;
	vor_at_la = la; vor_at_lo = lo;
	vor_nn = (uint8_t)vor_nearest(la, lo, (int32_t)(m_cos(la / 1e5 * 0.017453293) * 1024.0), vor_near, VOR_NEAR);
	vor_sort_exact(la, lo, vor_near, vor_nn, geo_metres_e5);
}
static int vor_horizon_km(const vor_t *v)	// smooth earth, 4/3 radius: 4.12 (sqrt h1 + sqrt h2) km, heights in metres
{
	double h1 = gps.fix && gps.alt_ok && gps.alt_dm > 20 ? gps.alt_dm / 10.0 : 2.0, h2 = v->elev_m + 10.0;
	return (int)(4.12 * (m_sqrt(h1) + m_sqrt(h2)));
}
static void vor_row(int i, char *a, char *b)
{
	vor_t v; int32_t la, lo;
	vor_get(vor_near[i], &v);
	char *p = put_s(a, v.id); p = put_s(p, v.id[2] ? "  " : "   "); put_freq(p, v.hz, 2);
	if (!vor_pos(&la, &lo)) { put_s(b, "--"); return; }
	uint32_t m = geo_metres_e5(la, lo, v.la, v.lo);
	int far = (int)(m / 1000) > vor_horizon_km(&v);
	p = b; if (far) *p++ = '(';
	p = put_dist10(p, (m + 50) / 100 > 99999 ? 99999 : (m + 50) / 100);	// (put_dist10 drops the tenth over 100)
	if (far) { *p++ = ')'; *p = 0; }
	else { *p++ = ' '; *put_u(p, (uint32_t)geo_bearing_e5(la, lo, v.la, v.lo), 3, '0') = 0; }
}
static void vor_dits(int x, int y, const char *id, color_t c)	// the ident in dots and dashes
{
	for (; *id; id++) {
		const char *mark = morse_alnum(*id);
		if (mark) {
			for (; *mark; mark++) {
				int w = *mark == '-' ? 9 : 3;
				gfx_fill(x, y, w, 3, c);
				x += w + 3;
			}
		}
		x += 8;
	}
}
static int vor_heard_has(const char *id)	// the ident in what the decoder wrote
{
	int n = (int)strlen(id);
	for (const char *s = an_heard.cw; *s; s++) { int k = 0; while (k < n && s[k] == id[k]) k++; if (k == n) return 1; }
	return 0;
}
static void vor_list_draw(ui_list_t *list, int sel)
{
	list_set(list, vor_nn, sel, vor_row);
	list->small = 1;
	list_draw(list, "VOR", "");
	int end = LIST_Y + list_visible(list) * list_row_height(list);
	gfx_fill(0, end + 4, SAFE_W, SAFE_H - (end + 4), C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, end + 8, ui_tr(TXT_VOR_TUNE_HINT), C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, end + 24, ui_tr(TXT_VOR_HORIZON_HINT), C_DIM, C_BG);
}
static void vor_page_draw(int full)
{
	char t[48], *p;
	vor_t v; int32_t la = 0, lo = 0;
	int have = vor_sel >= 0, pos = vor_pos(&la, &lo);
	if (have) vor_get(vor_sel, &v);
	if (full) {
		app_title(have ? v.id : ui_tr(TXT_VOR_IDENT_TITLE));
		gfx_round(CARD_X, 52, CARD_W, 196, 14, C_CARD, C_BG);
		gfx_fill(0, 250, SAFE_W, 60, C_BG);
		if (have) { gfx_text_c(&f_tiny, SAFE_W / 2, 262, ui_tr(TXT_VOR_NEXT_HINT), C_DIM, C_BG); gfx_text_c(&f_tiny, SAFE_W / 2, 278, ui_tr(TXT_REC_BACK_LIST), C_DIM, C_BG); }
		else { gfx_text_c(&f_tiny, SAFE_W / 2, 262, ui_tr(TXT_VOR_TUNE_HOME), C_DIM, C_BG); gfx_text_c(&f_tiny, SAFE_W / 2, 278, ui_tr(TXT_VOR_NO_POSITION), C_DIM, C_BG); }
		vor_seq = 0xFFFFFFFF;
	}
	uint32_t key = an_heard.seq * 4u + (uint32_t)rv.rx * 2u + (rv.hz != (have ? v.hz : rv.hz)) + (uint32_t)(la / 500 + lo / 500) * 131u;	// (redrawn only on a change)
	if (!full && key == vor_seq) return;
	vor_seq = key;
	gfx_fill(12, 56, 198, 188, C_CARD);
	int in = rv.hz >= 108000000 && rv.hz < 118000000;
	p = put_freq(t, rv.hz, 2); put_s(p, " MHz");
	gfx_text(&f_med, 16, 58, t, in ? C_TEXT : C_ORANGE, C_CARD);
	if (in) gfx_text_r(&f_small, 204, 62, rv.rx ? ui_tr(TXT_VOR_SIGNAL) : ui_tr(TXT_VOR_NO_SIGNAL), rv.rx ? C_GREEN : C_DIM, C_CARD);
	else gfx_text(&f_small, 16, 82, ui_tr(TXT_VOR_BAD_FREQ), C_ORANGE, C_CARD);
	if (have) { gfx_text(&f_small, 16, 82, v.id, C_ORANGE, C_CARD); vor_dits(16 + gfx_text_w(&f_small, v.id) + 10, 89, v.id, C_ORANGE); }
	gfx_text(&f_tiny, 16, 102, ui_tr(TXT_VOR_HEARD), C_DIM, C_CARD);
	int n = (int)strlen(an_heard.cw); const char *s = n > 12 ? an_heard.cw + n - 12 : an_heard.cw;
	gfx_text(&f_big, 16, 116, s[0] ? s : "-", C_CYAN, C_CARD);
	if (have) {
		const char *st; color_t c;
		if (vor_heard_has(v.id)) { st = ui_tr(TXT_VOR_MATCH); c = C_GREEN; }
		else if (n >= 4) { p = put_s(t, ui_tr(TXT_VOR_NOT_PREFIX)); p = put_s(p, v.id); put_s(p, ui_tr(TXT_VOR_OTHER_SUFFIX)); st = t; c = C_ORANGE; }
		else { st = rv.hz == v.hz ? ui_tr(TXT_VOR_WAIT_IDENT) : ui_tr(TXT_VOR_NOT_TUNED); c = C_DIM; }
		gfx_text(&f_small, 16, 150, st, c, C_CARD);
	}
	if (have && pos) {			// where you are from it: radial (magnetic, WMM at the VOR) and distance; the way to it
		uint32_t m = geo_metres_e5(la, lo, v.la, v.lo);
		double y = gps.have_time ? wmm_year(2000 + gps.year, gps.month, gps.day) : 2027.0;
		int from = geo_bearing_e5(v.la, v.lo, la, lo), d = (int)(wmm_declination(v.la / 1e5, v.lo / 1e5, 0, y) + (wmm_declination(v.la / 1e5, v.lo / 1e5, 0, y) < 0 ? -0.5 : 0.5));
		int rad = ((from - d) % 360 + 360) % 360;
		p = put_s(t, ui_tr(TXT_VOR_RADIAL_PREFIX)); p = put_u(p, (uint32_t)rad, 3, '0'); p = put_s(p, " M  "); put_dist10(p, (m + 50) / 100 > 99999 ? 99999 : (m + 50) / 100);
		gfx_text(&f_small, 16, 174, t, C_TEXT, C_CARD);
		p = put_s(t, ui_tr(TXT_VOR_TO_PREFIX)); p = put_u(p, (uint32_t)geo_bearing_e5(la, lo, v.la, v.lo), 3, '0'); put_s(p, ui_tr(TXT_VOR_GPS_SUFFIX));
		gfx_text(&f_tiny, 16, 196, t, C_DIM, C_CARD);
		int hk = vor_horizon_km(&v);
		p = put_s(t, (int)(m / 1000) > hk ? ui_tr(TXT_VOR_BEYOND_PREFIX) : ui_tr(TXT_VOR_OVER_PREFIX)); p = put_dist10(p, (uint32_t)hk * 10); put_s(p, ")");
		gfx_text(&f_tiny, 16, 214, t, (int)(m / 1000) > hk ? C_ORANGE : C_DIM, C_CARD);
	}
}
void vor_draw(ui_list_t *list)
{
	if (vor_page) { vor_page_draw(1); return; }
	vor_list_draw(list, list->selected < vor_nn ? list->selected : 0);
}
void vor_tick(ui_list_t *list, uint32_t ms)
{
	static uint32_t refresh_ms;
	if ((refresh_ms += ms) < 300) return;
	refresh_ms = 0;
	if (vor_page) vor_page_draw(0);
	else if (gps.fix && (gps.lat_e5 - vor_at_la > 2000 || vor_at_la - gps.lat_e5 > 2000 ||
	                     gps.lon_e5 - vor_at_lo > 2000 || vor_at_lo - gps.lon_e5 > 2000)) {
		int sel = list->selected;
		vor_find();
		vor_list_draw(list, sel < vor_nn ? sel : 0);
	}
}
static void vor_tune(int i)
{
	vor_t v; vor_get(i, &v);
	vor_sel = i; vor_page = 1;
	if (rv.hz != v.hz) { int was = vfo_clean(); radio_vfo(v.hz); vfo_clean_note(was); }
	an_clear();
	vor_page_draw(1);
}
void vor_open(void)		// the list; straight to a VOR's page when the radio is already on one near you
{
	an_clear(); radio_decoders(DEC_SIG);
	vor_find(); vor_page = 0; vor_sel = -1;
	if (!vor_nn) { vor_page = 1; return; }
	for (int k = 0; k < vor_nn; k++) { vor_t v; vor_get(vor_near[k], &v); if (v.hz == rv.hz) { vor_sel = vor_near[k]; vor_page = 1; return; } }
}
int vor_back(ui_list_t *list)		// Back on a VOR's page: the list (1); on the list: leave (0)
{
	if (!vor_page || !vor_nn) return 0;
	int sel = 0;
	for (int k = 0; k < vor_nn; k++) if (vor_near[k] == vor_sel) sel = k;
	vor_page = 0; vor_list_draw(list, sel);
	return 1;
}
void vor_leave(void) { radio_decoders(0); }

void vor_key(ui_list_t *list, int k)
{
	if (!vor_page) {
		if (k == K_OK && vor_nn) { vor_tune(vor_near[list->selected]); return; }
		list_key(list, k);
		return;
	}
	if (vor_sel < 0) return;
	if ((k == K_UP || k == K_DOWN) && vor_nn) {
		int at = 0; for (int i = 0; i < vor_nn; i++) if (vor_near[i] == vor_sel) at = i;
		at = (at + (k == K_DOWN ? 1 : vor_nn - 1)) % vor_nn; list->selected = at;
		vor_tune(vor_near[at]);
	}
	else if (k == K_OK) vor_tune(vor_sel);
	else if (k == K_HASH) { vor_t v; vor_get(vor_sel, &v); vor_leave(); nav_goto(2, v.id, v.la, v.lo); }
}

static struct {
	uint32_t last, same, refresh_ms;
} counter;

static void fcount_render(int full)
{
	char t[80], *p;
	if (full) {
		app_title(ui_tr(TXT_FCOUNT_TITLE));
		gfx_text_c(&f_tiny, SAFE_W / 2, 262, ui_tr(TXT_FCOUNT_HELP), C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 278, ui_tr(TXT_FCOUNT_EXPERIMENTAL), C_DIM, C_BG);
		gfx_round(CARD_X, 70, CARD_W, 120, 14, C_CARD, C_BG);
	}
	uint32_t raw0d = 0, raw0e = 0; int v = rf_counter_read(&raw0d, &raw0e);
	if (v > 0 && (uint32_t)v == counter.last) counter.same++; else counter.same = 0;
	if (v > 0) counter.last = (uint32_t)v;
	if (counter.last) { p = put_freq(t, counter.last * 10u, 4); put_s(p, " MHz"); } else put_s(t, ui_tr(TXT_FCOUNT_LISTENING));
	gfx_text_box(&f_big, CARD_X + 6, 96, CARD_W - 12, 40, (CARD_W - 12 - gfx_text_w(&f_big, t)) / 2, 4, t, counter.same >= 2 ? C_GREEN : C_DIM, C_CARD);
	p = put_s(t, "0D "); for (int i = 12; i >= 0; i -= 4) *p++ = "0123456789ABCDEF"[(raw0d >> i) & 15];
	p = put_s(p, "  0E "); for (int i = 12; i >= 0; i -= 4) *p++ = "0123456789ABCDEF"[(raw0e >> i) & 15]; *p = 0;
	gfx_text_box(&f_tiny, CARD_X + 6, 156, CARD_W - 12, 20, (CARD_W - 12 - gfx_text_w(&f_tiny, t)) / 2, 4, t, C_DIM, C_CARD);
}

void fcount_open(void)
{
	counter.last = 0;
	counter.same = 0;
	rf_counter(1);
}

void fcount_draw(void) { fcount_render(1); }
void fcount_leave(void) { rf_counter(0); }

void fcount_tick(uint32_t ms)
{
	if ((counter.refresh_ms += ms) < 250) return;
	counter.refresh_ms = 0;
	fcount_render(0);
}

void fcount_key(int key)
{
	if (key != K_OK || !counter.last) return;
	int was = vfo_clean();
	fcount_leave();
	radio_vfo(counter.last * 10u);
	ui_open_home();
	vfo_clean_note(was);
}
