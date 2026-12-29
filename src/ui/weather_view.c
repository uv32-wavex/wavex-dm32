// SPDX-License-Identifier: GPL-3.0-or-later
// Weather app changes: Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: the Weather app, with four pages (P1 / P2):
//  - NOAA: the seven NOAA Weather Radio channels (WaveX zone, 5-11) with an S-meter each, the strongest first pick;
//    the one you listen to read every half second, the others one every 4 s while nothing is heard;
//  - Alerts: the SAME headers decoded (same.c), newest first: what, issued when, for how long, where, by whom;
//  - APRS: the weather stations heard on APRS, nearest first (anywhere in the world, not only where NOAA is);
//  - Area: up to four SAME county codes; with any set, only alerts for them sound (the others are kept, dimmed).
// A SAME header for you starts the weather alert screen with what it says.
#include "weather_view.h"
#include "aprs.h"
#include "aprs_app.h"
#include "aprs_fmt.h"
#include "board.h"
#include "boot.h"
#include "chans.h"
#include "chrome.h"
#include "draw.h"
#include "fonts.h"
#include "format.h"
#include "geo.h"
#include "gps.h"
#include "icons.h"
#include "list.h"
#include "language.h"
#include "mini.h"
#include "overlay.h"
#include "preferences.h"
#include "radio.h"
#include "rf.h"
#include "route.h"
#include "same.h"
#include "settings.h"

#define WX_FIRST 4
#define WX_HIST 8
#define WX_CODES 4			// 1.5: saved.x[178..187], four codes of 20 bits
enum { WXP_NOAA, WXP_ALERTS, WXP_APRS, WXP_AREA, WXP_N };
static int16_t wx_dbm[7];
static uint8_t wx_page, wx_i, wx_peek, wx_detail, wx_edit_n;
static char wx_edit[7];
static same_msg_t wx_hist[WX_HIST]; static uint8_t wx_hist_n, wx_hist_mine[WX_HIST];
static uint32_t wx_cur_age = 0xFFFFFFFFu;	// ms since the newest alert for you
static uint32_t wx_code(int k) { uint32_t v = xbits(178, 20 * k, 20); return v > 999999 ? 0 : v; }
static void wx_set_code(int k, uint32_t v) { xbits_set(178, 20 * k, 20, v > 999999 ? 0 : v); settings_dirty(); }
static int wx_ncodes(void) { int n = 0; for (int k = 0; k < WX_CODES; k++) n += wx_code(k) != 0; return n; }
static int sc_seg_of(int d)	// the home S-meter's segment of a level (S9 = -93 dBm, 6 dB an S point, 10 dB over S9); -1 under S1
{
	if (d >= -93) { int s = 8 + (d + 93) / 10; return s > 14 ? 14 : s; }
	int s = 8 - (-93 - d + 5) / 6;
	return s < 0 ? -1 : s;
}
static color_t wx_level_col(int lv) { return lv >= 3 ? C_RED : lv == 2 ? C_ORANGE : lv == 1 ? RGB(0xF2, 0xDE, 0x3E) : C_DIM; }
static const same_msg_t *wx_alert_msg(void) { return wx_cur_age < 15u * 60000u && wx_hist_n ? &wx_hist[0] : 0; }	//
static char *put_code(char *p, uint32_t v) { return put_u(p, v, 6, '0'); }
static char *wx_put_when(char *p, const same_msg_t *m)	// "14:05 UTC for 0:30"
{
	p = put_u(p, m->hh, 2, '0'); *p++ = ':'; p = put_u(p, m->mm, 2, '0'); p = put_s(p, ui_tr(TXT_WX_UTC_FOR));
	p = put_u(p, m->dur_min / 60, 1, ' '); *p++ = ':'; return put_u(p, m->dur_min % 60, 2, '0');
}
static char *wx_put_where(char *p, const same_msg_t *m, int mine)	// "036047 +2" / "your area"
{
	if (mine && wx_ncodes()) return put_s(p, ui_tr(TXT_WX_YOUR_AREA));
	p = put_code(p, m->loc[0]);
	if (m->nloc_sent > 1) { p = put_s(p, " +"); p = put_u(p, m->nloc_sent - 1, 1, ' '); }
	return p;
}
// Keep the SAME event codes and severity in the decoder. Translate only what is shown.
static const char *wx_event_name(const char *code)
{
    static const struct { char code[4]; ui_text_id_t id; } names[] = {
        { "EAN", TXT_SAME_EAN },
        { "EAT", TXT_SAME_EAT },
        { "NIC", TXT_SAME_NIC },
        { "NPT", TXT_SAME_NPT },
        { "RMT", TXT_SAME_RMT },
        { "RWT", TXT_SAME_RWT },
        { "ADR", TXT_SAME_ADR },
        { "DMO", TXT_SAME_DMO },
        { "NMN", TXT_SAME_NMN },
        { "AVW", TXT_SAME_AVW },
        { "AVA", TXT_SAME_AVA },
        { "BZW", TXT_SAME_BZW },
        { "BLU", TXT_SAME_BLU },
        { "CAE", TXT_SAME_CAE },
        { "CDW", TXT_SAME_CDW },
        { "CEM", TXT_SAME_CEM },
        { "CFW", TXT_SAME_CFW },
        { "CFA", TXT_SAME_CFA },
        { "DSW", TXT_SAME_DSW },
        { "EQW", TXT_SAME_EQW },
        { "EVI", TXT_SAME_EVI },
        { "EWW", TXT_SAME_EWW },
        { "FRW", TXT_SAME_FRW },
        { "FFW", TXT_SAME_FFW },
        { "FFA", TXT_SAME_FFA },
        { "FFS", TXT_SAME_FFS },
        { "FLW", TXT_SAME_FLW },
        { "FLA", TXT_SAME_FLA },
        { "FLS", TXT_SAME_FLS },
        { "HMW", TXT_SAME_HMW },
        { "HWW", TXT_SAME_HWW },
        { "HWA", TXT_SAME_HWA },
        { "HUW", TXT_SAME_HUW },
        { "HUA", TXT_SAME_HUA },
        { "HLS", TXT_SAME_HLS },
        { "LEW", TXT_SAME_LEW },
        { "LAE", TXT_SAME_LAE },
        { "MEP", TXT_SAME_MEP },
        { "TOE", TXT_SAME_TOE },
        { "NUW", TXT_SAME_NUW },
        { "RHW", TXT_SAME_RHW },
        { "SVR", TXT_SAME_SVR },
        { "SVA", TXT_SAME_SVA },
        { "SVS", TXT_SAME_SVS },
        { "SPW", TXT_SAME_SPW },
        { "SMW", TXT_SAME_SMW },
        { "SPS", TXT_SAME_SPS },
        { "SSA", TXT_SAME_SSA },
        { "SSW", TXT_SAME_SSW },
        { "TOR", TXT_SAME_TOR },
        { "TOA", TXT_SAME_TOA },
        { "TRW", TXT_SAME_TRW },
        { "TRA", TXT_SAME_TRA },
        { "TSW", TXT_SAME_TSW },
        { "TSA", TXT_SAME_TSA },
        { "VOW", TXT_SAME_VOW },
        { "WSW", TXT_SAME_WSW },
        { "WSA", TXT_SAME_WSA },
        { "EWA", TXT_SAME_EWA },
        { "FSW", TXT_SAME_FSW },
        { "FZW", TXT_SAME_FZW },
        { "SQW", TXT_SAME_SQW },
        { "WFW", TXT_SAME_WFW },
        { "WFA", TXT_SAME_WFA },
    };
    for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++)
        if (!memcmp(code, names[i].code, 3)) return ui_tr(names[i].id);
    return same_event_name(code);
}
static const char *wx_org_name(const char *code)
{
    static const struct { char code[4]; ui_text_id_t id; } names[] = {
        { "WXR", TXT_SAME_ORG_WXR },
        { "CIV", TXT_SAME_ORG_CIV },
        { "EAS", TXT_SAME_ORG_EAS },
        { "PEP", TXT_SAME_ORG_PEP },
    };
    for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++)
        if (!memcmp(code, names[i].code, 3)) return ui_tr(names[i].id);
    return same_org_name(code);
}
static int wx_lines(const char *s, const font_t *f, int y, color_t c, color_t bg)	// centred, on two lines at the space that fits best; the next y
{
	char a[96]; int n = utf8_prefix_len(s, sizeof a - 1), best = -1, bw = 9999;
	memcpy(a, s, (size_t)n); a[n] = 0;
	int lh = f == &f_big ? 32 : f == &f_small ? 20 : f == &f_tiny ? 16 : 24;
	if (gfx_text_w(f, a) <= 196) { gfx_text_c(f, SAFE_W / 2, y, a, c, bg); return y + lh + 2; }
	for (int i = 1; i < n; i++) {		// the break that makes the wider line narrowest
		if (a[i] != ' ') continue;
		a[i] = 0; int w1 = gfx_text_w(f, a), w2 = gfx_text_w(f, a + i + 1); a[i] = ' ';
		int w = w1 > w2 ? w1 : w2;
		if (w < bw) { bw = w; best = i; }
	}
	if (best < 0 || bw > 196) {
		if (f != &f_small && f != &f_tiny) return wx_lines(s, &f_small, y, c, bg);
		if (f == &f_small && ui_language_get() != UI_LANG_EN) return wx_lines(s, &f_tiny, y, c, bg);
		text_fit(f, 12, y, a, c, bg, SAFE_W - 24); return y + lh + 4;
	}	// too wide: the smaller font
	a[best] = 0;
	gfx_text_c(f, SAFE_W / 2, y, a, c, bg); gfx_text_c(f, SAFE_W / 2, y + lh, a + best + 1, c, bg);
	return y + 2 * lh + 2;
}
// an alert in full, on a card or on the alert screen: what, from whom, when, where, the sender
static void wx_alert_body(const same_msg_t *m, int mine, int y, color_t fg, color_t bg)
{
	char t[80], *p;
	const char *nm = wx_event_name(m->ev);
	if (!nm) { p = put_s(t, "SAME "); put_s(p, m->ev); nm = t; }
	y = wx_lines(nm, &f_med, y, fg, bg);
	const char *o = wx_org_name(m->org);
	gfx_text_c(gfx_text_w(&f_small, o[0] ? o : m->org) > 204 ? &f_tiny : &f_small, SAFE_W / 2, y, o[0] ? o : m->org, fg, bg); y += 22;
	*wx_put_when(t, m) = 0; gfx_text_c(&f_small, SAFE_W / 2, y, t, fg, bg); y += 22;
	p = put_s(t, mine && wx_ncodes() ? ui_tr(TXT_WX_FOR_AREA) : m->nloc_sent == 1 ? ui_tr(TXT_WX_AREA) : ui_tr(TXT_WX_AREAS));
	if (!(mine && wx_ncodes())) for (int i = 0; i < m->nloc && i < 3; i++) { if (i) *p++ = ' '; p = put_code(p, m->loc[i]); }
	if (m->nloc_sent > 3 && !(mine && wx_ncodes())) { p = put_s(p, " +"); p = put_u(p, m->nloc_sent - 3, 1, ' '); }
	*p = 0; gfx_text_c(&f_tiny, SAFE_W / 2, y, t, fg, bg); y += 16;
	p = put_s(t, ui_tr(TXT_WX_BY)); put_s(p, m->sender); gfx_text_c(&f_tiny, SAFE_W / 2, y, t, fg, bg);
}
// ---- the pages ----
static void wx_page_title(void)
{
	static const ui_text_id_t nm[WXP_N] = { TXT_VAL_WEATHER, TXT_WX_ALERTS, TXT_WX_APRS, TXT_WX_ALERT_AREA };
	app_title(ui_tr(nm[wx_page]));
	gfx_fill(0, 286, SAFE_W, 24, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 290, ui_tr(TXT_WX_PAGE_HINT), C_DIM, C_BG);
}
static int wx_listening(int i) { return rv.hz == zone_chan(0, WX_FIRST + i)->rx; }
static void wx_noaa_row(int i)
{
	char t[16];
	int y = 54 + i * 28, sel = i == wx_i;
	color_t bg = sel ? C_SELBG : C_CARD;
	const chan_t *c = zone_chan(0, WX_FIRST + i);
	// 1.5: each part of the row painted once (it was cleared and drawn again every second: issue #74)
	char f[16];
	t[0] = 'W'; t[1] = 'X'; t[2] = (char)('1' + i); t[3] = 0;	// (the zone lists them in the NWS order: WX1 162.550 .. WX7 162.525)
	put_freq(f, c->rx, 3);
	{ gfx_item_t it[2] = { { &f_small, 16, (int16_t)(y + 4), SEL_TX(wx_listening(i) ? C_CYAN : C_TEXT, sel), t }, { &f_small, 56, (int16_t)(y + 4), SEL_TX(wx_listening(i) ? C_CYAN : C_DIM, sel), f } };
	  gfx_text_panel(10, y, 112, 27, bg, it, 2); }
	int d = wx_dbm[i], s = sc_seg_of(d);
	gfx_fill(122, y, 45, 9, bg); gfx_fill(122, y + 18, 45, 9, bg);
	for (int k = 0; k < 9; k++) { gfx_fill(122 + k * 5, y + 9, 4, 9, k <= s ? s_col[k] : gfx_blend(s_col[k], bg, 2)); gfx_fill(126 + k * 5, y + 9, 1, 9, bg); }
	char *p = t;
	if (d <= -160) put_s(p, "--");
	else { *p++ = 'S'; if (s <= 8) { *p++ = (char)('1' + (s < 0 ? -1 : s)); *p = 0; } else { *p++ = '9'; *p++ = '+'; put_u(p, (uint32_t)((s - 8) * 10), 1, ' '); } }
	gfx_text_box(&f_small, 167, y, 43, 27, 39 - gfx_text_w(&f_small, t), 4, t, SEL_TX(s >= 0 ? s_col[s < 14 ? s : 14] : C_DIM, sel), bg);
}
static void wx_noaa_draw(int full)
{
	if (full) {
		gfx_round(CARD_X, 50, CARD_W, 7 * 28 + 8, 12, C_CARD, C_BG);
		gfx_fill(0, 258, SAFE_W, 28, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 262, ui_tr(TXT_WX_LISTEN_HINT), C_DIM, C_BG);
	}
	for (int i = 0; i < 7; i++) wx_noaa_row(i);
}
static void wx_alerts_draw(int full)
{
	char t[80], *p;
	if (wx_detail) {
		gfx_round(CARD_X, 52, CARD_W, 200, 14, C_CARD, C_BG);
		const same_msg_t *m = &wx_hist[wx_i];
		wx_alert_body(m, wx_hist_mine[wx_i], 62, wx_hist_mine[wx_i] ? wx_level_col(same_event_level(m->ev)) : C_DIM, C_CARD);
		gfx_fill(0, 258, SAFE_W, 28, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 262, ui_tr(TXT_PAGER_BACK_LIST), C_DIM, C_BG);
		return;
	}
	(void)full;
	gfx_fill(0, 50, SAFE_W, 236, C_BG);
	if (!wx_hist_n) { empty_card_at(LIST_Y, IC_WEATHER, C_ORANGE, ui_tr(TXT_WX_NO_ALERTS), ui_tr(TXT_WX_HEADERS), ui_tr(TXT_WX_SHOW_HERE)); }
	for (int i = 0; i < wx_hist_n && i < 5; i++) {
		const same_msg_t *m = &wx_hist[i];
		int y = 52 + i * 41, sel = i == wx_i;
		color_t bg = sel ? C_SELBG : C_CARD;
		gfx_round(CARD_X, y, CARD_W, 39, 10, bg, C_BG);
		const char *nm = wx_event_name(m->ev);
		if (!nm) { p = put_s(t, "SAME "); put_s(p, m->ev); nm = t; }
		if (ui_language_get() != UI_LANG_EN && gfx_text_w(&f_tiny, nm) > 188)
            text_fit(&f_tiny, 16, y + 2, nm, SEL_TX(wx_hist_mine[i] ? wx_level_col(same_event_level(m->ev)) : C_DIM, sel), bg, 204);
        else gfx_text(gfx_text_w(&f_small, nm) > 190 ? &f_tiny : &f_small, 16, y + 2, nm, SEL_TX(wx_hist_mine[i] ? wx_level_col(same_event_level(m->ev)) : C_DIM, sel), bg);	// (a long name smaller)
		p = wx_put_when(t, m); p = put_s(p, "  ");
		p = wx_hist_mine[i] ? wx_put_where(p, m, 1) : put_s(p, ui_tr(TXT_WX_OTHER_AREA));
		*p = 0;
		gfx_text(&f_tiny, 16, y + 22, t, SEL_TX(C_DIM, sel), bg);
	}
	gfx_fill(0, 258, SAFE_W, 28, C_BG);
	if (wx_hist_n) gfx_text_c(&f_tiny, SAFE_W / 2, 262, ui_tr(TXT_WX_ALERT_FULL), C_DIM, C_BG);
}
static int wx_aprs_list(int16_t *out)	// the APRS weather stations, nearest first; how many
{
	int n = 0;
	int32_t la = gps.fix ? gps.lat_e5 : saved.last_lat, lo = gps.fix ? gps.lon_e5 : saved.last_lon;
	int pos = gps.fix || saved.last_lat != 0x7FFFFFFF;
	uint32_t d[NSTATIONS];
	for (int i = 0; i < nstations; i++) {
		const station_t *s = &stations[i];
		if (!(s->flags & ST_WX) || (s->flags & ST_KILLED)) continue;
		uint32_t m = pos && s->lat_e5 != 0x7FFFFFFF ? geo_metres_e5(la, lo, s->lat_e5, s->lon_e5) : 0xFFFFFFFFu;
		int j = n++;
		while (j > 0 && d[j - 1] > m) { d[j] = d[j - 1]; out[j] = out[j - 1]; j--; }
		d[j] = m; out[j] = (int16_t)i;
	}
	return n;
}
static void wx_aprs_draw(int full)
{
	char t[64], *p;
	int16_t ix[NSTATIONS]; int n = wx_aprs_list(ix);
	int32_t la = gps.fix ? gps.lat_e5 : saved.last_lat, lo = gps.fix ? gps.lon_e5 : saved.last_lon;
	(void)full;
	gfx_fill(0, 50, SAFE_W, 236, C_BG);
	if (!n) { char lt[32]; p = put_s(lt, ui_tr(TXT_WX_LISTENING)); put_freq(p, radio_aprs_hz(), 3); empty_card_at(LIST_Y, IC_WEATHER, C_CYAN, ui_tr(TXT_WX_NO_APRS), lt, 0); }
	if (wx_i >= n) wx_i = (uint8_t)(n ? n - 1 : 0);
	int top = wx_i >= 5 ? wx_i - 4 : 0;
	for (int r = 0; r < 5 && top + r < n; r++) {
		const station_t *s = &stations[ix[top + r]];
		int y = 52 + r * 41, sel = top + r == wx_i;
		color_t bg = sel ? C_SELBG : C_CARD;
		gfx_round(CARD_X, y, CARD_W, 39, 10, bg, C_BG);
		gfx_text(&f_small, 16, y + 2, s->call, SEL_TX(C_TEXT, sel), bg);
		if (s->lat_e5 != 0x7FFFFFFF && (gps.fix || saved.last_lat != 0x7FFFFFFF)) {
			uint32_t m = geo_metres_e5(la, lo, s->lat_e5, s->lon_e5);
			p = put_dist10(t, (m + 50) / 100 > 99999 ? 99999 : (m + 50) / 100); *p++ = ' '; *put_u(p, (uint32_t)geo_bearing_e5(la, lo, s->lat_e5, s->lon_e5), 3, '0') = 0;
			gfx_text_r(&f_small, 206, y + 2, t, SEL_TX(C_DIM, sel), bg);
		}
		p = t;
		if (s->wx_temp != APRS_NOTEMP) {
			if (ui_units() == 2) {		// whole degrees, as APRS sends them (65 F went through 18.3 C and came back 64.9)
				int n = s->wx_temp * 18 + 3200, f = n >= 0 ? (n + 50) / 100 : -((-n + 50) / 100);
				if (f < 0) { *p++ = '-'; f = -f; }
				p = put_u(p, (uint32_t)f, 1, ' '); p = put_s(p, " F  ");
			} else { p = put_fix(p, s->wx_temp, 1); p = put_s(p, " C  "); }
		}
		if (s->wx_hum >= 0) { p = put_u(p, (uint32_t)s->wx_hum, 1, ' '); p = put_s(p, "%  "); }
		if (s->wx_wind != 255) {
			static const ui_text_id_t c8[8] = { TXT_DIR_N, TXT_DIR_NE, TXT_DIR_E, TXT_DIR_SE, TXT_DIR_S, TXT_DIR_SW, TXT_DIR_W, TXT_DIR_NW };
			if (!s->wx_wind) p = put_s(p, ui_tr(TXT_WX_CALM));
			else { if (s->wx_dir >= 0) { p = put_s(p, ui_tr(c8[((s->wx_dir + 22) % 360) / 45])); *p++ = ' '; } p = put_speed(p, (uint32_t)s->wx_wind * 10); p = put_s(p, "  "); }
		}
		if (s->wx_press > 0) { p = put_u(p, (uint32_t)(s->wx_press + 5) / 10, 1, ' '); p = put_s(p, " hPa"); }
		*p = 0;
		gfx_text(&f_tiny, 16, y + 22, t[0] ? t : ui_tr(TXT_WX_STATION), SEL_TX(C_DIM, sel), bg);
	}
	gfx_fill(0, 258, SAFE_W, 28, C_BG);
	if (n) gfx_text_c(&f_tiny, SAFE_W / 2, 262, ui_tr(TXT_WX_APRS_CARD), C_DIM, C_BG);
}
static void wx_area_draw(int full)
{
	char t[24];
	(void)full;
	gfx_fill(0, 50, SAFE_W, 236, C_BG);
	gfx_round(CARD_X, 52, CARD_W, WX_CODES * 30 + 8, 12, C_CARD, C_BG);
	for (int k = 0; k < WX_CODES; k++) {
		int y = 56 + k * 30, sel = k == wx_i;
		color_t bg = sel ? C_SELBG : C_CARD;
		gfx_fill(10, y, 200, 29, bg);
		char *p = put_s(t, ui_tr(TXT_WX_CODE)); put_u(p, (uint32_t)k + 1, 1, ' ');
		gfx_text(&f_small, 16, y + 5, t, SEL_TX(C_DIM, sel), bg);
		if (sel && wx_edit_n) { memcpy(t, wx_edit, wx_edit_n); for (int i = wx_edit_n; i < 6; i++) t[i] = '_'; t[6] = 0; gfx_text_r(&f_med, 204, y + 2, t, SEL_TX(C_ORANGE, sel), bg); }
		else if (wx_code(k)) { *put_code(t, wx_code(k)) = 0; gfx_text_r(&f_med, 204, y + 2, t, SEL_TX(C_TEXT, sel), bg); }
		else gfx_text_r(&f_small, 204, y + 5, ui_tr(TXT_DIAG_NONE), SEL_TX(C_DIM, sel), bg);
	}
	int y = 56 + WX_CODES * 30 + 12;
	gfx_text_c(&f_small, SAFE_W / 2, y, wx_ncodes() ? ui_tr(TXT_WX_ONLY_CODES) : ui_tr(TXT_WX_ALL_CODES), wx_ncodes() ? C_GREEN : C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, y + 24, ui_tr(TXT_WX_COUNTY), C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, y + 40, "weather.gov/nwr/counties", C_DIM, C_BG);
	gfx_fill(0, 258, SAFE_W, 28, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 262, ui_tr(TXT_WX_CODE_HINT), C_DIM, C_BG);
}
void weather_draw(void)
{
	wx_page_title();
	if (wx_page == WXP_NOAA) wx_noaa_draw(1);
	else if (wx_page == WXP_ALERTS) wx_alerts_draw(1);
	else if (wx_page == WXP_APRS) wx_aprs_draw(1);
	else wx_area_draw(1);
}
void weather_open(void)
{
	ui_toast(ui_tr(TXT_WX_FIND_STATION));
	int best = 0;
	for (int i = 0; i < 7; i++) {
		wx_dbm[i] = (int16_t)radio_measure(zone_chan(0, WX_FIRST + i)->rx);
		if (wx_dbm[i] > wx_dbm[best]) best = i;
	}
	ui_overlay_hold(0);
	wx_detail = 0; wx_edit_n = 0; wx_i = (uint8_t)best; wx_page = WXP_NOAA;
	if (wx_dbm[best] >= -118) radio_select(0, WX_FIRST + best);	// a NOAA station is heard: on it, as before
	else {					// none here (outside North America): back where it was, the APRS weather if any
		radio_select(radio_zone(), radio_index());
		int16_t ix[NSTATIONS];
		if (wx_aprs_list(ix)) { wx_page = WXP_APRS; wx_i = 0; }
	}
}
void weather_key(int k)
{
	if (k == K_P1 || k == K_P2) { wx_page = (uint8_t)((wx_page + (k == K_P2 ? 1 : WXP_N - 1)) % WXP_N); wx_i = 0; wx_detail = 0; wx_edit_n = 0; weather_draw(); return; }
	if (wx_page == WXP_NOAA) {
		if (k == K_OK) { radio_select(0, WX_FIRST + wx_i); ui_open_home(); return; }
		if (k == K_UP || k == K_DOWN) { wx_i = (uint8_t)((wx_i + (k == K_DOWN ? 1 : 6)) % 7); radio_select(0, WX_FIRST + wx_i); wx_noaa_draw(0); }
	} else if (wx_page == WXP_ALERTS) {
		if (wx_detail) return;
		if (k == K_OK && wx_hist_n) { wx_detail = 1; wx_alerts_draw(1); }
		else if ((k == K_UP || k == K_DOWN) && wx_hist_n) { int n = wx_hist_n < 5 ? wx_hist_n : 5; wx_i = (uint8_t)((wx_i + (k == K_DOWN ? 1 : n - 1)) % n); wx_alerts_draw(0); }
	} else if (wx_page == WXP_APRS) {
		int16_t ix[NSTATIONS]; int n = wx_aprs_list(ix);
		if (k == K_OK && n) { aprs_show_card(ix[wx_i]); return; }
		if ((k == K_UP || k == K_DOWN) && n) { wx_i = (uint8_t)((wx_i + (k == K_DOWN ? 1 : n - 1)) % n); wx_aprs_draw(0); }
	} else {
		if (k == K_UP || k == K_DOWN) { wx_i = (uint8_t)((wx_i + (k == K_DOWN ? 1 : WX_CODES - 1)) % WX_CODES); wx_edit_n = 0; }
		else if (k >= K_0 && k <= K_9 && wx_edit_n < 6) {
			wx_edit[wx_edit_n++] = (char)('0' + (k - K_0));
			if (wx_edit_n == 6) { uint32_t v = 0; for (int i = 0; i < 6; i++) v = v * 10 + (uint32_t)(wx_edit[i] - '0'); wx_set_code(wx_i, v); wx_edit_n = 0; ui_toast(ui_tr(TXT_WX_CODE_SAVED)); }
		}
		else if (k == K_STAR) { if (wx_edit_n) wx_edit_n--; }
		else if (k == K_HASH) { wx_set_code(wx_i, 0); wx_edit_n = 0; }
		else return;
		wx_area_draw(0);
	}
}
int weather_back(void)		// Back: out of an alert's page, or out of a code being typed (1)
{
	if (wx_page == WXP_ALERTS && wx_detail) { wx_detail = 0; weather_draw(); return 1; }
	if (wx_page == WXP_AREA && wx_edit_n) { wx_edit_n = 0; wx_area_draw(0); return 1; }
	return 0;
}
// every tick: a SAME header that came in; the levels; the pages that change by themselves
void weather_tick(uint32_t ms)
{
	same_msg_t m;
	if (wx_cur_age < 0xFFFFFFFFu - ms) wx_cur_age += ms;
	if (same_poll(&m)) {
		uint32_t mine[WX_CODES]; for (int k = 0; k < WX_CODES; k++) mine[k] = wx_code(k);
		int yours = same_matches(&m, mine, WX_CODES);
		for (int i = WX_HIST - 1; i > 0; i--) { wx_hist[i] = wx_hist[i - 1]; wx_hist_mine[i] = wx_hist_mine[i - 1]; }
		wx_hist[0] = m; wx_hist_mine[0] = (uint8_t)yours; if (wx_hist_n < WX_HIST) wx_hist_n++;
		if (!yours) radio_wx_quiet(120000);	// not for you: the 1050 Hz tone after it doesn't sound either
		else if (same_event_level(m.ev) > 0) { wx_cur_age = 0; if (radio_wx_alert()) weather_alert_draw(); else radio_wx_alert_start(rf.hz); }
		if (ui_is_app(A_WEATHER) && wx_page == WXP_ALERTS && !wx_detail) wx_alerts_draw(0);
	}
	if (!(ui_is_app(A_WEATHER))) return;
	static uint32_t t, tp; static uint16_t sig;
	if ((t += ms) < 500) return;
	t = 0;
	if (wx_page == WXP_NOAA) {
		for (int i = 0; i < 7; i++) if (wx_listening(i)) wx_dbm[i] = (int16_t)rf_level();
		if ((tp += 500) >= 4000) { tp = 0; wx_peek = (uint8_t)((wx_peek + 1) % 7); if (!wx_listening(wx_peek)) { int d = radio_peek(zone_chan(0, WX_FIRST + wx_peek)->rx); if (d > -200) wx_dbm[wx_peek] = (int16_t)d; } }
		wx_noaa_draw(0);
	} else if (wx_page == WXP_APRS && !wx_detail) {
		uint16_t s = 0; for (int i = 0; i < nstations; i++) s = (uint16_t)(s * 31 + stations[i].count + (stations[i].flags & ST_WX));
		if (s != sig) { sig = s; wx_aprs_draw(0); }
	}
}

// ---- the weather alert: a full screen, a chime every 3 s, any key ends it ----
static uint32_t wxa_chime;
void weather_alert_draw(void)
{
	const same_msg_t *m = wx_alert_msg();	// what its SAME header said, when one came
	if (m) {
		color_t c = wx_level_col(same_event_level(m->ev)); if (c == C_DIM) c = C_ORANGE;
		gfx_clear(C_BG);
		gfx_round(CARD_X, 40, CARD_W, 222, 18, c, C_BG);
		gfx_icon(SAFE_W / 2 - 15, 50, icons[IC_WEATHER], ICON_SIZE, C_WHITE, c);
		wx_alert_body(m, wx_hist_mine[0], 92, C_WHITE, c);
		char t[48], *p = put_s(t, "NOAA "); p = put_freq(p, radio_wx_alert_hz(), 3);
		gfx_text_c(&f_tiny, SAFE_W / 2, 242, t, C_WHITE, c);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, ui_tr(TXT_WX_ALERT_BACK), C_DIM, C_BG);
		return;
	}
	gfx_clear(C_BG);
	gfx_round(CARD_X, 40, CARD_W, 210, 18, C_ORANGE, C_BG);
	gfx_icon(SAFE_W / 2 - 15, 56, icons[IC_WEATHER], ICON_SIZE, C_WHITE, C_ORANGE);
	gfx_text_c(&f_big, SAFE_W / 2, 100, ui_tr(TXT_WX_BIG_WEATHER), C_WHITE, C_ORANGE);
	gfx_text_c(&f_big, SAFE_W / 2, 134, ui_tr(TXT_WX_BIG_ALERT), C_WHITE, C_ORANGE);
	char t[80], *p = put_s(t, "NOAA "); p = put_freq(p, radio_wx_alert_hz(), 3);
	gfx_text_c(&f_small, SAFE_W / 2, 178, t, C_WHITE, C_ORANGE);
	gfx_text_c(&f_small, SAFE_W / 2, 204, ui_tr(TXT_WX_ALERT_TONE), C_WHITE, C_ORANGE);
	gfx_text_c(&f_tiny, SAFE_W / 2, 270, ui_tr(TXT_WX_ALERT_BACK), C_DIM, C_BG);
}
void weather_alert_tick(uint32_t ms)
{
	static int was;
	int on = radio_wx_alert();
	if (on && !was) { backlight(1); ui_show_weather_alert(); wxa_chime = 3000; }
	was = on;
	if (on && (wxa_chime += ms) >= 3000) { wxa_chime = 0; beep_tone(1050, 300); beep_tone(0, 100); beep_tone(1050, 300); beep_done(); }
}


void weather_alert_dismiss(void) { radio_wx_alert_dismiss(); ui_open_home(); }
