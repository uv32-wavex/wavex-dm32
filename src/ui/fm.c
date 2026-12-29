// SPDX-License-Identifier: GPL-3.0-or-later
#include "fm.h"
#include "chrome.h"
#include "clock.h"
#include "draw.h"
#include "fonts.h"
#include "format.h"
#include "fmpre.h"
#include "gps.h"
#include "icons.h"
#include "mini.h"
#include "overlay.h"
#include "preferences.h"
#include "radio.h"
#include "rds.h"
#include "rf.h"
#include "route.h"
#include "settings.h"
#include "tick.h"
#include "ui.h"
#include "language.h"

static struct {
	int playing, rssi, stereo, chip;
	uint32_t khz;
	char digits[5];
	int digit_count, presets, preset_selection;
	uint8_t from_key;
} fm = { .khz = 100000, .chip = -1 };

// ---- broadcast FM (SK2 anywhere) ----
#define FM_BOX_X (CARD_X + 6)		// the card's lines: each one a box painted whole (the panel has no frame buffer:
#define FM_BOX_W (CARD_W - 12)		// a part cleared and drawn again blinks), the card itself only on a fresh screen
// EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): the programme type's name (RDS in Regions 1 and 3, RBDS in the
// Americas), as a receiver's 8-letter display shows it
static const char *pty_name(int t)
{
	static const ui_text_id_t eu[32] = {
		TXT_UI_EMPTY, TXT_FM_PTY_EU_1, TXT_FM_PTY_EU_2, TXT_FM_PTY_EU_3, TXT_FM_PTY_EU_4, TXT_FM_PTY_EU_5,
		TXT_FM_PTY_EU_6, TXT_FM_PTY_EU_7, TXT_FM_PTY_EU_8, TXT_FM_PTY_EU_9, TXT_FM_PTY_EU_10, TXT_FM_PTY_EU_11,
		TXT_FM_PTY_EU_12, TXT_FM_PTY_EU_13, TXT_FM_PTY_EU_14, TXT_FM_PTY_EU_15, TXT_FM_PTY_EU_16, TXT_FM_PTY_EU_17,
		TXT_FM_PTY_EU_18, TXT_FM_PTY_EU_19, TXT_FM_PTY_EU_20, TXT_FM_PTY_EU_21, TXT_FM_PTY_EU_22, TXT_FM_PTY_EU_23,
		TXT_FM_PTY_EU_24, TXT_FM_PTY_EU_25, TXT_FM_PTY_EU_26, TXT_FM_PTY_EU_27, TXT_FM_PTY_EU_28, TXT_FM_PTY_EU_29,
		TXT_FM_PTY_EU_30, TXT_FM_PTY_EU_31 };
	static const ui_text_id_t us[32] = {
		TXT_UI_EMPTY, TXT_FM_PTY_US_1, TXT_FM_PTY_US_2, TXT_FM_PTY_US_3, TXT_FM_PTY_US_4, TXT_FM_PTY_US_5,
		TXT_FM_PTY_US_6, TXT_FM_PTY_US_7, TXT_FM_PTY_US_8, TXT_FM_PTY_US_9, TXT_FM_PTY_US_10, TXT_FM_PTY_US_11,
		TXT_FM_PTY_US_12, TXT_FM_PTY_US_13, TXT_FM_PTY_US_14, TXT_FM_PTY_US_15, TXT_FM_PTY_US_16, TXT_FM_PTY_US_17,
		TXT_FM_PTY_US_18, TXT_FM_PTY_US_19, TXT_FM_PTY_US_20, TXT_FM_PTY_US_21, TXT_FM_PTY_US_22, TXT_FM_PTY_US_23,
		TXT_UI_EMPTY, TXT_UI_EMPTY, TXT_UI_EMPTY, TXT_UI_EMPTY, TXT_UI_EMPTY, TXT_FM_PTY_US_29,
		TXT_FM_PTY_US_30, TXT_FM_PTY_US_31 };
	return t < 0 || t > 31 ? "" : ui_tr(ui_region() == 2 ? us[t] : eu[t]);
}
// RDS: the call letters (from the PI code, the first thing a station sends) big, then its name and text; only this
// part is drawn again as the pieces come in
static void fm_draw_rds(void)
{
	const char *ps, *rt, *call = bcast_call();
	char a[80], b[80], *p;
	bcast_rds(&ps, &rt);
	if (ui_setting(SET_TZ)->v > 7) call = "";	// 1.3: call letters come out of the PI code only in the US (its time zones)
	char pst[9]; int n = 0; for (int i = 0; i < 8 && ps[i]; i++) pst[n++] = ps[i]; while (n && pst[n - 1] == ' ') n--; pst[n] = 0;
	const char *pss = pst; while (*pss == ' ') pss++;
	a[0] = b[0] = 0;
	if (fm.playing) {
		if (call[0] && pss[0] && !memcmp(pss, call, strlen(call))) put_s(a, pss);	// the name already starts with the letters
		else if (call[0]) { p = put_s(a, call); if (pss[0]) { p = put_s(p, "  "); put_s(p, pss); } }
		else put_s(a, pss);
		char ar[33], ti[33];		// EA7JRS: RT+ gives the artist and the title: shown as such
		if (rds_rtplus(4, ar, sizeof ar) && rds_rtplus(1, ti, sizeof ti)) { p = put_s(b, ar); p = put_s(p, " - "); put_s(p, ti); b[47] = 0; }
		else { strncpy(b, rt, 47); b[47] = 0; }
		n = (int)strlen(b); while (n && b[n - 1] == ' ') b[--n] = 0;
	}
	// each line in its own box, painted once (no clear first: the panel has no frame buffer, a cleared line blinks)
	const font_t *f1 = &f_med; int y1 = 1; color_t c1 = C_TEXT;
	if (a[0]) { if (gfx_text_w(&f_med, a) > FM_BOX_W) { f1 = &f_small; y1 = 4; fit_dots(f1, a, FM_BOX_W); } }
	else if (fm.playing) {	// 1.5: how much RDS the chip hears here, so a station with none can be told from a weak one
		uint16_t g = 0, c = 0; bcast_rds_counts(&g, &c);
		if (!g) put_s(a, ui_tr(TXT_FM_RDS_EMPTY));
		else { p = put_s(a, ui_tr(TXT_FM_RDS_WAIT)); p = put_u(p, g, 1, ' '); p = put_s(p, ui_tr(TXT_FM_RDS_HEARD)); p = put_u(p, c, 1, ' '); put_s(p, ui_tr(TXT_FM_RDS_USABLE)); }
		f1 = &f_tiny; y1 = 6; c1 = C_SEP; fit_dots(f1, a, FM_BOX_W);
	}
	fit_dots(&f_tiny, b, FM_BOX_W);
	gfx_text_box(f1, FM_BOX_X, 196, FM_BOX_W, 24, (FM_BOX_W - gfx_text_w(f1, a)) / 2, y1, a, c1, C_CARD);
	gfx_text_box(&f_tiny, FM_BOX_X, 220, FM_BOX_W, 20, (FM_BOX_W - gfx_text_w(&f_tiny, b)) / 2, 4, b, C_DIM, C_CARD);
}
void fm_draw_part(int full)
{
	char t[80], *p;
	if (full) {
		if (!ui_app_repainting()) {	// (over itself: the title and the tile are there already)
			app_title(ui_tr(TXT_VAL_FM_RADIO));
			gfx_round(83, 58, 54, 54, 14, C_PINK, C_BG);
			gfx_icon(95, 70, icons[IC_FM], ICON_SIZE, C_WHITE, C_PINK);
		}
		// the keys, each line a box painted whole (a redraw over itself, after a toast or the presets, doesn't blink)
		static const ui_text_id_t keys[2][3] = { { TXT_FM_KEYS_SEEK, TXT_FM_KEYS_ENTRY, TXT_FM_KEYS_PRESET },
							{ TXT_FM_PRESET_SELECT, TXT_FM_PRESET_CLOSE, TXT_UI_EMPTY } };	// (1.7: the keys named one way)
		for (int i = 0; i < 3; i++) { const char *s = ui_tr(keys[fm.presets != 0][i]); gfx_text_box(&f_tiny, 0, 252 + 16 * i, SAFE_W, 16, (SAFE_W - gfx_text_w(&f_tiny, s)) / 2, 2, s, C_DIM, C_BG); }
		gfx_fill(0, 300, SAFE_W, SAFE_H - 300, C_BG);	// (the toast's place, below them)
	}
	int n = fm.presets ? fmp_count(saved.x + FMP_AT) : 0;
	// the card itself only on a fresh screen; inside it, every layout paints the whole of 126-240 in boxes, so going
	// from one to the other (the station, the presets) doesn't blink either
	if (full && !ui_app_repainting()) gfx_round(CARD_X, 120, CARD_W, 124, 14, C_CARD, C_BG);
	if (fm.presets && !n) { gfx_text_box(&f_small, FM_BOX_X, 126, FM_BOX_W, 114, (FM_BOX_W - gfx_text_w(&f_small, ui_tr(TXT_FM_PRESET_EMPTY))) / 2, 44, ui_tr(TXT_FM_PRESET_EMPTY), C_DIM, C_CARD); return; }
	if (fm.presets) {	// the presets, two columns of four: a row of the two in one box (a slot past the last one: blank)
		char c2[2][16];
		for (int r = 0; r < 4; r++) {
			gfx_item_t it[2]; int ni = 0;
			for (int col = 0; col < 2; col++) {
				int i = col * 4 + r;
				if (i >= n) continue;
				int f = fmp_get(saved.x + FMP_AT, i);
				p = put_u(c2[col], (uint32_t)(i + 1), 1, ' '); p = put_s(p, "  "); p = put_u(p, (uint32_t)f / 10, 1, ' '); *p++ = '.'; p = put_u(p, (uint32_t)f % 10, 1, '0'); *p = 0;
				it[ni++] = (gfx_item_t){ &f_small, (int16_t)(CARD_X + 14 + col * 110), (int16_t)(129 + r * 24), i == fm.preset_selection ? C_ORANGE : (uint32_t)f * 100 == fm.khz ? C_GREEN : C_TEXT, c2[col] };
			}
			gfx_text_panel(FM_BOX_X, 126 + r * 24, FM_BOX_W, 24, C_CARD, it, ni);
		}
		gfx_text_box(&f_tiny, FM_BOX_X, 222, FM_BOX_W, 18, 0, 0, "", C_DIM, C_CARD);
		return;
	}
	if (fm.chip == 0) {
		gfx_item_t it[2] = { { &f_small, (int16_t)(SAFE_W / 2 - gfx_text_w(&f_small, ui_tr(TXT_FM_CHIP_ERROR)) / 2), 150, C_ORANGE, ui_tr(TXT_FM_CHIP_ERROR) },
				     { &f_tiny, (int16_t)(SAFE_W / 2 - gfx_text_w(&f_tiny, ui_tr(TXT_FM_CHIP_HELP)) / 2), 176, C_DIM, ui_tr(TXT_FM_CHIP_HELP) } };
		gfx_text_panel(FM_BOX_X, 126, FM_BOX_W, 114, C_CARD, it, 2);
		return;
	}
	if (fm.digit_count) {	// typing: the digits so far, the decimal point before the last one
		int want = fm.digits[0] == '1' ? 4 : 3;	// the places still to type show as dashes
		p = t;
		for (int i = 0; i < want; i++) { if (i == want - 1) *p++ = '.'; *p++ = i < fm.digit_count ? fm.digits[i] : '-'; }
		*p = 0;
	} else { p = put_u(t, fm.khz / 1000, 1, ' '); *p++ = '.'; p = put_u(p, (fm.khz % 1000) / 100, 1, '0'); }
	int w = gfx_text_w(&f_freq, t), x0 = (SAFE_W - w - 40) / 2;
	{	// the frequency and "MHz" in one box, painted once (PR #162); "MHz" on the digits' baseline (1.7 UI pass)
		gfx_item_t it[2] = { { &f_freq, (int16_t)x0, 130, fm.digit_count ? C_ORANGE : fm.playing ? C_TEXT : C_DIM, t }, { &f_small, (int16_t)(x0 + w + 6), 148, C_DIM, "MHz" } };
		gfx_text_panel(FM_BOX_X, 126, FM_BOX_W, 48, C_CARD, it, 2);
	}
	if (fm.playing) {
		p = put_s(t, fm.stereo ? ui_tr(TXT_FM_STEREO_SIGNAL) : ui_tr(TXT_FM_MONO_SIGNAL));
		p = put_u(p, (uint32_t)fm.rssi, 1, ' ');
		if (bcast_pi()) {		// 1.3: the station's PI code (GitHub #34)
			static const char hx[] = "0123456789ABCDEF"; uint16_t pi = bcast_pi();
			p = put_s(t, fm.stereo ? ui_tr(TXT_FM_STEREO) : ui_tr(TXT_FM_MONO)); p = put_u(p, (uint32_t)fm.rssi, 1, ' '); p = put_s(p, "  ");
			for (int k = 12; k >= 0; k -= 4) *p++ = hx[(pi >> k) & 15];
			*p = 0;
			const char *pn = pty_name(rds_pty());	// EA7JRS: the programme type, and TP / TA
			if (pn[0]) { p = put_s(p, "  "); p = put_s(p, pn); }
			if (rds_ta()) put_s(p, "  TA"); else if (rds_tp()) put_s(p, "  TP");
		}
	} else put_s(t, ui_tr(TXT_VAL_OFF));
	{	// (EA7JRS, PR #122: with the programme type and TP / TA the line can be long: the small size then; orange in traffic news)
		const font_t *fs = gfx_text_w(&f_small, t) <= FM_BOX_W ? &f_small : &f_tiny; color_t fc = fm.playing ? (rds_ta() ? C_ORANGE : C_GREEN) : C_DIM;
		fit_dots(fs, t, FM_BOX_W);
		gfx_text_box(fs, FM_BOX_X, 174, FM_BOX_W, 22, (FM_BOX_W - gfx_text_w(fs, t)) / 2, fs == &f_small ? 2 : 5, t, fc, C_CARD);
	}
	fm_draw_rds();
}
void fm_redraw(void) { ui_repaint_app(fm_draw_part); }	// the whole screen, over itself
void fm_toggle(void)
{
	if (fm.playing) { bcast_off(); fm.playing = 0; radio_hold(0); }
	else {
		radio_hold(1);
		{ int r = ui_region(); bcast_deemph50(r == 1 || r == 3); }	// EA7JRS: 50 us outside the Americas (1.7: 75 us as before while the region is not known)
		fm.playing = bcast_on(fm.khz);
		fm.chip = fm.playing;
		if (!fm.playing) radio_hold(0);
	}
	if (ui_is_app(A_FM)) fm_draw_part(0);
	else if (ui_screen_current() == S_HOME) { ui_home_update_name(); if (!fm.playing && fm.chip == 0) ui_toast(ui_tr(TXT_FM_CHIP_TOAST)); }
	else ui_toast(fm.playing ? ui_tr(TXT_FM_ON) : ui_tr(TXT_FM_OFF));
}

// EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): what RDS brings besides the name and text, while the FM radio plays:
// - the clock time (CT, once a minute): the radio's clock when no GPS time is there (Clock shows "From FM radio");
// - traffic: a note when the station's TA comes on, or another network's (EON) with its frequency;
// - alternative frequencies (AF): with the signal weak for 4 s, each AF is tried in turn (60 ms each) and the radio
//   moves to the best if it is 8 or more stronger, then checks the PI there (back if it is another station); at
//   most once every 20 s, as a car radio does
static uint8_t fm_af_st, fm_af_i, fm_af_n; static int fm_af_best, fm_af_bi, fm_af_from_rssi; static uint32_t fm_af_ms, fm_af_low, fm_af_last, fm_af_khz[RDS_NAF], fm_af_home;	// (fm_af_last: from 0, the first try after 20 s)
static void fm_rds_tick(uint32_t ms)
{
	{ int y, mo, d, h, mi, off; if (rds_ct(&y, &mo, &d, &h, &mi, &off) && gps_set_time(GPS_TIME_RDS, y, mo, d, h, mi, 0)) { (void)off; ui_time_sync(); } }
	static int ta_was;
	int ta = rds_ta();
	if (ta && !ta_was) toast_c(ui_tr(TXT_FM_TRAFFIC_NEWS), C_ORANGE);
	ta_was = ta;
	// Programme type 31, Alarm (EN 50067 annex F): an emergency announcement is on the air: said once (EA7JRS)
	{ static uint8_t al_was; uint8_t al = (uint8_t)(rds_pty() == 31); if (al && !al_was) toast_c(ui_tr(TXT_FM_ALARM), C_RED); al_was = al; }
	{ int i = rds_on_traffic(); const rds_on_t *o = rds_on(i);
	  if (o) { char t[40], *p = put_s(t, ui_tr(TXT_FM_TRAFFIC_PREFIX)); for (int k = 0; k < 8 && o->ps[k] != ' '; k++) *p++ = o->ps[k];
	    uint8_t f = o->mapped ? o->mapped : o->af;
	    if (f) { uint32_t kz = 87500u + f * 100u; p = put_s(p, " "); p = put_u(p, kz / 1000, 1, ' '); *p++ = '.'; p = put_u(p, kz % 1000 / 100, 1, '0'); }
	    *p = 0; toast_c(t, C_ORANGE); } }
	fm_af_last += ms;
	if (fm_af_st == 0) {			// listening: is it weak?
		if (fm.rssi && fm.rssi < 25 && rds_pi()) fm_af_low += ms; else fm_af_low = 0;
		if (fm_af_low < 4000 || fm_af_last < 20000) return;
		fm_af_n = (uint8_t)rds_af(fm_af_khz, RDS_NAF);
		if (!fm_af_n) { fm_af_last = 0; return; }
		fm_af_home = fm.khz; fm_af_from_rssi = fm.rssi; fm_af_best = -1; fm_af_i = 0; fm_af_st = 1; fm_af_ms = 0;
		bcast_af_tune(fm_af_khz[0]); return;
	}
	if (fm.khz != fm_af_home) { fm_af_st = 0; fm_af_last = 0; return; }	// tuned by hand meanwhile
	fm_af_ms += ms;
	if (fm_af_st == 1) {			// trying each: its level after 60 ms
		if (fm_af_ms < 60) return;
		int r = bcast_rssi(); if (r > fm_af_best && fm_af_khz[fm_af_i] != fm_af_home) { fm_af_best = r; fm_af_bi = fm_af_i; }
		fm_af_ms = 0;
		if (++fm_af_i < fm_af_n) { bcast_af_tune(fm_af_khz[fm_af_i]); return; }
		if (fm_af_best >= fm_af_from_rssi + 8) { bcast_af_tune(fm_af_khz[fm_af_bi]); fm_af_st = 2; return; }
		bcast_af_tune(fm_af_home); fm_af_st = 0; fm_af_last = 0; fm_af_low = 0; return;
	}
	if (fm_af_st == 2) {			// on the best: the same PI within 2 s, else back
		uint16_t pn = rds_pi_now();
		if (pn && pn == rds_pi()) {
			fm.khz = fm_af_khz[fm_af_bi]; saved.fm_khz = fm.khz; settings_dirty();
			char t[24], *p = put_s(t, "AF "); p = put_u(p, fm.khz / 1000, 1, ' '); *p++ = '.'; *put_u(p, fm.khz % 1000 / 100, 1, '0') = 0; ui_toast(t);
			if (ui_is_app(A_FM)) fm_draw_part(0);
		} else if (fm_af_ms < 2000 && !(pn && pn != rds_pi())) return;
		else bcast_af_tune(fm_af_home);
		fm_af_st = 0; fm_af_last = 0; fm_af_low = 0;
	}
}

// The FM button (SK2, below PTT): a full switch, not a toggle in the background. Off: open the FM radio screen and
// play. On: stop and go back to the home screen.

void fm_button(void)
{
	if (!fm.playing) {
		open_app(A_FM);
		fm.from_key = 1;
		fm_toggle();
		if (!fm.playing) fm_draw_part(1);	// the chip didn't answer: the screen says so
	} else {
		fm_toggle();
		fm.from_key = 0;
		ui_open_home();
	}
}


int fm_back(void)
{
	if (fm.presets) { fm.presets = 0; fm_redraw(); return 1; }
	if (fm.digit_count) { fm.digit_count = 0; fm_draw_part(0); return 1; }
	if (fm.from_key) { fm.from_key = 0; ui_open_home(); return 1; }
	return 0;
}

void fm_key(int k)
{
	if (k >= K_0 && k <= K_9 && !fm.presets) {
		if (fm.digit_count < 4) fm.digits[fm.digit_count++] = (char)('0' + k - K_0);
		int want = fm.digits[0] == '1' ? 4 : 3;		// 101.1 has four digits, 99.9 three
		if (fm.digit_count < want) { fm_draw_part(0); return; }
		k = K_HASH;				// complete: tune it
	}
	if (fm.digit_count && (k == K_HASH || k == K_OK)) {
		uint32_t v = 0; for (int i = 0; i < fm.digit_count; i++) v = v * 10 + (uint32_t)(fm.digits[i] - '0');
		fm.digit_count = 0;
		v *= 100;					// tenths of a MHz to kHz
		if (v >= 65000 && v <= 108000) {
			fm.khz = v;
			if (!fm.playing) fm_toggle(); else bcast_tune(fm.khz);
			saved.fm_khz = fm.khz; settings_dirty();
		} else ui_toast(ui_tr(TXT_FM_RANGE));
		fm_draw_part(0);
		return;
	}
	if (fm.digit_count && k == K_STAR) { fm.digit_count--; fm_draw_part(0); return; }	// *: delete a digit
	if (fm.presets) {	// the presets: Up/Down pick, OK or a digit tunes, * deletes, Back closes
		int n = fmp_count(saved.x + FMP_AT);
		if (k >= K_1 && k <= K_9 + 0 && k - K_1 < n) fm.preset_selection = k - K_1, k = K_OK;
		if (k == K_UP || k == K_DOWN) { if (n) fm.preset_selection = (fm.preset_selection + (k == K_UP ? n - 1 : 1)) % n; }
		else if (k == K_STAR && n) { fmp_del(saved.x + FMP_AT, fm.preset_selection); if (fm.preset_selection && fm.preset_selection >= n - 1) fm.preset_selection--; settings_dirty(); }
		else if (k == K_OK && n) {
			fm.khz = (uint32_t)fmp_get(saved.x + FMP_AT, fm.preset_selection) * 100; fm.presets = 0;
			if (!fm.playing) fm_toggle(); else bcast_tune(fm.khz);
			saved.fm_khz = fm.khz; settings_dirty(); fm_redraw(); return;
		}
		fm_draw_part(0); return;
	}
	if (k == K_STAR) { fm.presets = 1; fm.preset_selection = 0; fm_redraw(); return; }
	if (k == K_HASH) {
		int r = fmp_add(saved.x + FMP_AT, fm.khz);
		if (r > 0) settings_dirty();
		ui_toast(r > 0 ? ui_tr(TXT_FM_PRESET_SAVED) : r < 0 ? ui_tr(TXT_FM_ALREADY_PRESET) : ui_tr(TXT_FM_PRESET_FULL));
		return;
	}
	if (k == K_OK) { fm_toggle(); return; }
	if (fm.playing && (k == K_UP || k == K_DOWN)) bcast_seek(k == K_UP);
	if (k == K_P1 || k == K_P2) {
		fm.khz = k == K_P2 ? fm.khz + 100 : fm.khz - 100;
		if (fm.khz > 108000) fm.khz = 65000;		// 65-108 MHz (65-76: the old OIRT band, 76-88: Japan)
		if (fm.khz < 65000) fm.khz = 108000;
		bcast_tune(fm.khz);
	}
	saved.fm_khz = fm.khz; settings_dirty();
	fm_draw_part(0);
}

void ui_tick_fm_rds(uint32_t ms)
{
	if (fm.playing) {	// RDS every 10 ms: no group missed (11 a second). EA7JRS: on any screen (the clock time, AF, traffic)
		const char *ps, *rt; static uint32_t rc; int nw = bcast_rds(&ps, &rt);
		rc += ms;
		if (ui_is_app(A_FM) && !fm.digit_count && !fm.presets) {
			if (nw) { fm_draw_part(0); rc = 0; }
			else if (rc >= 1000 && !ps[0]) { rc = 0; fm_draw_rds(); }	// 1.5: with no name yet, the count once a second
		}
		fm_rds_tick(ms);
	}
}

void fm_status_refresh(void)
{
	if (fm.playing) {
		uint32_t khz; int done;
		if (bcast_status(&khz, &fm.rssi, &fm.stereo, &done)) { if (done) fm.khz = khz; }
		if (ui_is_app(A_FM)) fm_draw_part(0);
	}
}

void fm_init(void)
{
	fm.khz = saved.fm_khz >= 65000 && saved.fm_khz <= 108000 ? saved.fm_khz : 100000;
}

void fm_reset_view(void) { fm.from_key = 0; fm.presets = 0; }
int fm_playing(void) { return fm.playing; }
int fm_chip_status(void) { return fm.chip; }
