// SPDX-License-Identifier: GPL-3.0-or-later
#include "settings_view.h"
#include "analog.h"
#include "board.h"
#include "cal.h"
#include "chans.h"
#include "chmode.h"
#include "chrome.h"
#include "clock.h"
#include "contacts.h"
#include "draw.h"
#include "fonts.h"
#include "format.h"
#include "gps.h"
#include "icons.h"
#include "mini.h"
#include "overlay.h"
#include "preferences.h"
#include "radio.h"
#include "rf.h"
#include "route.h"
#include "settings.h"
#include "version.h"
#include "language.h"

#define VERSION WAVEX_VERSION

#define QGRP 11		// Quick settings (remko janse, PR #153; a key action, SK2 held on a new radio): the channel's own rows first
#define QGRP2 12	// its "More settings": GPS, cable, power ... (the same for every mode)
enum { QV_TG = 200, QV_TS, QV_CC, QV_RPT, QV_MORE };	// rows that are not Settings rows (the channel's talk group, for now ...)
enum { SV_LANGUAGE = 120 };
static struct {
	int group, group_top, selected, top;
	int previous_group, previous_row, previous_top;
	int quick_return_group, quick_return_row, quick_return_top, quick_more_row, quick_more_top;
	int quick_rows[8], quick_count;
	int small, drawing;
} settings_view = { .group = -1, .previous_group = -1 };

// ---- settings: iOS grouped rows, a coloured icon square, the value and a chevron ----
#define ROWS 5
#define ROW_H 46
#define GRP_Y 52

// Settings come in groups: the first page lists them (Channel, FM, DMR ...), OK opens one
static const ui_text_id_t grp_name[] = { TXT_SETTINGS_CHANNEL, TXT_SETTINGS_FM, TXT_SETTINGS_DIGITAL, TXT_SETTINGS_DISPLAY, TXT_SETTINGS_POWER, TXT_SETTINGS_SCAN, TXT_SETTINGS_KEYS, TXT_SETTINGS_REGION, TXT_SETTINGS_ABOUT, TXT_SETTINGS_CTCSS, TXT_SETTINGS_DCS, TXT_SETTINGS_QUICK, TXT_SETTINGS_MORE };// 1.2.1: the last two are pages opened from the FM group, not groups of the first page
static const uint8_t grp_icon[] = { IC_RADIO, IC_FM, IC_P25, IC_WEATHER, IC_TOOLS, IC_GPS, IC_RADIO, IC_ZONES, IC_RADIO };
static const color_t grp_color[] = { C_BLUE, C_PINK, C_PURPLE, C_ORANGE, C_RED, C_GREEN, C_TEAL, C_TEAL, C_GRAY };
static const int8_t grp_rows[][18] = {
	{ SET_MODE, SET_SQ, SET_STEP, SET_BW, SET_OFFS, SET_AUTOOFS, SET_POWER, SET_HIPOW, SET_TOT, SET_BUSY, -1 },
#ifdef WAVEX_VOX
	{ SET_CTCSSM, SET_DCSM, SET_ROGER, SET_ROGLVL, SET_MIC, SET_FMRXG, SET_VOX, SET_MDC, SET_DTMFLEAD, SET_DECODE, -1 },
#else	// 1.5: no VOX for now (it is being reworked on the mic level the factory program reads)
	{ SET_CTCSSM, SET_DCSM, SET_ROGER, SET_ROGLVL, SET_MIC, SET_FMRXG, SET_MDC, SET_DTMFLEAD, SET_DECODE, -1 },	// 1.7: Decoders here (DTMF, MDC-1200, Morse: FM)
#endif
	{ SET_CC, SET_TS, SET_TG, SET_TRUNK, SET_ROAM, SET_ROAMLVL, SET_ROAMT, SET_PERMIT, SET_MICD, SET_DLEVEL, SET_DRXG, SET_CALLCH, SET_SHAREPOS, SET_TALIAS, SET_DREPLY, SET_TXTFMT, -1 },
	{ SET_THEME, SET_BRIGHT, SET_LIGHT, SET_DIM, SET_LED, SET_HOURS, SET_TZ, SET_BOOTSND, SET_ENDBEEP, SET_BEEPLVL, SET_PAGERMODE, SET_PAGEALERT, SET_ZCARD, SV_LANGUAGE, -1 },
	{ SET_AUTOLOCK, SET_PIN, SET_APO, SET_SLEEP, SET_SAVER, SET_WDOG, SET_LATCH, SET_BTRIM, -1 },
	{ SET_SCANRES, SET_SCANALL, SET_PRIOW, SET_SCANBOOT, SET_WXALERT, SET_TRACK, SET_SATALARM, SET_WIDERX, SET_TRIM, SET_GPS, SET_TEXTBG, SET_PORT, SET_KISSF, -1 },
	{ SET_SK1K, SET_SK2, SET_SK1L, SET_SK2L, SET_P1L, SET_P2L, -1 },
	{ SET_ZWX, SET_ZOLD, SET_TZ, SET_REGION, SET_APRSF, SET_APATH, SET_CBREG, -1 },	// 1.1.3, 1.2 the APRS path
	{ -1 },
	{ SET_RTONE, SET_TONE, -1 },		// [NGRP]: the CTCSS page
	{ SET_RDCS, SET_DCS, -1 },		// [NGRP + 1]: the DCS page
	{ -1 },					// [QGRP]: Quick settings (settings_view.quick_rows: made when it opens, PR #153)
	{ SET_GPS, SET_PORT, SET_POWER, SET_BW, SET_LIGHT, SET_APO, SET_BRIGHT, -1 },	// [QGRP2]: More settings
};
#define NGRP 9
// settings_view.group -1: the group list; else the open group (settings_view.group_top: where the list was)
static int set_n(void) { if (settings_view.group < 0) return NGRP; if (settings_view.group == QGRP) return settings_view.quick_count; int n = 0; while (grp_rows[settings_view.group][n] >= 0) n++; return n; }
static int set_id(int i) { return settings_view.group == QGRP ? settings_view.quick_rows[i] : grp_rows[settings_view.group][i]; }	// the setting on row i of the open group
// Quick settings (remko janse, PR #153; 1.7: every mode with talk groups): the rows of the channel in use. A change counts
// for this channel until you leave it, as a talk group picked in Contacts (1.7's ch_over_tg); # puts back what the
// channel says. On the VFO, DMR's own Settings rows are used. rv holds what the channel has now
static const char *qv_text(int id, const char **val, int *icon, color_t *col)
{
	static char b[12];
	static const ui_text_id_t rpt[] = { TXT_VAL_NORMAL, TXT_VAL_REVERSE, TXT_VAL_TALKAROUND };
	int d = radio_digital();
	*icon = IC_RADIO; *col = C_BLUE; *val = b; b[0] = 0;
	switch (id) {
	case QV_TG: *icon = IC_CONTACTS; *col = C_PURPLE; put_u(b, radio_quick_tg(), 1, ' '); return d == 2 || d == 4 ? ui_tr(TXT_QV_GROUP) : d == 5 ? ui_tr(TXT_QV_TALK_TO) : ui_tr(TXT_PREF_TG);
	case QV_TS: put_s(b, rv.ts == 2 ? "TS 2" : "TS 1"); return ui_tr(TXT_PREF_TS);
	case QV_CC: *col = C_TEAL; put_u(b, rv.cc, 1, ' '); return ui_tr(TXT_PREF_CC);
	case QV_RPT: *col = C_ORANGE; *val = ui_tr(rpt[radio_repeater_mode_get() % 3]); return ui_tr(TXT_QV_REPEATER);
	}
	*icon = IC_TOOLS; *col = C_GRAY; return ui_tr(TXT_SETTINGS_MORE);
}
static uint32_t qv_dmr_step(uint32_t tg, int dir)	// DMR: the next talk group of your contacts (Contacts' DMR page), 0 none
{
	contact_t c; int n = contacts_count(), at = -1, first = -1, last = -1;
	for (int i = 0; i < n; i++) if (contacts_get(i, &c) && !c.priv) { if (first < 0) first = i; last = i; if (c.id == tg && at < 0) at = i; }
	if (first < 0) return 0;
	int i = at < 0 ? (dir > 0 ? first : last) : at;
	for (int k = 0; k < n && at >= 0; k++) { i = (i + dir + n) % n; if (contacts_get(i, &c) && !c.priv) break; }
	return contacts_get(i, &c) ? c.id : 0;
}
static void set_row(int i);
static void qv_key(int id, int k)	// P1 / P2 / OK change it, # puts back what the channel says
{
	int dir = k == K_P1 ? -1 : 1, d = radio_digital();
	switch (id) {
	case QV_TG: {
		if (k == K_HASH) { radio_quick_clear(); break; }
		uint32_t tg = radio_quick_tg(), n = d == 1 ? qv_dmr_step(tg, dir) : chans_tg_step(d == 3 ? TGN_P25 : d == 5 ? TGN_DPMR : TGN_NXDN, tg, dir);
		if (!n) { ui_toast(d == 1 ? ui_tr(TXT_QV_NO_TG) : ui_tr(TXT_QV_NO_NAMES)); return; }
		radio_dst_set(n, 1); break; }
	case QV_TS: if (k == K_HASH) radio_quick_clear(); else radio_quick_tscc(rv.ts == 2 ? 1 : 2, rv.cc); break;
	case QV_CC: if (k == K_HASH) radio_quick_clear(); else radio_quick_tscc(rv.ts, (rv.cc + dir + 16) % 16); break;
	case QV_RPT: radio_repeater_mode(k == K_HASH ? 0 : (radio_repeater_mode_get() + dir + 3) % 3); break;
	default:	// More settings
		if (k == K_HASH) return;
		settings_view.quick_more_row = settings_view.selected; settings_view.quick_more_top = settings_view.top; settings_view.group = QGRP2; settings_view.selected = settings_view.top = 0; settings_draw(); return;
	}
	for (int r = settings_view.top; r < set_n() && r < settings_view.top + ROWS; r++) set_row(r);	// (# can change every row)
}
// What row i of the open page shows: its name, its value ("" on the first page), its icon and colour
static const char *set_text(int i, const char **val, int *icon, color_t *col)
{
	static char tzs[12], rs[10], trs[12], cs[14];
	*val = "";
	if (settings_view.group < 0) { *icon = grp_icon[i]; *col = grp_color[i]; return ui_tr(grp_name[i]); }
	if (set_id(i) >= QV_TG) return qv_text(set_id(i), val, icon, col);
	if (set_id(i) == SV_LANGUAGE) {
    	static const char *const names[UI_LANG_COUNT] = {
        	[UI_LANG_EN] = "English",
        	[UI_LANG_HU] = "Magyar"
    	};
    	*icon = IC_SETTINGS;
    	*col = C_BLUE;
    	*val = names[ui_language_get()];
    	return ui_tr(TXT_SETTINGS_LANGUAGE);
	}

	const setting_t *st = ui_setting(set_id(i));
	*icon = st->icon; *col = st->color;
	if (set_id(i) == SET_TZ && st->v == TZ_CUSTOM) { put_utc_off(tzs, tz_custom()); *val = tz_custom() ? tzs + 3 : tzs; }	// 1.3: the offset itself ("+5:45")
	else if (set_id(i) == SET_APRSF && st->v == APRS_CUSTOM && aprs_custom_khz()) { uint32_t k = aprs_custom_khz(); char *q = put_u(rs, k / 1000, 1, ' '); *q++ = '.'; put_u(q, k % 1000, 3, '0'); *val = rs; }	// 1.5.1 (#111): "144.630"
	else if (set_id(i) == SET_REGION && !st->v) { char *q = put_s(rs, ui_tr(TXT_VAL_AUTO_REGION_PREFIX)); *q++ = (char)('0' + ui_region()); *q = 0; *val = rs; }
	// 1.7: a talk group or an offset typed in shows itself, as the UTC offset and the APRS frequency do (they said "Custom")
	else if (set_id(i) == SET_TG && st->v == TG_CUSTOM && custom_tg()) { put_u(cs, custom_tg(), 1, ' '); *val = cs; }
	else if (set_id(i) == SET_OFFS && st->v == OFFS_CUSTOM && custom_offs()) {	// "+7.625M", "-600k", as the list's values
		int32_t o = custom_offs(); uint32_t a = (uint32_t)(o < 0 ? -o : o) / 1000u; char *q = cs;	// (typed in kHz)
		*q++ = o < 0 ? '-' : '+';
		if (a < 1000) { q = put_u(q, a, 1, ' '); *q++ = 'k'; }
		else { q = put_u(q, a / 1000, 1, ' '); if (a % 1000) { uint32_t f = a % 1000; int d = 3; while (f % 10 == 0) { f /= 10; d--; } *q++ = '.'; q = put_u(q, f, d, '0'); } *q++ = 'M'; }
		*q = 0; *val = cs;
	}
	else if (set_id(i) == SET_TRIM) {		// 1.5 (#67): "+1.3" (ppm: the hint says so; with it the name had no room)
		int t = trim_tenths(), a = t < 0 ? -t : t; char *q = trs;
		if (!t) *q++ = '0'; else { *q++ = t < 0 ? '-' : '+'; q = put_u(q, (uint32_t)(a / 10), 1, ' '); *q++ = '.'; *q++ = (char)('0' + a % 10); }
		*q = 0; *val = trs;
	}
	else if (st->n) *val = ui_setting_value(set_id(i), st->v);
	else if (set_id(i) == SET_CTCSSM) *val = ui_setting(SET_RTONE)->v || ui_setting(SET_TONE)->v ? ui_tr(TXT_VAL_ON) : ui_tr(TXT_VAL_OFF);
	else if (set_id(i) == SET_DCSM) *val = ui_setting(SET_RDCS)->v || ui_setting(SET_DCS)->v ? ui_tr(TXT_VAL_ON) : ui_tr(TXT_VAL_OFF);
	return ui_tr(st->name_id);
}
// 1.5 (Discord: "the same font size for all lists"): the rows on screen all in one size, the big one when every name
// fits beside its value, else the small one for all of them (it was chosen row by row, so a long name such as "Display
// & sound" stood smaller than the rows round it). A value that changes the choice draws the page again
// 1.7: chosen for the whole group, not the rows on screen: scrolling to the second page of a group made every row
// smaller (Channel, DMR & digital), and back again on the first
static int set_fits(const font_t *f, const char *name, const char *val) { return gfx_text_w(f, name) <= 190 - gfx_text_w(&f_small, val) - 8 - 56; }
static int set_page_small(void)
{
	int n = set_n();
	for (int i = 0; i < n; i++) {
		const char *val; int icon; color_t col;
		const char *name = set_text(i, &val, &icon, &col);
		if (!set_fits(&f_med, name, val)) return 1;
	}
	return 0;
}
static void settings_rows(void);
static void set_row(int i)
{
	int r = i - settings_view.top, n = set_n();
	if (r < 0 || r >= ROWS || i >= n) return;
	if (!settings_view.drawing && set_page_small() != settings_view.small) { settings_rows(); return; }
	int y = GRP_Y + r * ROW_H, sel = i == settings_view.selected;
	color_t bg = sel ? C_SELBG : C_CARD;
	int last = i + 1 >= n || r + 1 >= ROWS;
	const char *val; int icon; color_t col;
	const char *name = set_text(i, &val, &icon, &col);
	int vw = gfx_text_w(&f_small, val), room = 190 - vw - 8 - 56;	// the name gets what the value leaves
	color_t nc = SEL_TX(C_TEXT, sel);
	char label[64];
	gfx_item_t items[2];
	// 1.7: a name that doesn't fit beside its value even in the small size goes above it, the value below at the right
	// (it was cut to "..": "Pa.. Light + sound", ".. POCSAG + FLEX", the Keys rows beside "VFO / channel")
	int two = settings_view.small && *val && !set_fits(&f_small, name, val);
	fit_item(items, label, settings_view.small ? &f_small : &f_med, 56, two ? 4 : settings_view.small ? 14 : 12, name, nc, two ? 190 : 56 + room);
	items[1] = (gfx_item_t){ &f_small, 190 - vw, two ? 23 : 14, sel ? C_SELTX : C_DIM, val };
	color_t row[208];
	for (int line = 0; line < ROW_H; line++) {
		menu_line(row, line, ROW_H, !r, last, sel);
		if (line >= 8 && line < 38) settings_icon_line(row + 10, line - 8, icon, col, bg);
		gfx_text_row(row, 6, line, 208, items, 2);
		int arrow = line - (ROW_H - 11) / 2;
		if (arrow >= 0 && arrow < 11) chevron_row(row + 190, arrow, SEL_TX(C_DIM, sel), bg);
		if (line == ROW_H - 1 && !sel && !last && i + 1 != settings_view.selected)
			for (int px = 56; px < 206; px++) row[px - 6] = C_SEP;
		gfx_row(6, y + line, row, 208);
	}
}
static void set_row_id(int id)	// a setting's row, if it is on the open page
{
	if (settings_view.group < 0) return;
	for (int i = 0; grp_rows[settings_view.group][i] >= 0; i++) if (grp_rows[settings_view.group][i] == id) set_row(i);
}

#ifdef WAVEX_VOX
// 1.5 (with WAVEX_VOX): under the VOX row, what VOX hears: the mic level (ADC channel 1) as a number and a
// bar, with the chosen level's mark (green past it). Redrawn 5 times a second while the row is chosen (ui_tick), the
// bar's two parts painted side by side (no clearing first: issue #74)
static int vox_row_on(void) { return ui_screen_current() == S_SETTINGS && settings_view.group >= 0 && settings_view.selected < set_n() && set_id(settings_view.selected) == SET_VOX; }
static void vox_meter_draw(int full)
{
	static const char *shown;	// the line's text, or 0 for the bar
	int y = GRP_Y + ROWS * ROW_H + 4, lv = ui_setting(SET_VOX)->v % 6, m = lv ? vox_meter() : -1;
	const char *h = !lv ? ui_tr(TXT_SET_VOX_OFF) : rv.tx ? (rv.vox ? ui_tr(TXT_SET_VOX_TX) : ui_tr(TXT_UI_TRANSMITTING)) :
		m < 0 ? (radio_digital() ? ui_tr(TXT_SET_VOX_FM) : ui_tr(TXT_SET_VOX_NO_MIC)) : 0;
	if (h) {
		if (full || h != shown) gfx_text_box(&f_tiny, 0, y, SAFE_W, 18, (SAFE_W - gfx_text_w(&f_tiny, h)) / 2, 2, h, !lv ? C_DIM : rv.tx ? C_RED : C_ORANGE, C_BG);
		shown = h;
		return;
	}
	// "Mic 123" then a bar over 60 .. 260 (the five levels' marks at 114 .. 171)
	const int bx = 74, bw = 140, lo = 60, hi = 260;
	char t[16]; char *p = put_s(t, ui_tr(TXT_SET_VOX_MIC_PREFIX)); put_u(p, (uint32_t)m, 1, ' ');
	gfx_item_t it[1] = { { &f_tiny, 8, (int16_t)(y + 2), C_DIM, t } };
	gfx_text_panel(0, y, bx - 4, 18, C_BG, it, 1);	// (the number in one go: it changes 5 times a second)
	if (full || shown) gfx_fill(bx - 4, y, SAFE_W - bx + 4, 18, C_BG);
	shown = 0;
	int thr = vox_thr(lv);
	int fill = (m < lo ? 0 : m > hi ? hi - lo : m - lo) * bw / (hi - lo), mark = (thr - lo) * bw / (hi - lo);
	if (mark > bw - 2) mark = bw - 2;
	if (fill > 0) gfx_fill(bx, y + 4, fill, 10, m > thr ? C_GREEN : C_BLUE);
	if (fill < bw) gfx_fill(bx + fill, y + 4, bw - fill, 10, C_CARD);
	gfx_fill(bx + mark, y + 2, 2, 14, C_TEXT);
}
#endif
static void set_hint(void)	// the keys, under the rows (1.5: the Time zone row's # types an offset)
{
#ifdef WAVEX_VOX
	if (vox_row_on()) { vox_meter_draw(1); return; }
#endif
	int id = settings_view.group >= 0 && settings_view.selected < set_n() ? set_id(settings_view.selected) : -1;
	char t[80];
	const char *h = settings_view.group < 0 ? "DM-32  WaveX " VERSION :
		settings_view.group == QGRP && id == QV_TG ? ui_tr(TXT_SET_HINT_QV_TG) :	// (PR #153: Quick settings)
		settings_view.group == QGRP && id == QV_MORE ? ui_tr(TXT_SET_HINT_QV_MORE) :
		settings_view.group == QGRP ? ui_tr(TXT_SET_HINT_QV_CHANGE) :
		id == SV_LANGUAGE ? ui_tr(TXT_SETTINGS_LANGUAGE_HINT) :
		id == SET_TZ ? ui_tr(TXT_SET_HINT_TZ) :
		id == SET_APRSF ? ui_tr(TXT_SET_HINT_APRSF) :
		id == SET_TRIM ? ui_tr(TXT_SET_HINT_TRIM) :
		id == SET_CTCSSM || id == SET_DCSM ? ui_tr(TXT_SET_HINT_TONE) : t;	// 1.7: these two open a page
	if (h == t) {	// 1.7: what # sets on this row, its first value ("#: off" was wrong for Mode, Squelch, Theme...)
		char *p = put_s(t, ui_tr(TXT_SET_HINT_CHANGE));
		if (id >= 0 && id < NSET && ui_setting(id)->n) { char *q = put_s(p, "   #: "); put_s(q, ui_setting_value(id, 0)); if (gfx_text_w(&f_tiny, t) > SAFE_W - 8) *p = 0; }
	}
	gfx_text_box(&f_tiny, 0, GRP_Y + ROWS * ROW_H + 4, SAFE_W, 18, (SAFE_W - gfx_text_w(&f_tiny, h)) / 2, 2, h, C_DIM, C_BG);
}
static void settings_rows(void)
{
	settings_view.small = set_page_small(); settings_view.drawing = 1;
	int n = set_n(), rows = n - settings_view.top < ROWS ? n - settings_view.top : ROWS;
	for (int i = settings_view.top; i < settings_view.top + rows; i++) set_row(i);
	settings_view.drawing = 0;
	scroll_bar(GRP_Y, ROWS * ROW_H, settings_view.top, ROWS, n);	// 1.7
}
void settings_draw(void)
{
	ui_text_id_t title_id =
    	settings_view.group < 0
    	? TXT_SETTINGS_TITLE
    	: grp_name[
    	    settings_view.group == QGRP2 &&
    	    !settings_view.quick_count
    	    ? QGRP
    	    : settings_view.group
   		];
	app_title(ui_tr(title_id));	// (no channel rows: More settings is Quick settings)
	settings_rows();
	if ((settings_view.group == NGRP || settings_view.group == NGRP + 1) && !radio_is_vfo()) {	// 1.2.1: these two pages set the VFO; on a channel, say so
		gfx_text_c(&f_tiny, SAFE_W / 2, GRP_Y + 2 * ROW_H + 14, ui_tr(TXT_SET_VFO_NOTE1), C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, GRP_Y + 2 * ROW_H + 30, ui_tr(TXT_SET_VFO_NOTE2), C_DIM, C_BG);
	}
	set_hint();
}

void settings_key(int k)
{
	int old = settings_view.selected, n = set_n();
	if (k == K_BACK) {
		if (settings_view.group == QGRP2 && settings_view.quick_count) { settings_view.group = QGRP; settings_view.selected = settings_view.quick_more_row; settings_view.top = settings_view.quick_more_top; settings_draw(); return; }	// (PR #153)
		if (settings_view.group == QGRP || settings_view.group == QGRP2) { settings_view.group = settings_view.quick_return_group; settings_view.selected = settings_view.quick_return_row; settings_view.top = settings_view.quick_return_top; ui_open_home(); return; }
		if (settings_view.previous_group >= 0) { settings_view.group = settings_view.previous_group; settings_view.selected = settings_view.previous_row; settings_view.top = settings_view.previous_top; settings_view.previous_group = -1; settings_draw(); return; }
		if (settings_view.group >= 0) { settings_view.selected = settings_view.group; settings_view.top = settings_view.group_top; settings_view.group = -1; settings_draw(); return; }
		ui_open_apps(); return;
	}
	if (k == K_DOWN) settings_view.selected = (settings_view.selected + 1) % n;
	else if (k == K_UP) settings_view.selected = (settings_view.selected + n - 1) % n;
	else if (settings_view.group == QGRP && k >= K_0 && k <= K_9 && settings_view.selected < n && set_id(settings_view.selected) == QV_TG) { ui_request_channel_tg((uint32_t)(k - K_0)); }	// any talk group, on this channel (PR #153)
	else if (settings_view.group < 0) {
		if (k != K_OK) return;
		if (grp_rows[settings_view.selected][0] < 0) { ui_open_about(); return; }	// About
		settings_view.group_top = settings_view.top; settings_view.group = settings_view.selected; settings_view.selected = settings_view.top = 0; settings_draw(); return;
	} else if (k == K_P2 || k == K_P1 || k == K_OK || k == K_HASH) {
		int id = set_id(settings_view.selected);
		if (id == SV_LANGUAGE) {
    		unsigned next = k == K_HASH ? UI_LANG_EN :
        		(ui_language_get() +
        		(k == K_P1 ? UI_LANG_COUNT - 1 : 1))
        		% UI_LANG_COUNT;
    		ui_language_set((ui_language_t)next);
    		settings_draw();
    		return;
		}
		if (id >= QV_TG) { qv_key(id, k); return; }	// (PR #153)
		setting_t *s = ui_setting(id);
		if (id == SET_CTCSSM || id == SET_DCSM) {	// 1.2.1: its own page (Receive, Transmit); # here turns both off
			int rx = id == SET_CTCSSM ? SET_RTONE : SET_RDCS, tx = id == SET_CTCSSM ? SET_TONE : SET_DCS;
			if (k == K_HASH) { ui_setting(rx)->v = ui_setting(tx)->v = 0; settings_apply(rx); settings_apply(tx); set_row(settings_view.selected); return; }
			if (k == K_P1) return;
			settings_view.previous_group = settings_view.group; settings_view.previous_row = settings_view.selected; settings_view.previous_top = settings_view.top;
			settings_view.group = NGRP + (id == SET_DCSM); settings_view.selected = settings_view.top = 0; settings_draw(); return;
		}
		if (!s->n) return;
		if (k == K_HASH && id == SET_TZ) s->v = TZ_CUSTOM;	// 1.5 (GitHub #75): #: straight to the UTC offset (typed, or Up Dn)
		else if (k == K_HASH && id == SET_APRSF) s->v = APRS_CUSTOM;	// 1.5.1 (GitHub #111): #: type your own APRS frequency
		else if (id == SET_TRIM) trim_set(k == K_HASH ? 0 : trim_tenths() + (k == K_P1 ? -1 : 1));	// 1.5 (#67): 0.1 ppm a press
		else if (k == K_HASH) s->v = 0;			// #: off / the first value
		else s->v = (uint8_t)((s->v + (k == K_P1 ? s->n - 1 : 1)) % s->n);
		uint8_t ts = ui_overlay_sequence();
		settings_apply(id);
		if (ui_screen_current() != S_SETTINGS) return;		// (a new PIN: its own screen)
		if (id == SET_TONE && s->v) { ui_setting(SET_DCS)->v = 0; settings_apply(SET_DCS); }	// one tone kind at a time
		if (id == SET_DCS && s->v) { ui_setting(SET_TONE)->v = 0; }
		if (id == SET_TONE || id == SET_DCS) { set_row_id(SET_TONE); set_row_id(SET_DCS); }
		if (id == SET_RTONE && s->v) { ui_setting(SET_RDCS)->v = 0; settings_apply(SET_RDCS); }
		if (id == SET_RDCS && s->v) { ui_setting(SET_RTONE)->v = 0; }
		if (id == SET_RTONE || id == SET_RDCS) { set_row_id(SET_RTONE); set_row_id(SET_RDCS); }
		set_row(settings_view.selected);
		if (ts != ui_overlay_sequence() && ui_overlay_visible()) toast_again();	// 1.7: the row was drawn over the top of its message (Cable, Trunking)
		if (id == SET_TZ && gps.tod_ok) local_time();	// 1.5 (GitHub #75): the clock in the new zone at once, not at the next minute
		if (id == SET_HOURS || id == SET_TZ || id == SET_GPS) status_bar();
		return;
	}
	if (settings_view.selected < settings_view.top || settings_view.selected >= settings_view.top + ROWS) {
		settings_view.top = settings_view.selected < settings_view.top ? settings_view.selected : settings_view.selected - ROWS + 1;
		settings_rows(); set_hint();
		return;
	}
	if (old > settings_view.top && old - 1 != settings_view.selected) menu_separator(GRP_Y + (old - settings_view.top) * ROW_H - 1, 56, 1);
	if (settings_view.selected > settings_view.top && settings_view.selected - 1 != old) menu_separator(GRP_Y + (settings_view.selected - settings_view.top) * ROW_H - 1, 56, 0);
	set_row(old);
	set_row(settings_view.selected);
	if (settings_view.group >= 0) set_hint();	// 1.7: each row says what # sets on it
}

void about_draw(void)
{
	gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG);
	status_bar();
	gfx_round(70, 34, 80, 80, 22, C_BLUE, C_BG);	// 1.7: all 6 px higher, so the last line has room (it ran into the hex and off the bottom)
	gfx_icon(95, 59, icons[IC_RADIO], ICON_SIZE, C_WHITE, C_BLUE);
	gfx_text_c(&f_big, SAFE_W / 2, 126, "WaveX", C_TEXT, C_BG);
	gfx_text_c(&f_small, SAFE_W / 2, 156, ui_tr(TXT_ABOUT_FOR), C_DIM, C_BG);
	char version[32];
	put_s(put_s(version, ui_tr(TXT_ABOUT_VERSION_PREFIX)), VERSION);
	gfx_text_c(&f_med, SAFE_W / 2, 186, version, C_TEXT, C_BG);
	gfx_text_c(&f_small, SAFE_W / 2, 212, "wavexradio.com", C_CYAN, C_BG);
	{	// 1.2: the radio ID (from its factory calibration), to match backup files to radios (GitHub #27)
		char t[80], *p = put_s(t, ui_tr(TXT_ABOUT_RADIO_ID_PREFIX));
		uint32_t id = cal_radio_id();
		if (id) { for (int i = 7; i >= 0; i--) *p++ = "0123456789ABCDEF"[(id >> (4 * i)) & 15]; *p = 0; } else put_s(p, "-");
		gfx_text_c(&f_small, SAFE_W / 2, 230, t, C_DIM, C_BG);
	}
	{	// EA7JRS: the processor, its clock and its ID words
		static const char hx[] = "0123456789ABCDEF";
		uint32_t w[4]; char t[64], *p = put_s(t, "CPU");
		board_cpuid(w);
		if (board_sys_mhz) { p = put_s(p, " "); p = put_u(p, board_sys_mhz, 1, ' '); put_s(p, " MHz"); }
		gfx_text_c(&f_tiny, SAFE_W / 2, 248, t, C_DIM, C_BG);
		for (int l = 0; l < 2; l++) {
			p = t;
			for (int i = 2 * l; i < 2 * l + 2; i++) { if (i & 1) *p++ = ' '; for (int k = 28; k >= 0; k -= 4) *p++ = hx[(w[i] >> k) & 15]; }
			*p = 0;
			gfx_text_c(&f_tiny, SAFE_W / 2, 261 + 13 * l, t, C_DIM, C_BG);
		}
	}
	gfx_text_c(&f_tiny, SAFE_W / 2, 292, ui_tr(TXT_ABOUT_BACK), C_DIM, C_BG);	// (the hints' size)
}


#ifdef WAVEX_VOX
void settings_vox_tick(uint32_t ms)
{
	{ static uint32_t vm; if (vox_row_on() && (vm += ms) >= 200) { vm = 0; vox_meter_draw(0); } }	// 1.5: the VOX meter
}
#endif

void settings_reset_view(void) { settings_view.group = settings_view.previous_group = -1; settings_view.selected = settings_view.top = 0; }

// Quick settings (remko janse, PR #153): a short Settings page for the field, by a key action (SK2 held on a new radio):
// what the channel in use has of its own first (1.7: DMR talk group, timeslot and colour code; the talk group of a P25,
// NXDN or dPMR channel; an FM channel with a split: the repeater), then "More settings" (GPS, cable, power, width,
// backlight, auto off, brightness); with nothing of the channel's, that page at once. Back: the home screen
void quick_open(void)
{
	if (settings_view.group != QGRP && settings_view.group != QGRP2) { settings_view.quick_return_group = settings_view.group; settings_view.quick_return_row = settings_view.selected; settings_view.quick_return_top = settings_view.top; }
	int v = radio_is_vfo(), d = radio_digital(); settings_view.quick_count = 0;
	if (rv.mode == 1) { settings_view.quick_rows[settings_view.quick_count++] = v ? SET_TG : QV_TG; settings_view.quick_rows[settings_view.quick_count++] = v ? SET_TS : QV_TS; settings_view.quick_rows[settings_view.quick_count++] = v ? SET_CC : QV_CC; }
	else if (!v && chm_has_tg(d)) settings_view.quick_rows[settings_view.quick_count++] = QV_TG;
	else if (rv.mode == 0 && (radio_repeater_mode_get() || radio_tx_hz() != rv.hz)) settings_view.quick_rows[settings_view.quick_count++] = QV_RPT;
	if (settings_view.quick_count) settings_view.quick_rows[settings_view.quick_count++] = QV_MORE;
	settings_view.group = settings_view.quick_count ? QGRP : QGRP2; settings_view.previous_group = -1; settings_view.selected = settings_view.top = 0; ui_open_settings();
}
