// SPDX-License-Identifier: GPL-3.0-or-later
#include "radio_views.h"
#include "call_view.h"
#include "chans.h"
#include "chrome.h"
#include "draw.h"
#include "fonts.h"
#include "format.h"
#include "gps.h"
#include "home.h"
#include "icons.h"
#include "list.h"
#include "mini.h"
#include "navigation.h"
#include "preferences.h"
#include "radio.h"
#include "rf.h"
#include "route.h"
#include "settings.h"
#include "ui.h"
#include "language.h"

// ---- key test ----

static const char *const key_names[K_COUNT] = { "", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "*", "#",
	"OK", "", "", "", "P1", "P2", "SK1", "SK2", "PTT" };
static uint32_t keys_seen;
static int key_now;
void keytest_draw(void)
{
	app_title(ui_tr(TXT_KEYTEST_TITLE));
	for (int k = 1; k < K_COUNT; k++) {
		int i = k - 1, x = 8 + (i % 4) * 52, y = 54 + (i / 4) * 36;
		color_t c = k == key_now ? C_GREEN : (keys_seen >> k) & 1 ? C_BLUE : C_CARD;
		gfx_round(x, y, 48, 31, 10, c, C_BG);
		gfx_text_c(&f_small, x + 24, y + 7, k == K_BACK ? ui_tr(TXT_UI_BACK_KEY) : k == K_UP ? ui_tr(TXT_KEYTEST_UP) : k == K_DOWN ? ui_tr(TXT_KEYTEST_DOWN) : key_names[k], C_TEXT, c);
	}
	gfx_text_c(&f_tiny, SAFE_W / 2, 284, ui_tr(TXT_KEYTEST_HINT), C_DIM, C_BG);
}


void keytest_raw(int k)
{
	if (k != key_now) { key_now = k; if (k) keys_seen |= 1u << k; keytest_draw(); }
}

void keytest_key(int k)
{
	static uint32_t back_count;
	if (k == K_BACK && ++back_count >= 3) { back_count = 0; open_app(A_TOOLS); }
	else if (k != K_BACK) back_count = 0;
	return;
}
// ---- scan ----
void scan_draw_part(int full)
{
	char t[80], *p;
	if (full) {
		app_title(ui_tr(TXT_VAL_SCAN));
		gfx_round(83, 58, 54, 54, 14, C_RED, C_BG);
		gfx_icon(95, 70, icons[IC_SCAN], ICON_SIZE, C_WHITE, C_RED);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, ui_tr(TXT_SCAN_KEYS), C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, ui_tr(TXT_SCAN_HOME_KEYS), C_DIM, C_BG);
	}
	gfx_round(CARD_X, 124, CARD_W, 130, 14, C_CARD, C_BG);
	if (radio_is_vfo()) { p = put_s(t, ui_tr(TXT_SCAN_VFO_PREFIX)); p = put_s(p, ui_setting_value(SET_STEP, ui_setting(SET_STEP)->v)); put_s(p, ui_tr(TXT_SCAN_STEP_SUFFIX)); }
	else { p = put_s(t, ui_tr(TXT_UI_ZONE_PREFIX)); const char *name = ui_zone_name(radio_zone()); int n = utf8_prefix_len(name, 14); memcpy(p, name, (size_t)n); p[n] = 0; }
	gfx_text(&f_small, 16, 132, t, C_DIM, C_CARD);
	gfx_text(&f_med, 16, 156, rv.name, C_TEXT, C_CARD);
	put_freq(t, rv.hz, 4);
	gfx_text(&f_big, 16, 182, t, rv.rx ? C_GREEN : C_TEXT, C_CARD);
	p = put_s(t, radio_scanning() ? (rv.rx ? ui_tr(TXT_SCAN_SIGNAL_STOP) : ui_tr(TXT_SCAN_RUNNING)) : ui_tr(TXT_SCAN_IDLE));
	gfx_text(&f_small, 16, 222, t, radio_scanning() ? (rv.rx ? C_GREEN : C_ORANGE) : C_DIM, C_CARD);
}


// The mode button (SK1, the first below PTT): Channel -> VFO FM -> SSB -> P25 -> DMR -> NXDN -> NXDN96 -> YSF -> M17 ->
// D-STAR -> dPMR -> Channel (1.1.3: the whole 1.1.1 cycle again; 1.1.2 had cut it to four modes).
// Each step keeps the frequency; the VFO's mode is Settings > Mode, so it is saved like any setting.
// ---- 1.1.2: sides A and B, as on the UV-32. * swaps them; each side keeps its own channel or VFO (frequency and
// mode). The side not in use shows in the small card on the home screen and is the one dual watch looks at.
// Kept in saved.x[140..150]: [140] 0xB1 when set, [141] 1 = VFO, [142] zone, [143..144] channel, [145..148] VFO Hz,
// [149] VFO mode, [150] bit 0: B in use; bits 1-4 (1.8, #241): the other side's default squelch + 1 (0: not set yet)
static int other_sq(void) { unsigned v = xbits(150, 1, 4); return v >= 1 && v <= 10 ? (int)v - 1 : ui_setting(SET_SQ)->v; }
static void side_show_other(void)	// the other side's frequency and name to the home card and dual watch
{
	radio_set_b_squelch(other_sq());
	if (saved.x[140] != 0xB1) return;
	uint32_t hz; memcpy(&hz, &saved.x[145], 4);
	int z = saved.x[142], i = saved.x[143] | saved.x[144] << 8;
	if (saved.x[141] && !hz) return;
	radio_set_b_side(saved.x[141], z, i, hz, saved.x[149]);	// (its whole state, for dual watch: radio.c)
}
static void ab_swap(void)
{
	if (rv.scan) radio_scan(0);
	// what this side is on now
	uint8_t was_vfo = (uint8_t)radio_is_vfo(), was_z = (uint8_t)radio_zone(), was_mode = (uint8_t)ui_setting(SET_MODE)->v;
	int was_i = radio_index(), was_sq = ui_setting(SET_SQ)->v; uint32_t was_hz = rv.hz;
	// the other side (first time: the dual watch channel, so B starts somewhere useful)
	int vfo, z, i, mode; uint32_t hz;
	if (saved.x[140] == 0xB1) { vfo = saved.x[141]; z = saved.x[142]; i = saved.x[143] | saved.x[144] << 8; memcpy(&hz, &saved.x[145], 4); mode = saved.x[149]; }
	else { vfo = 0; z = 0; i = saved.b_idx < 40 ? saved.b_idx : 11; hz = 0; mode = 0; }
	ui_setting(SET_SQ)->v = (uint8_t)other_sq(); settings_apply(SET_SQ);	// 1.8: each side its own squelch
	if (vfo || z >= zone_count() || i >= zone_len(z)) {
		if (!hz) hz = rv.hz;
		ui_setting(SET_MODE)->v = mode <= 10 ? mode : 0; settings_apply(SET_MODE);
		radio_vfo(hz);
	} else {
		radio_select(z, i);
	}
	saved.x[140] = 0xB1; saved.x[141] = was_vfo; saved.x[142] = was_z;
	saved.x[143] = (uint8_t)was_i; saved.x[144] = (uint8_t)(was_i >> 8); memcpy(&saved.x[145], &was_hz, 4); saved.x[149] = was_mode;
	saved.x[150] ^= 1; xbits_set(150, 1, 4, (uint32_t)was_sq + 1u);
	settings_dirty();
	side_show_other();
	ui_open_home();
	ui_toast(side_b_now() ? ui_tr(TXT_DUAL_SWAP_B) : ui_tr(TXT_DUAL_SWAP_A));
}
// * on the home screen: a press swaps A and B (on release), a hold (0.8 s) is the monitor, as before
static int star_wait, star_fired;
void dual_star_tick(uint32_t ms, int held_key)
{
	static uint32_t t;
	if (!star_wait) { t = 0; return; }
	if (ui_screen_current() != S_HOME) { star_wait = 0; return; }
	if (held_key == K_STAR) {
		if (!star_fired && (t += ms) >= 800) { star_fired = 1; radio_monitor(!radio_monitoring()); home_pills(); }
		return;
	}
	star_wait = 0;
	if (!star_fired) ab_swap();
}

// ---- dual watch ----
// 1.3 (GitHub #30): the side watched is the home screen's other side (the one * swaps to: any channel of any zone, or
// a VFO frequency), where the app had a WaveX zone channel of its own. Up / Down step it through its zone, P1 / P2
// through the zones. Dual watch stays on over power-off (saved.x[136]).
static int dual_b = 11;		// WaveX zone index for the other side until one has been chosen (GMRS 1)
static void other_get(int *vfo, int *z, int *i, uint32_t *hz)
{
	if (saved.x[140] == 0xB1) { *vfo = saved.x[141]; *z = saved.x[142]; *i = saved.x[143] | saved.x[144] << 8; memcpy(hz, &saved.x[145], 4); }
	else { *vfo = 0; *z = 0; *i = dual_b; *hz = 0; }
	if (!*vfo && (*z >= zone_count() || *i >= zone_len(*z))) { *z = 0; *i = dual_b; }	// (a zone or channel that has gone)
}
static void other_put(int vfo, int z, int i, uint32_t hz)
{
	if (saved.x[140] != 0xB1) { saved.x[149] = 0; saved.x[150] &= (uint8_t)~1u; }	// the first other side: this side is A
	if (!vfo) hz = zone_chan(z, i)->rx;
	saved.x[140] = 0xB1; saved.x[141] = (uint8_t)(vfo != 0); saved.x[142] = (uint8_t)z;
	saved.x[143] = (uint8_t)i; saved.x[144] = (uint8_t)(i >> 8); memcpy(&saved.x[145], &hz, 4);
	if (!vfo && z == 0) { dual_b = i; saved.b_idx = (uint8_t)i; }
	settings_dirty();
	side_show_other();
}
void dual_set(int on) { radio_dual(on); saved.x[136] = (uint8_t)(on != 0); settings_dirty(); }
// a line for a panel: the medium type when it fits in w, else the small one 3 px lower, cut with ".." (as text_fit)
static gfx_item_t fit_line(const font_t *f, int x, int y, char *s, int w, color_t fg)
{
	if (f == &f_med && gfx_text_w(f, s) > w) { f = &f_small; y += 3; }
	fit_dots(f, s, w);
	return (gfx_item_t){ f, (int16_t)x, (int16_t)y, fg, s };
}
static void dual_part(void)		// the card and the on / off line, each painted whole (no clear first: no blink)
{
	char t1[80], t2[80], t3[80], *p;
	int vfo, z, i; uint32_t hz;
	other_get(&vfo, &z, &i, &hz);
	int b = side_b_now();		// this side is B (the other one is A)
	p = put_s(t1, rv.name); p = put_s(p, "  "); put_freq(p, rv.hz, 3);
	p = put_s(t2, b ? ui_tr(TXT_DUAL_SIDE_A_PREFIX) : ui_tr(TXT_DUAL_SIDE_B_PREFIX)); put_s(p, vfo ? "VFO" : ui_zone_name(z));
	if (vfo) { p = put_freq(t3, hz, 4); put_s(p, " MHz"); }
	else { const chan_t *c = zone_chan(z, i); p = put_s(t3, c->name); p = put_s(p, "  "); put_freq(p, c->rx, 3); }
	gfx_item_t it[4] = { { &f_small, 16, 122, C_DIM, b ? ui_tr(TXT_DUAL_THIS_B) : ui_tr(TXT_DUAL_THIS_A) },
			     fit_line(&f_med, 16, 140, t1, 184, C_TEXT), fit_line(&f_small, 16, 174, t2, 184, C_TEAL), fit_line(&f_med, 16, 192, t3, 184, C_TEXT) };
	gfx_text_panel(CARD_X + 6, 120, CARD_W - 12, 116, C_CARD, it, 4);
	const char *s = radio_dual_on() ? ui_tr(TXT_DUAL_ENABLED) : ui_tr(TXT_DUAL_DISABLED);
	gfx_text_box(&f_med, 0, 244, SAFE_W, 28, (SAFE_W - gfx_text_w(&f_med, s)) / 2, 2, s, radio_dual_on() ? C_GREEN : C_DIM, C_BG);
}
void dual_draw(void)
{
	app_title(ui_tr(TXT_VAL_DUAL_WATCH));
	gfx_round(83, 54, 54, 54, 14, C_ORANGE, C_BG);
	gfx_icon(95, 66, icons[IC_DUAL], ICON_SIZE, C_WHITE, C_ORANGE);
	gfx_round(CARD_X, 116, CARD_W, 124, 14, C_CARD, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 274, ui_tr(TXT_DUAL_KEYS), C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 290, ui_tr(TXT_DUAL_ZONE_KEYS), C_DIM, C_BG);
	dual_part();
}
static void dual_adjust(int k)
{
	int vfo, z, i; uint32_t hz;
	if (k == K_OK) { dual_set(!radio_dual_on()); return; }
	if (k != K_UP && k != K_DOWN && k != K_P1 && k != K_P2) return;
	other_get(&vfo, &z, &i, &hz);
	if (k == K_UP || k == K_DOWN) {
		if (vfo) {				// a VFO frequency: a step of the radio's step
			uint32_t st = step_hz[ui_setting(SET_STEP)->v];
			hz = k == K_UP ? hz + st : hz - st;
			if (hz < 16000000 || hz > rf_rx_max()) return;
		} else { int n = zone_len(z); if (n < 1) return; i = (i + (k == K_UP ? 1 : n - 1)) % n; }
	} else {					// the next zone that has channels (the zones the list shows)
		int zc = zone_count(), nz = vfo ? (k == K_P2 ? -1 : 0) : z;
		for (int n = 0; n < zc; n++) {
			nz = k == K_P2 ? (nz + 1) % zc : (nz + zc - 1) % zc;
			if (ui_zone_shown(nz) && zone_len(nz) > 0) break;
		}
		if (nz < 0 || zone_len(nz) < 1) return;
		vfo = 0; z = nz; i = 0;
	}
	other_put(vfo, z, i, hz);
}



void dual_star_arm(void) { star_wait = 1; star_fired = 0; }
void dual_key(int k) { dual_adjust(k); dual_part(); }

void dual_init(void)
{
	dual_b = saved.b_idx < 40 ? saved.b_idx : 11;
	radio_set_b_side(0, 0, dual_b, 0, 0);
	side_show_other();	// 1.1.2: the other side (A/B) on the home card
}
// ---- repeaters: nearest first (GPS), OK listens with the offset and tone set ----
static void rpt_row(int i, char *a, char *b)
{
	const chan_t *c = zone_chan(ZONE_RPT, i);
	int n = 0;
	while (c->name[n] && c->name[n] != ' ' && n < 7) { a[n] = c->name[n]; n++; }	// the callsign
	a[n] = 0;
	char *p = put_freq(b, c->rx, 3);
	p = put_s(p, c->tx > c->rx ? "+ " : "- ");
	uint32_t mi10 = (uint32_t)radio_repeater_km10(i) * 621 / 1000;	// 0.1 mile
	if (have_pos()) { p = put_u(p, mi10 / 10, 1, ' '); put_s(p, "mi"); }
	else if (c->rx_tone && !(c->rx_tone & 0x8000)) put_fix(p, c->rx_tone, 1);
}
void repeaters_open(void)
{
	if (gps.fix) radio_sort_repeaters(gps.lat_e5, gps.lon_e5);
	else if (saved.last_lat != 0x7FFFFFFF) radio_sort_repeaters(saved.last_lat, saved.last_lon);
	list_set(ui_screen_list(), zone_len(ZONE_RPT), 0, rpt_row);
	ui_screen_list()->small = 1;
}
static void repeaters_draw_part(int full)
{
	if (full) list_draw(ui_screen_list(), ui_tr(TXT_ZONE_REPEATERS), "");
	if (!ui_screen_list()->count) {
		gfx_round(CARD_X, 60, CARD_W, 120, 14, C_CARD, C_BG);
		gfx_text_c(&f_med, SAFE_W / 2, 78, ui_tr(TXT_RPT_EMPTY), C_TEXT, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 110, ui_tr(TXT_RPT_LOAD_AREA), C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 126, ui_tr(TXT_RPT_LOAD_SITE), C_CYAN, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 142, ui_tr(TXT_RPT_LOAD_MENU), C_DIM, C_CARD);
	}
	if (ui_screen_list()->count) {			// the selected one's town and tone under the list
		const chan_t *c = zone_chan(ZONE_RPT, ui_screen_list()->selected);
		char t[80], *p = put_s(t, c->name);
		if (c->rx_tone & 0x8000) { p = put_s(p, "  D"); uint16_t o = c->rx_tone & 0x1FF; *p++ = (char)('0' + (o >> 6 & 7)); *p++ = (char)('0' + (o >> 3 & 7)); *p++ = (char)('0' + (o & 7)); *p++ = c->rx_tone & 0x4000 ? 'I' : 'N'; *p = 0; }
		else if (c->rx_tone) { p = put_s(p, "  T"); put_fix(p, c->rx_tone, 1); }
		const char *hint = gps.fix ? ui_tr(TXT_RPT_NEAR_HINT) : have_pos() ? ui_tr(TXT_RPT_LAST_POSITION) : ui_tr(TXT_RPT_NO_POSITION);
		gfx_item_t items[2] = { { &f_tiny, SAFE_W / 2 - gfx_text_w(&f_tiny, t) / 2, 276, C_CYAN, t },
			{ &f_tiny, SAFE_W / 2 - gfx_text_w(&f_tiny, hint) / 2, 292, C_DIM, hint } };
		gfx_text_panel(0, 276, SAFE_W, 34, C_BG, items, 2);
	}
}
void repeaters_draw(void) { repeaters_draw_part(1); }

// ---- recent: every signal heard ----
static void recent_row(int i, char *a, char *b)
{
	const recent_t *r = &recent[i];
	int h = r->hour;
	if (!ui_setting(SET_HOURS)->v) h = h % 12 ? h % 12 : 12;
	char *p = put_u(a, (uint32_t)h, 1, ' '); *p++ = ':'; p = put_u(p, r->minute, 2, '0'); *p++ = ' ';
	strncpy(p, r->name, 12); p[12] = 0;	// 1.7: the whole name (8 letters were kept)
	p = put_freq(b, r->hz, 3);
	// 1.7: how long it was heard, when the name still fits beside it ("12:30 2M CA..  146.520 1s")
	char d[12], *q = put_s(d, " "); q = put_u(q, r->secs, 1, ' '); put_s(q, ui_tr(TXT_RECENT_SECONDS_SUFFIX));
	if (gfx_text_w(&f_small, a) + gfx_text_w(&f_small, b) + gfx_text_w(&f_small, d) + 10 <= 188) put_s(p, d);
}
static const char *recent_hint(void) { return recent_n ? (recent[ui_screen_list()->selected].src ? ui_tr(TXT_RECENT_TUNE_CALL_HINT) : ui_tr(TXT_RECENT_TUNE_FREQ_HINT)) : ""; }
void recent_draw(void) { list_draw(ui_screen_list(), ui_tr(TXT_RECENT_TITLE), recent_hint()); if (!recent_n) empty_card(IC_RECENT, C_ORANGE, ui_tr(TXT_RECENT_EMPTY), ui_tr(TXT_RECENT_EMPTY_HINT)); }


void recent_open(void) { list_set(ui_screen_list(), recent_n, 0, recent_row); ui_screen_list()->small = 1; }

void scan_key(int k)
{
	if (k == K_OK) radio_scan(!radio_scanning());
	else if (k == K_UP || k == K_DOWN) radio_step(k == K_UP ? 1 : -1);
	scan_draw_part(0);
}

void repeaters_key(int k)
{
	if (k == K_OK && ui_screen_list()->count) { radio_select(ZONE_RPT, ui_screen_list()->selected); ui_open_home(); return; }
	if (list_key(ui_screen_list(), k)) repeaters_draw_part(0);
}

void recent_key(int k)
{
	if (k == K_OK && ui_screen_list()->count) {	// (bug 29) a channel of the zone in use on that frequency is chosen before the VFO
		uint32_t hz = recent[ui_screen_list()->selected].hz; int z = radio_zone(), n = radio_is_vfo() ? 0 : zone_len(z), i = 0;
		for (; i < n; i++) if (zone_chan(z, i)->rx == hz) break;
		if (i < n) { if (i != radio_index()) radio_select(z, i); ui_open_home(); return; }
		int was = vfo_clean(); radio_vfo(hz); ui_open_home(); vfo_clean_note(was); return;
	}
	if (k == K_HASH && ui_screen_list()->count && recent[ui_screen_list()->selected].src) { uint32_t id = recent[ui_screen_list()->selected].src; call_dial_recent(id); return; }
	if (list_key(ui_screen_list(), k)) list_hint(ui_screen_list(), recent_hint());
}
