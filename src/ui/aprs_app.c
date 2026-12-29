// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS (the map: WaveX 1.1.3)
#include "aprs_app.h"
#include "aprs.h"
#include "aprs_fmt.h"
#include "afsk.h"
#include "ax25.h"
#include "board.h"
#include "boot.h"
#include "c7000.h"
#include "chrome.h"
#include "draw.h"
#include "fmath.h"
#include "fonts.h"
#include "format.h"
#include "geo.h"
#include "gps.h"
#include "icons.h"
#include "mini.h"
#include "morse.h"
#include "navigation.h"
#include "overlay.h"
#include "preferences.h"
#include "radio.h"
#include "rf.h"
#include "route.h"
#include "settings.h"
#include "ui.h"
#include "language.h"

// WaveX DM-32, the APRS app: the stations heard, a station's card, messages, the map, Setup.
//   List: OK a station's card  1 messages  9 Setup  0 map  P2 beacon now  # beacon timer  * your callsign
//   Card: OK or 1 a message to it  Up/Down the next station  Back the list
//   Messages: digits type  # delete  * who to  Up/Down the stations that take messages  P1/P2 quick texts  OK send
//   Setup: Up/Down a row  OK/P2 the next value  P1 the one before  Back saves; Symbol: a grid to pick from;
//          Emergency: OK twice starts Mic-E Emergency beacons every minute, OK stops them

static const ui_text_id_t v_beacon[] = { TXT_VAL_OFF, TXT_APRS_VALUE_5_MIN, TXT_APRS_VALUE_10_MIN, TXT_APRS_VALUE_30_MIN, TXT_APRS_BK_AFTER_TX, TXT_APRS_BK_SMART, TXT_APRS_EMERGENCY, TXT_APRS_VALUE_30_S, TXT_APRS_VALUE_1_MIN, TXT_APRS_VALUE_2_MIN, TXT_APRS_VALUE_3_MIN, TXT_APRS_VALUE_15_MIN, TXT_APRS_VALUE_20_MIN, TXT_APRS_VALUE_60_MIN };
// (EA7JRS, PR #220) cycle the interval: Off, 2/3/5/10/15/20/30/60 min, After TX, Smart (6 = emergency is set by the alarm, not cycled here)
// 1.8: not the 30 s and 1 min steps of PR #220: that often loads the APRS network (2 min is the shortest here)
static uint8_t beacon_next(uint8_t m) { static const uint8_t ord[11] = { 0, 9, 10, 1, 2, 11, 12, 3, 13, 4, 5 }; for (int i = 0; i < 11; i++) if (ord[i] == m) return ord[(i + 1) % 11]; return 0; }
enum { AV_LIST, AV_INFO, AV_MSGS, AV_SETUP, AV_EDIT, AV_SYM, AV_GROUP, AV_BEACON };
static struct {
	ui_list_t *list;
	int call_edit, call_len, tap_key, tap_n;
	uint32_t tap_ms;
	int view, edit_return;
} aprs_ui = { .edit_return = AV_LIST };

void aprs_ui_init(ui_list_t *list) { aprs_ui.list = list; }
static int aprs_map_team;		// the map with only the group's stations: the GM radar
static int aprs_map, aprs_range;	// 1.1.3: the map (0); aprs_range: index into map_km (0: automatic)
static int aprs_info_i;			// the station on the card
static char aprs_to[10], aprs_comp[68];
static int aprs_clen;
static char *aed_buf; static int aed_max, aed_kind;	// AV_EDIT: 0 a text (comment, status), 1 a callsign
static const char *aed_title;
static int aed_tapkey = -1, aed_tapi;

// Localize decoder-generated names at the display boundary. On-air data stays unchanged.
static const char *aprs_symbol_label(char t, char c)
{
	static const ui_text_id_t ids[] = {
		TXT_APRS_SYM_POLICE_STATION, TXT_APRS_SYM_DIGIPEATER, TXT_APRS_SYM_PHONE, TXT_APRS_SYM_DX_CLUSTER,
		TXT_APRS_SYM_HF_GATEWAY, TXT_APRS_SYM_SMALL_AIRCRAFT, TXT_APRS_SYM_MOBILE_SATELLITE, TXT_APRS_SYM_SNOWMOBILE,
		TXT_APRS_SYM_RED_CROSS, TXT_APRS_SYM_HOUSE, TXT_APRS_SYM_DOT, TXT_APRS_SYM_CAMPGROUND,
		TXT_APRS_SYM_MOTORCYCLE, TXT_APRS_SYM_RAILROAD, TXT_APRS_SYM_CAR, TXT_APRS_SYM_SERVER,
		TXT_APRS_SYM_HURRICANE, TXT_APRS_SYM_AID_STATION, TXT_APRS_SYM_EYEBALL, TXT_APRS_SYM_BALLOON,
		TXT_APRS_SYM_POLICE_CAR, TXT_APRS_SYM_RV, TXT_APRS_SYM_SHUTTLE, TXT_APRS_SYM_BUS,
		TXT_APRS_SYM_HELICOPTER, TXT_APRS_SYM_YACHT, TXT_APRS_SYM_PERSON, TXT_APRS_SYM_DF_TRIANGLE,
		TXT_APRS_SYM_LARGE_AIRCRAFT, TXT_APRS_SYM_WEATHER_STATION, TXT_APRS_SYM_AMBULANCE, TXT_APRS_SYM_BICYCLE,
		TXT_APRS_SYM_FIRE_TRUCK, TXT_APRS_SYM_GLIDER, TXT_APRS_SYM_HOSPITAL, TXT_APRS_SYM_JEEP,
		TXT_APRS_SYM_TRUCK, TXT_APRS_SYM_NODE, TXT_QV_REPEATER, TXT_APRS_SYM_SHIP,
		TXT_APRS_SYM_TRUCK_18_WHEELS, TXT_APRS_SYM_VAN, TXT_APRS_SYM_WATER_STATION, TXT_APRS_SYM_HOUSE_WITH_YAGI,
		TXT_APRS_SYM_EOC, TXT_APRS_SYM_INCIDENT_POST, TXT_APRS_SYM_FIRE_STATION, TXT_APRS_SYM_HORSE,
		TXT_APRS_SYM_IOTA, TXT_APRS_SYM_LAPTOP, TXT_APRS_SYM_MIC_E_REPEATER, TXT_APRS_SYM_DOG,
		TXT_APRS_SYM_TRUCK_STOP, TXT_APRS_SYM_SHELTER, TXT_APRS_SYM_HOTEL, TXT_APRS_SYM_SCHOOL,
		TXT_APRS_SYM_NTS_STATION, TXT_APRS_SYM_DISH_ANTENNA, TXT_APRS_SYM_MAILBOX, TXT_APRS_SYM_TCP_IP,
		TXT_APRS_SYM_CANOE, TXT_APRS_SYM_TRACTOR, TXT_APRS_SYM_GRID_SQUARE, TXT_APRS_SYM_CIRCLE,
		TXT_APRS_SYM_NWS_SITE, TXT_GW_GATEWAY, TXT_APRS_SYM_HOUSE_HF_ANTENNA, TXT_APRS_SYM_WEATHER_SITE,
		TXT_APRS_SYM_RED_DIAMOND, TXT_APRS_SYM_RED_TRIANGLE, TXT_APRS_SYM_SUV, TXT_APRS_SYM_EMERGENCY,
		TXT_APRS_SYM_SMALL_CIRCLE, TXT_APRS_SYM_LIGHTHOUSE, TXT_APRS_SYM_NAVIGATION_BUOY, TXT_APRS_SYM_ROCKET,
		TXT_APRS_SYM_WALL_CLOUD, TXT_APRS_SYM_SATELLITE, TXT_APRS_SYM_STATION
	};
    const char *s = aprs_sym_name(t, c);
    for (unsigned i = 0; i < sizeof ids / sizeof ids[0]; i++)
        if (!strcmp(s, ui_tr_english(ids[i]))) return ui_tr(ids[i]);
    return s;
}
static const char *aprs_hold_label(const char *hold)
{
    static const ui_text_id_t ids[] = { TXT_APRS_HOLD_OFF_TURNS_IT_ON, TXT_APRS_HOLD_NO_CALLSIGN_SETS_IT, TXT_APRS_HOLD_AFTER_YOU_TRANSMIT, TXT_APRS_HOLD_WAITING_FOR_A_GPS_FIX, TXT_APRS_HOLD_POOR_FIX_HDOP_OVER_5 };
    const char *s = hold;
    for (unsigned i = 0; i < sizeof ids / sizeof ids[0]; i++)
        if (!strcmp(s, ui_tr_english(ids[i]))) return ui_tr(ids[i]);
    return s;
}
static const char *aprs_generated_label(const char *text)
{
    static const ui_text_id_t ids[] = { TXT_APRS_MICE_OFF_DUTY, TXT_APRS_MICE_EN_ROUTE, TXT_APRS_MICE_IN_SERVICE, TXT_APRS_MICE_RETURNING, TXT_APRS_MICE_COMMITTED, TXT_APRS_MICE_SPECIAL, TXT_APRS_MICE_PRIORITY, TXT_APRS_MICE_EMERGENCY, TXT_VAL_CUSTOM, TXT_APRS_META_M17_MOBILE, TXT_APRS_META_M17_FIXED, TXT_APRS_META_M17_GNSS };
    const char *s = text;
    for (unsigned i = 0; i < sizeof ids / sizeof ids[0]; i++)
        if (!strcmp(s, ui_tr_english(ids[i]))) return ui_tr(ids[i]);
    return s;
}

static const char *aprs_station_text(const station_t *st)
{
    return st->flags & ST_LOCAL_TEXT ? aprs_generated_label(st->text) : st->text;
}
static const ui_text_id_t mice_labels[9] = { TXT_APRS_MICE_OFF_DUTY, TXT_APRS_MICE_EN_ROUTE, TXT_APRS_MICE_IN_SERVICE, TXT_APRS_MICE_RETURNING, TXT_APRS_MICE_COMMITTED, TXT_APRS_MICE_SPECIAL, TXT_APRS_MICE_PRIORITY, TXT_APRS_MICE_EMERGENCY, TXT_VAL_CUSTOM };
static const ui_text_id_t sb_labels[N_SB] = { TXT_APRS_SB_STANDARD, TXT_APRS_SB_WALKING, TXT_APRS_SB_CYCLING, TXT_APRS_SB_DRIVING, TXT_APRS_SB_SAILING };

static char *aprs_put_dist(char *p, const station_t *st)		// "12.3 km" / "6.6 nm" / "7.6 mi"
{
	return put_dist10(p, miles10(st->lat_e5, st->lon_e5) * 1609 / 1000);
}
static int aprs_bearing(const station_t *st)				// degrees from you, 0..359 (great circle, geo.h)
{
	return geo_bearing_e5(gps.lat_e5, gps.lon_e5, st->lat_e5, st->lon_e5);
}
static const char *aprs_compass(int d) { static const ui_text_id_t c[8] = { TXT_DIR_N, TXT_DIR_NE, TXT_DIR_E, TXT_DIR_SE, TXT_DIR_S, TXT_DIR_SW, TXT_DIR_W, TXT_DIR_NW }; return ui_tr(c[((d + 22) % 360) / 45]); }
static char *aprs_put_hm(char *p, int h, int m) { if (h > 23) return put_s(p, "--:--"); if (!ui_setting(SET_HOURS)->v) h = h % 12 ? h % 12 : 12; p = put_u(p, (uint32_t)h, 1, ' '); *p++ = ':'; return put_u(p, (uint32_t)m, 2, '0'); }
static char *put_ago(char *p, uint16_t at_min)	// 1.5: "now", "12 min ago", "3 h ago" (from minutes since power-on)
{
	uint16_t a = (uint16_t)(aprs_now_min() - at_min);
	if (!a) return put_s(p, ui_tr(TXT_UI_NOW));
	if (a < 120) { p = put_u(p, a, 1, ' '); return put_s(p, ui_tr(TXT_TIME_AGO_MIN)); }
	p = put_u(p, (uint32_t)a / 60, 1, ' '); return put_s(p, ui_tr(TXT_TIME_AGO_H));
}
// 1.5 (GitHub #75): when heard: the local time, or how long ago when the radio had no time then
static char *aprs_put_when(char *p, int h, int m, uint16_t at_min) { return h > 23 ? put_ago(p, at_min) : aprs_put_hm(p, h, m); }

// ---- the APRS symbols: WaveX's own pictures (aprs_syms.h, tools/gen_aprs_syms.py), white on a coloured disc ----
#include "aprs_syms.h"
static int aprs_sym(int x, int y, char t, char c, color_t bg)	// top left corner; 0 if the station sent no symbol
{
	if (c < '!' || c > '~' || x < 0 || y < 0 || x + APRS_SYM_N > SAFE_W || y + APRS_SYM_N > 310) return 0;
	int alt = t != '/';				// the alternate table, or an overlay character in its place
	uint8_t gl = alt ? aprs_sym_alt[c - '!'].gl : aprs_sym_prim[c - '!'].gl;
	color_t col = aprs_sym_col[alt ? aprs_sym_alt[c - '!'].col : aprs_sym_prim[c - '!'].col];
	const uint8_t *g = gl < APRS_GL_N ? aprs_gl[gl] : 0;
	color_t px[APRS_SYM_N];
	for (int r = 0, i = 0; r < APRS_SYM_N; r++) {
		for (int k = 0; k < APRS_SYM_N; k++, i++) {
			color_t v = gfx_blend(col, bg, (unsigned)(aprs_disc[i >> 2] >> (2 * (i & 3)) & 3) * 5);
			if (g) { unsigned w = g[i >> 2] >> (2 * (i & 3)) & 3; if (w) v = gfx_blend(RGB(255, 255, 255), v, w * 5); }
			px[k] = v;
		}
		disp_window(SAFE_X + x, SAFE_Y + y + r, APRS_SYM_N, 1);
		disp_push(px, APRS_SYM_N);
	}
	char ch[2] = { c, 0 };
	if (!g) gfx_text_c(&f_tiny, x + APRS_SYM_N / 2, y + 5, ch, RGB(255, 255, 255), col);	// no picture for this code: the code itself
	if ((t >= '0' && t <= '9') || (t >= 'A' && t <= 'Z')) {		// an overlay: its character in the corner
		ch[0] = t;
		circle(x + 18, y + 18, 13, RGB(20, 20, 22), bg);
		gfx_text_c(&f_tiny, x + 18, y + 11, ch, RGB(255, 255, 255), RGB(20, 20, 22));
	}
	return 1;
}
static void aprs_row_icon(int i, int x, int y, color_t bg)
{
	if (i >= nstations || !aprs_sym(x, y, stations[i].sym_t, stations[i].sym_c, bg)) gfx_fill(x, y, APRS_SYM_N, APRS_SYM_N, bg);
}

// ---- the list ----
static void aprs_row(int i, char *a, char *b)
{
	const station_t *st = &stations[i];
	char *p = a;
	if (st->flags & ST_EMERG) *p++ = '!';
	strcpy(p, st->call);
	if (st->lat_e5 != 0x7FFFFFFF && gps.fix) aprs_put_dist(b, st);
	else aprs_put_when(b, st->hour, st->minute, st->up_min);
}

// ---- the map (1.1.3): the stations heard around you, north up, with range rings ----
static const uint16_t map_km[] = { 0, 1, 2, 5, 10, 20, 50, 100, 200, 500 };
#define MAP_CX (SAFE_W / 2)
#define MAP_CY 166
#define MAP_R 96
static void aprs_map_draw(void)
{
	char t[80], *p;
	app_title(aprs_map_team ? ui_tr(TXT_APRS_GRP_RADAR) : ui_tr(TXT_APRS_MAP));
	gfx_fill(0, 52, SAFE_W, 268, C_BG);
	int have = gps.fix || saved.last_lat != 0x7FFFFFFF;
	int32_t mla = gps.fix ? gps.lat_e5 : saved.last_lat, mlo = gps.fix ? gps.lon_e5 : saved.last_lon;
	if (!have) { empty_card(IC_GPS, C_BLUE, ui_tr(TXT_APRS_NO_POS), ui_tr(TXT_APRS_MAP_NEED_FIX)); gfx_text_c(&f_tiny, SAFE_W / 2, 288, ui_tr(TXT_APRS_MAP_LIST), C_DIM, C_BG); return; }
	double kx = 111.32 * m_cos(mla / 1e5 * M_PI_D / 180.0), ky = 111.32;	// km per degree
	int km = aprs_range ? map_km[aprs_range] : 0;
	if (!km) {				// automatic: the farthest station with a position, rounded up
		double far = 0;
		for (int i = 0; i < nstations; i++) {
			if (stations[i].lat_e5 == 0x7FFFFFFF || (aprs_map_team && aprs_team_slot(stations[i].call) < 0)) continue;
			double dx = (stations[i].lon_e5 - mlo) / 1e5 * kx, dy = (stations[i].lat_e5 - mla) / 1e5 * ky, d = m_sqrt(dx * dx + dy * dy);
			if (d > far) far = d;
		}
		km = 500;
		for (int i = 1; i < (int)(sizeof map_km / sizeof map_km[0]); i++) if (map_km[i] >= far) { km = map_km[i]; break; }
	}
	for (int r = 1; r <= 2; r++) {		// the rings: full range and half; a cross through you
		int rad = MAP_R * r / 2, px = MAP_CX + rad, py = MAP_CY;
		for (int k = 1; k <= 32; k++) {
			double a = k * 2.0 * M_PI_D / 32.0;
			int x = MAP_CX + (int)(rad * m_cos(a)), y = MAP_CY - (int)(rad * m_sin(a));
			line(px, py, x, y, 1, C_SEP); px = x; py = y;
		}
	}
	line(MAP_CX - MAP_R, MAP_CY, MAP_CX + MAP_R, MAP_CY, 1, C_GROUP);
	line(MAP_CX, MAP_CY - MAP_R, MAP_CX, MAP_CY + MAP_R, 1, C_GROUP);
	gfx_text_c(&f_tiny, MAP_CX, MAP_CY - MAP_R - 14, ui_tr(TXT_DIR_N), C_RED, C_BG);
	{ int u = ui_units(); uint32_t v = u == 2 ? (uint32_t)km * 621 / 1000 : u == 1 ? (uint32_t)km * 540 / 1000 : (uint32_t)km;
	  p = put_u(t, v ? v : 1, 1, ' '); put_s(p, unit_dist[u]); }
	gfx_text(&f_tiny, MAP_CX + MAP_R - 30, MAP_CY + 4, t, C_DIM, C_BG);
	circle(MAP_CX, MAP_CY, 7, C_CYAN, C_BG);	// you
	int shown = 0;
	for (int i = nstations - 1; i >= 0; i--) {	// the selected one last, on top
		int j = i == 0 ? aprs_ui.list->selected : (i == aprs_ui.list->selected ? 0 : i);
		const station_t *st = &stations[j];
		if (st->lat_e5 == 0x7FFFFFFF || (aprs_map_team && aprs_team_slot(st->call) < 0)) continue;
		double dx = (st->lon_e5 - mlo) / 1e5 * kx, dy = (st->lat_e5 - mla) / 1e5 * ky;
		int x = MAP_CX + (int)(dx * MAP_R / km), y = MAP_CY - (int)(dy * MAP_R / km);
		if (x < 4 || x > SAFE_W - 4 || y < 44 || y > 266) continue;
		color_t c = st->flags & ST_EMERG ? C_RED : j == aprs_ui.list->selected ? C_ORANGE : C_GREEN;
		int h = APRS_SYM_N / 2;
		if (st->sym_c && x - h >= 0 && x + h <= SAFE_W && y - h >= 44) {	// its symbol; the chosen one (or an emergency) on a disc
			color_t bg = C_BG;
			if (j == aprs_ui.list->selected || st->flags & ST_EMERG) { circle(x, y, APRS_SYM_N + 10, c, C_BG); bg = c; }
			aprs_sym(x - h, y - h, st->sym_t, st->sym_c, bg);
			h += j == aprs_ui.list->selected || st->flags & ST_EMERG ? 4 : 0;
		} else { circle(x, y, j == aprs_ui.list->selected ? 8 : 6, c, C_BG); h = 4; }
		char cs[80]; strncpy(cs, st->call, 7); cs[7] = 0;
		int w = gfx_text_w(&f_tiny, cs), tx = x + h + 2 + w > SAFE_W ? x - h - 2 - w : x + h + 2;	// the call beside it, on the side with room
		gfx_text(&f_tiny, tx, y - 6, cs, j == aprs_ui.list->selected ? C_TEXT : C_DIM, C_BG);
		shown++;
	}
	if (nstations && aprs_ui.list->selected < nstations) {
		const station_t *st = &stations[aprs_ui.list->selected];
		p = put_s(t, st->call);
		if (st->lat_e5 != 0x7FFFFFFF && gps.fix) { p = put_s(p, "  "); aprs_put_dist(p, st); }
		gfx_text_c(&f_small, SAFE_W / 2, 270, t, C_TEXT, C_BG);
	} else if (!shown) gfx_text_c(&f_small, SAFE_W / 2, 270, ui_tr(TXT_APRS_NO_POS_HEARD), C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 292, aprs_range ? ui_tr(TXT_APRS_MAP_HINT) : ui_tr(TXT_APRS_MAP_AUTO_HINT), C_DIM, C_BG);
}

// ---- a station's card ----
static void aprs_info_line(int *y, const char *a, const char *b)
{
	gfx_text(&f_tiny, 14, *y, a, C_DIM, C_CARD);
	text_fit(&f_small, 74, *y - 2, b, C_TEXT, C_CARD, 208);
	*y += 22;
}
// APRS QSY (EA7JRS): the voice frequency a station or object announces ("146.940MHz T100 -060"); 0 on its card tunes
// the VFO there in FM, with the offset and tones as Settings rows (so they stay and show), as the APRS LoRa+ tracker does
static int aprs_qsy_of(const station_t *st, aprs_qsy_t *q) { return aprs_qsy(st->flags & ST_OBJ ? st->call : 0, st->text, q); }
static char *aprs_put_qsy(char *p, const aprs_qsy_t *q)	// "146.940 -0.6 T100.0"
{
	p = put_freq(p, q->hz, 3);
	if (q->offset) { int32_t o = q->offset < 0 ? -q->offset : q->offset; p = put_s(p, q->offset < 0 ? " -" : " +"); p = put_u(p, (uint32_t)o / 1000000u, 1, ' '); if (o % 1000000) { *p++ = '.'; p = put_u(p, (uint32_t)o / 100000u % 10, 1, ' '); } }
	if (q->tone & 0x8000) { p = put_s(p, " D"); p = put_u(p, (uint32_t)((q->tone >> 6 & 7) * 100 + (q->tone >> 3 & 7) * 10 + (q->tone & 7)), 3, '0'); }
	else if (q->tone) { p = put_s(p, q->rtone ? " C" : " T"); p = put_u(p, q->tone / 10u, 1, ' '); }	// (as the beacon writes it: T100, C141)
	if (q->burst) p = put_s(p, " 1750");
	if (q->narrow) p = put_s(p, " N");
	*p = 0; return p;
}
static void qsy_row(int i, int v) { ui_setting(i)->v = (uint8_t)v; *slot(i) = (uint8_t)v; ui_preferences_apply(i, 0); }
static int qsy_dcs_row(uint16_t t) { if (!(t & 0x8000)) return 0; for (int i = 0; i < 104; i++) if (dcs_codes[i] == (t & 0x1FF)) return i + 1 + (t & 0x4000 ? 104 : 0); return 0; }
static int qsy_ctcss_row(uint16_t t) { if (!t || (t & 0x8000)) return 0; for (int i = 1; i < (int)(sizeof ctcss / sizeof ctcss[0]); i++) if (ctcss[i] == t) return i; return 0; }
static void aprs_qsy_tune(const aprs_qsy_t *q)
{
	if (rv.scan) radio_scan(0);
	ui_setting(SET_MODE)->v = 0; ui_preferences_apply(SET_MODE, 0);	// FM
	radio_vfo(q->hz);
	int o = OFFS_CUSTOM;
	for (int i = 0; i < OFFS_CUSTOM; i++) if (offs_hz[i] == q->offset) { o = i; break; }
	if (o == OFFS_CUSTOM) memcpy(&saved.x[126], &q->offset, 4);	// (the typed offset's bytes)
	ui_setting(SET_OFFS)->v = (uint8_t)o; *slot(SET_OFFS) = (uint8_t)o; radio_set_offset(q->offset);
	qsy_row(SET_DCS, 0); qsy_row(SET_TONE, qsy_ctcss_row(q->tone)); if (q->tone & 0x8000) qsy_row(SET_DCS, qsy_dcs_row(q->tone));
	qsy_row(SET_RDCS, 0); qsy_row(SET_RTONE, qsy_ctcss_row(q->rtone)); if (q->rtone & 0x8000) qsy_row(SET_RDCS, qsy_dcs_row(q->rtone));
	qsy_row(SET_BW, !q->narrow);
	settings_dirty();
	char t[40]; aprs_put_qsy(put_s(t, "QSY "), q); ui_toast(t);
}
static void aprs_info_draw(void)
{
	if (aprs_info_i >= nstations) { aprs_ui.view = AV_LIST; return; }
	const station_t *st = &stations[aprs_info_i];
	char t[80], *p;
	app_title(st->call);
	gfx_fill(0, 50, SAFE_W, 270, C_BG);
	gfx_round(CARD_X, 52, CARD_W, 226, 14, C_CARD, C_BG);
	int y = 60;
	p = put_s(t, aprs_symbol_label(st->sym_t, st->sym_c));
	if (st->flags & ST_OBJ) p = put_s(p, st->flags & ST_KILLED ? ui_tr(TXT_APRS_OBJ_GONE) : ui_tr(TXT_APRS_OBJ));
	// EA7JRS: the station's symbol is in the list; here the card gives the type the full width, so long names are not cut
	text_fit(&f_small, CARD_X + 10, y, t, st->flags & ST_EMERG ? C_RED : C_CYAN, C_CARD, CARD_W - 20);
	y += 24;
	if (st->lat_e5 != 0x7FFFFFFF) {
		if (gps.fix) { int d = aprs_bearing(st); p = aprs_put_dist(t, st); p = put_s(p, "  "); p = put_u(p, (uint32_t)d, 1, ' '); p = put_s(p, " "); put_s(p, aprs_compass(d)); }
		else put_s(t, ui_tr(TXT_APRS_NO_FIX_HERE));
		aprs_info_line(&y, ui_tr(TXT_APRS_WHERE), t);
	}
	if (st->speed > 0 || st->alt != -32768) {
		p = t; *p = 0;
		// (1.3: in the units chosen on the GPS screen, as the distances are)
		if (st->speed > 0) { p = put_speed(p, (uint32_t)st->speed * 10); if (st->course > 0) { p = put_s(p, " "); p = put_s(p, aprs_compass(st->course % 360)); } }
		if (st->alt != -32768) {
			int a = ui_units() == 2 ? st->alt * 328 / 100 : st->alt;
			if (p != t) p = put_s(p, "  ");
			if (a < 0) { *p++ = '-'; a = -a; }
			p = put_u(p, (uint32_t)a, 1, ' '); put_s(p, ui_units() == 2 ? " ft" : " m");
		}
		aprs_info_line(&y, ui_tr(TXT_APRS_MOVING), t);
	}
	if (st->flags & ST_WX && st->wx_temp != APRS_NOTEMP) {
		int tc = st->wx_temp, fh = ui_units() == 2; p = t;
		if (fh) tc = tc * 9 / 5 + 320;		// (1.3: Fahrenheit with the imperial units)
		if (tc < 0) { *p++ = '-'; tc = -tc; }
		p = put_u(p, (uint32_t)tc / 10, 1, ' '); *p++ = '.'; p = put_u(p, (uint32_t)tc % 10, 1, '0'); p = put_s(p, fh ? " F" : " C");
		if (st->wx_hum >= 0) { p = put_s(p, "  "); p = put_u(p, (uint32_t)st->wx_hum, 1, ' '); put_s(p, " %"); }
		aprs_info_line(&y, ui_tr(TXT_VAL_WEATHER), t);
		if (st->wx_wind != 255) {
			int w = st->wx_wind; p = t;
			if (st->wx_dir >= 0) { p = put_s(p, aprs_compass(st->wx_dir % 360)); p = put_s(p, " "); }
			put_speed(p, (uint32_t)w * 10);
			aprs_info_line(&y, ui_tr(TXT_APRS_WIND), t);
		}
		if (st->wx_gust != 255) {		// EA7JRS: gust
			p = t; put_speed(p, (uint32_t)st->wx_gust * 10);
			aprs_info_line(&y, ui_tr(TXT_APRS_GUST), t);
		}
		if (st->wx_rain != 255) {		// EA7JRS: rain in the last hour
			p = t; p = put_u(p, (uint32_t)st->wx_rain / 10, 1, ' '); *p++ = '.'; p = put_u(p, (uint32_t)st->wx_rain % 10, 1, '0'); put_s(p, " mm/h");
			aprs_info_line(&y, ui_tr(TXT_APRS_RAIN), t);
		}
	}
	if (st->tl_n & 7) {		// telemetry: the analog channels, then the digital ones
		p = t;
		for (int i = 0; i < (st->tl_n & 7); i++) { if (i) *p++ = ' '; p = put_u(p, st->tl[i], 1, ' '); }
		*p = 0;
		aprs_info_line(&y, ui_tr(TXT_APRS_TELEM), t);
		if (st->tl_n & 8) { for (int i = 0; i < 8; i++) t[i] = st->tl_bits & (0x80 >> i) ? '1' : '0'; t[8] = 0; aprs_info_line(&y, ui_tr(TXT_APRS_BITS), t); }
	}
	if (st->phg_km) {		// PHG: the range the station says it has
		int km = st->phg_km; p = put_s(t, ui_tr(TXT_GPS_ABOUT));
		{ int u = ui_units(); p = put_u(p, (uint32_t)(u == 2 ? (km * 621 + 500) / 1000 : u == 1 ? (km * 540 + 500) / 1000 : km), 1, ' '); put_s(p, unit_dist[u]); }
		aprs_info_line(&y, ui_tr(TXT_APRS_RANGE), t);
	}
	{ aprs_qsy_t q;
	  if (aprs_qsy_of(st, &q)) {
		aprs_put_qsy(t, &q); aprs_info_line(&y, "QSY", t);
		if (q.range_km && !st->phg_km) { int u = ui_units(), km = q.range_km; p = put_s(t, ui_tr(TXT_GPS_ABOUT)); p = put_u(p, (uint32_t)(u == 2 ? (km * 621 + 500) / 1000 : u == 1 ? (km * 540 + 500) / 1000 : km), 1, ' '); put_s(p, unit_dist[u]); aprs_info_line(&y, ui_tr(TXT_APRS_RANGE), t); }
	  } }
	p = put_s(t, st->via[0] ? st->via : ui_tr(TXT_APRS_DIRECT)); p = put_s(p, "  "); put_s(p, st->kind == RXK_FX25 ? "FX.25" : st->kind == RXK_IL2P ? "IL2P" : st->kind == RXK_C4FM ? "C4FM" : st->kind == RXK_M17 ? "M17" : "AX.25");
	aprs_info_line(&y, ui_tr(TXT_APRS_HEARD), t);
	p = aprs_put_when(t, st->hour, st->minute, st->up_min); p = put_s(p, "  x"); put_u(p, st->count, 1, ' ');
	aprs_info_line(&y, ui_tr(TXT_APRS_LAST), t);
	if (st->dev) aprs_info_line(&y, ui_tr(TXT_APRS_RADIO), st->dev);
	if (st->text[0]) {
		char ln[3][52];
		int n = text_wrap(aprs_station_text(st), ln);
		for (int l = 0; l < n && y < 262; l++) { gfx_text(&f_tiny, 14, y, ln[l], C_TEXT, C_CARD); y += 16; }
	}
	aprs_qsy_t qq; int qsy = aprs_qsy_of(st, &qq), grp = aprs_team_slot(st->call) >= 0;
	gfx_text_c(&f_tiny, SAFE_W / 2, 288, st->flags & ST_OBJ ? (qsy ? ui_tr(TXT_APRS_OBJ_QSY_HINT) : ui_tr(TXT_APRS_OBJ_HINT))
		: qsy ? (grp ? ui_tr(TXT_APRS_QSY_REMOVE_HINT) : ui_tr(TXT_APRS_QSY_ADD_HINT)) : grp ? ui_tr(TXT_APRS_REMOVE_HINT) : ui_tr(TXT_APRS_ADD_HINT), C_DIM, C_BG);
}

// ---- messages ----
static const char *aprs_msg_cap(const aprs_msg_t *m, char *t)
{
	char *p = t;
	if (m->state == MS_BULLETIN) { p = put_s(p, m->call); p = put_s(p, " "); put_s(p, m->id); return t; }
	if (m->state == MS_GOT) { p = put_s(p, ui_tr(TXT_UI_FROM_PREFIX)); p = put_s(p, m->call); p = put_s(p, " "); aprs_put_hm(p, m->hour, m->minute); return t; }
	p = put_s(p, ui_tr(TXT_UI_TO_PREFIX)); p = put_s(p, m->call); p = put_s(p, " ");
	if (m->state == MS_SENDING) { p = put_s(p, ui_tr(TXT_APRS_SENDING)); p = put_u(p, m->tries, 1, ' '); put_s(p, "/5"); }
	else put_s(p, m->state == MS_ACKED ? ui_tr(TXT_APRS_DELIVERED) : m->state == MS_REJECTED ? ui_tr(TXT_APRS_REJECTED) : m->state == MS_GROUP ? ui_tr(TXT_APRS_SENT_GROUP) : ui_tr(TXT_APRS_NOT_DELIVERED));
	return t;
}
static void aprs_msgs_draw(int full)
{
	char t[80];
	if (full) {
		app_title(ui_tr(TXT_MSG_APRS_TITLE));
		gfx_text_c(&f_tiny, SAFE_W / 2, 294, ui_tr(TXT_APRS_MSG_HINT), C_DIM, C_BG);
	}
	gfx_fill(0, 50, SAFE_W, 204, C_BG);
	if (!aprs_nmsgs) empty_card_at(60, IC_CHAT, C_GREEN, ui_tr(TXT_MSG_NO_MESSAGES), ui_tr(TXT_APRS_MSG_FOR_YOU), ui_tr(TXT_APRS_MSG_ACK));
	int y = 246;
	for (int i = aprs_nmsgs - 1; i >= 0 && y > 60; i--) {
		const aprs_msg_t *m = &aprs_msgs[i];
		int mine = m->state != MS_GOT && m->state != MS_BULLETIN;
		char ln[3][52];
		int lines = text_wrap(m->text, ln), w = 0;
		for (int l = 0; l < lines; l++) { int lw = gfx_text_w(&f_tiny, ln[l]); if (lw > w) w = lw; }
		w += 16;
		int h = lines * 16 + 8;
		color_t cc = m->state == MS_FAILED || m->state == MS_REJECTED ? C_RED : C_DIM;
		if (mine) gfx_text_r(&f_tiny, 214, y - 12, aprs_msg_cap(m, t), cc, C_BG); else gfx_text(&f_tiny, 10, y - 12, aprs_msg_cap(m, t), C_DIM, C_BG);
		y -= 14 + h;
		if (y < 64) break;
		int x = mine ? 214 - w : 6;
		color_t bg = mine ? C_BLUE : m->state == MS_BULLETIN ? C_SEP : C_GROUP;
		gfx_round(x, y, w, h, 10, bg, C_BG);
		for (int l = 0; l < lines; l++) gfx_text(&f_tiny, x + 8, y + 4 + l * 16, ln[l], mine ? C_WHITE : C_TEXT, bg);
		y -= 6;
	}
	gfx_round(CARD_X, 256, CARD_W, 32, 12, C_CARD, C_BG);
	char *p = put_s(t, aprs_to[0] ? aprs_to : ui_tr(TXT_APRS_TO_UNKNOWN)); put_s(p, ":");
	int x = 12 + gfx_text_w(&f_tiny, t);
	gfx_text(&f_tiny, 10, 266, t, C_CYAN, C_CARD);
	if (aprs_clen) {
		const char *s = aprs_comp;
		while (*s && gfx_text_w(&f_small, s) > 200 - x) s++;
		gfx_text(&f_small, x + 2, 262, s, C_TEXT, C_CARD);
		gfx_fill(x + 3 + gfx_text_w(&f_small, s), 263, 2, 17, C_BLUE);
	} else gfx_text(&f_small, x + 2, 262, ui_tr(TXT_MORSE_ENTER), C_DIM, C_CARD);
}
static void aprs_next_to(int dir)	// the next call that takes messages: the ones written with, then stations heard
{
	const char *c[NMSGS + NSTATIONS]; int n = 0;
	for (int i = aprs_nmsgs - 1; i >= 0; i--) if (aprs_msgs[i].state != MS_BULLETIN) {
		int dup = 0; for (int k = 0; k < n; k++) if (!strcmp(c[k], aprs_msgs[i].call)) dup = 1;
		if (!dup) c[n++] = aprs_msgs[i].call;
	}
	for (int i = 0; i < nstations; i++) if ((stations[i].flags & ST_MSG) && !(stations[i].flags & ST_OBJ)) {
		int dup = 0; for (int k = 0; k < n; k++) if (!strcmp(c[k], stations[i].call)) dup = 1;
		if (!dup) c[n++] = stations[i].call;
	}
	if (!n) { ui_toast(ui_tr(TXT_APRS_NO_MSG_STATIONS)); return; }
	int at = -1;
	for (int k = 0; k < n; k++) if (!strcmp(c[k], aprs_to)) at = k;
	at = at < 0 ? 0 : (at + dir + n) % n;
	strcpy(aprs_to, c[at]);
}

// ---- typing (phone keys): a text, or a callsign ----
static void aprs_edit_draw(void)
{
	app_title(aed_title);
	gfx_fill(0, 50, SAFE_W, 270, C_BG);
	gfx_round(CARD_X, 70, CARD_W, 40, 12, C_CARD, C_BG);
	const char *s = aed_buf;
	while (*s && gfx_text_w(&f_small, s) > 196) s++;
	gfx_text(&f_small, 12, 80, s[0] || aed_buf[0] ? s : ui_tr(TXT_APRS_EMPTY), s[0] ? C_TEXT : C_DIM, C_CARD);
	if (aed_buf[0]) gfx_fill(13 + gfx_text_w(&f_small, s), 81, 2, 17, C_BLUE);
	char t[80], *p = put_u(t, (uint32_t)strlen(aed_buf), 1, ' '); *p++ = '/'; put_u(p, (uint32_t)aed_max, 1, ' ');
	gfx_text_r(&f_tiny, 212, 116, t, C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 150, ui_tr(TXT_APRS_PHONE_KEYS), C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 168, ui_tr(TXT_APRS_KEY_CYCLE), C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 196, aed_kind ? ui_tr(TXT_APRS_CALL_DEL_HINT) : ui_tr(TXT_APRS_TEXT_DEL_HINT), C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 214, ui_tr(TXT_APRS_DONE), C_DIM, C_BG);
}
static void aprs_edit_open(const char *title, char *buf, int max, int kind, int back)
{
	aed_title = title; aed_buf = buf; aed_max = max; aed_kind = kind; aed_tapkey = -1; aprs_ui.edit_return = back; aprs_ui.view = AV_EDIT;
	aprs_edit_draw();
}
static int aprs_type(int k, char *buf, int *len, int max, int call)	// 1 if the key typed
{
	if (k < K_0 || k > K_9) return 0;
	int d = k - K_0;
	const char *set = call ? (d == 0 ? "0" : d == 1 ? "-1" : taps[d]) : taps[d];
	int n = (int)strlen(set);
	if (d == aed_tapkey && aprs_ui.tap_ms < 1000 && *len) { aed_tapi = (aed_tapi + 1) % n; buf[*len - 1] = set[aed_tapi]; }
	else if (*len < max) { aed_tapi = 0; buf[(*len)++] = set[0]; buf[*len] = 0; }
	aed_tapkey = d; aprs_ui.tap_ms = 0;
	return 1;
}

// ---- Setup ----
enum { ASU_BEACON, ASU_SB, ASU_FMT, ASU_FEC, ASU_SYM, ASU_ALT, ASU_DAO, ASU_MICE, ASU_DIGI, ASU_STATUS, ASU_QUERY, ASU_CHIME, ASU_QUIET, ASU_TXD,
       ASU_COMMENT, ASU_STATTXT, ASU_CALL, ASU_EMERG, ASU_EAISIG, ASU_MANDOWN, ASU_EAIMIN, ASU_TOUT, ASU_TKM, ASU_TPOLL, N_ASU };
static const ui_text_id_t asu_name[N_ASU] = { TXT_CW_BEACON, TXT_APRS_SMART_PROFILE, TXT_APRS_FORMAT, TXT_APRS_VALUE_FEC, TXT_APRS_SYMBOL, TXT_NAV_ALT,
	TXT_APRS_DAO, TXT_APRS_MICE_STATUS, TXT_APRS_DIGIPEATER, TXT_APRS_STATUS_BEACON, TXT_APRS_QUERIES, TXT_APRS_MSG_CHIME, TXT_APRS_PACKET_SOUND, TXT_APRS_TX_DELAY,
	TXT_APRS_COMMENT, TXT_APRS_STATUS_TEXT, TXT_APRS_CALLSIGN, TXT_APRS_EMERG_SETTING, TXT_APRS_EMERG_SIGNAL, TXT_APRS_MAN_DOWN, TXT_APRS_EMERG_LASTS,
	TXT_APRS_GROUP_TIMEOUT, TXT_APRS_GROUP_DIST, TXT_APRS_GROUP_POLL };
static const ui_text_id_t aprs_fmt_names[FMT_N] = { TXT_APRS_FMT_PLAIN, TXT_APRS_FMT_COMPRESSED, TXT_APRS_VALUE_MIC_E };
static void asu_row(int i, char *a, char *b)
{
	strcpy(a, ui_tr(asu_name[i]));
	char *p;
	switch (i) {
	case ASU_BEACON: strcpy(b, saved.beacon < 14 ? ui_tr(v_beacon[saved.beacon]) : ui_tr(TXT_VAL_OFF)); break;
	case ASU_SB: strcpy(b, ui_tr(sb_labels[aprs_cfg.sb])); break;
	case ASU_FMT: strcpy(b, ui_tr(aprs_fmt_names[aprs_cfg.fmt])); break;
	case ASU_FEC: strcpy(b, aprs_fec_name(aprs_cfg.fec)); break;
	case ASU_SYM:
		if (aprs_cfg.sym) strcpy(b, aprs_symbol_label(aprs_syms[aprs_cfg.sym - 1][0], aprs_syms[aprs_cfg.sym - 1][1]));
		else { char t, c; aprs_sym_for_ssid(saved.ssid, &t, &c); strcpy(a, ui_tr(TXT_APRS_SYMBOL_SSID)); const char *label = aprs_symbol_label(t, c); int len = utf8_prefix_len(label, 10); memcpy(b, label, len); b[len] = 0; }
		break;
	case ASU_ALT: strcpy(b, aprs_cfg.alt ? ui_tr(TXT_VAL_ON) : ui_tr(TXT_VAL_OFF)); break;
	case ASU_DAO: strcpy(b, aprs_cfg.dao ? ui_tr(TXT_VAL_ON) : ui_tr(TXT_VAL_OFF)); break;
	case ASU_MICE: strcpy(b, ui_tr(mice_labels[aprs_cfg.mice])); break;
	case ASU_DIGI: strcpy(b, aprs_cfg.digi ? "WIDE1-1" : ui_tr(TXT_VAL_OFF)); break;
	case ASU_STATUS: { static const ui_text_id_t n[N_STATUS_EVERY] = { TXT_VAL_OFF, TXT_APRS_EACH, TXT_APRS_ONE_IN_3, TXT_APRS_ONE_IN_6 }; strcpy(b, ui_tr(n[aprs_cfg.status_n])); break; }
	case ASU_QUERY: strcpy(b, aprs_cfg.queries ? ui_tr(TXT_VAL_ON) : ui_tr(TXT_VAL_OFF)); break;
	case ASU_CHIME: strcpy(b, aprs_cfg.alert ? ui_tr(TXT_VAL_ON) : ui_tr(TXT_VAL_OFF)); break;
	case ASU_QUIET: strcpy(b, aprs_cfg.quiet ? ui_tr(TXT_VAL_OFF) : ui_tr(TXT_VAL_ON)); break;	// 1.5: packets on the speaker (Off: muted)
	case ASU_TXD: p = put_u(b, aprs_txd_ms[aprs_cfg.txd], 1, ' '); put_s(p, " ms"); break;
	case ASU_COMMENT: case ASU_STATTXT: {
		const char *s = i == ASU_COMMENT ? aprs_cfg.comment : aprs_cfg.status;
		if (!s[0]) { strcpy(b, i == ASU_STATTXT ? "(WaveX)" : ui_tr(TXT_APRS_NONE)); break; }
		strncpy(b, s, 11); b[11] = 0; if (strlen(s) > 11) strcpy(b + 10, "..");
		break;
	}
	case ASU_CALL: aprs_my_call(b); if (!b[0]) strcpy(b, ui_tr(TXT_APRS_NONE)); break;
	case ASU_EMERG:
		if (!aprs_emergency_on()) strcpy(b, ui_tr(TXT_VAL_OFF));
		else if (aprs_emergency_left_s()) { uint32_t l = aprs_emergency_left_s(); p = put_s(b, ui_tr(TXT_APRS_ON_PREFIX)); p = put_u(p, l / 60, 1, ' '); *p++ = ':'; *put_u(p, l % 60, 2, '0') = 0; }
		else strcpy(b, ui_tr(TXT_APRS_SENDING_CAPS));
		break;
	case ASU_EAISIG: { static const ui_text_id_t n[3] = { TXT_VAL_OFF, TXT_APRS_BEEPS, TXT_APRS_OPEN_MIC }; strcpy(b, ui_tr(n[aprs_cfg.eai_local % 3])); break; }
	case ASU_MANDOWN: if (aprs_cfg.mandown % N_MANDOWN) { p = put_u(b, aprs_mandown_min[aprs_cfg.mandown % N_MANDOWN], 1, ' '); put_s(p, " min"); } else strcpy(b, ui_tr(TXT_VAL_OFF)); break;
	case ASU_EAIMIN: p = put_u(b, aprs_eai_min[aprs_cfg.eai_min % N_EAI_MIN], 1, ' '); put_s(p, " min"); break;
	case ASU_TOUT: p = put_u(b, aprs_team_out_min[aprs_cfg.team_out % N_TEAM_OUT], 1, ' '); put_s(p, " min"); break;
	case ASU_TKM: if (aprs_cfg.team_km % N_TEAM_KM) { p = put_u(b, aprs_team_km[aprs_cfg.team_km % N_TEAM_KM], 1, ' '); put_s(p, " km"); } else strcpy(b, ui_tr(TXT_APRS_ANY)); break;
	case ASU_TPOLL: if (aprs_cfg.team_poll % N_TEAM_POLL) { p = put_u(b, aprs_team_poll_min[aprs_cfg.team_poll % N_TEAM_POLL], 1, ' '); put_s(p, " min"); } else strcpy(b, ui_tr(TXT_VAL_OFF)); break;
	}
	if (ui_language_get() != UI_LANG_EN) fit_dots(&f_small, b, 106);
}
static uint32_t emerg_arm;		// ms left for the second OK on Emergency (Setup)
// ---- your symbol: a grid to pick from (the first cell: the one that goes with your SSID) ----
static int sym_i;
#define SYM_COLS 4
#define SYM_CELL 50
static void sym_pair(int i, char *t, char *c) { if (i) { *t = aprs_syms[i - 1][0]; *c = aprs_syms[i - 1][1]; } else aprs_sym_for_ssid(saved.ssid, t, c); }
static void aprs_symgrid_draw(void)
{
	char t[80], st, sc, *p;
	app_title(ui_tr(TXT_APRS_YOUR_SYMBOL));
	gfx_fill(0, 50, SAFE_W, 260, C_BG);
	for (int i = 0; i <= NSYMS; i++) {
		int x = 10 + (i % SYM_COLS) * SYM_CELL, y = 56 + (i / SYM_COLS) * SYM_CELL;
		color_t bg = i == sym_i ? C_TEXT : C_CARD;	// (the chosen one on white: a disc of any colour shows on it)
		gfx_round(x, y, SYM_CELL - 4, SYM_CELL - 4, 10, bg, C_BG);
		sym_pair(i, &st, &sc);
		aprs_sym(x + (SYM_CELL - 4 - APRS_SYM_N) / 2, y + (SYM_CELL - 4 - APRS_SYM_N) / 2, st, sc, bg);
	}
	sym_pair(sym_i, &st, &sc);
	p = put_s(t, aprs_symbol_label(st, sc)); if (!sym_i) put_s(p, ui_tr(TXT_APRS_BY_SSID));
	gfx_text_c(ui_language_get() != UI_LANG_EN && gfx_text_w(&f_small, t) > SAFE_W - 8 ? &f_tiny : &f_small, SAFE_W / 2, 262, t, C_TEXT, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 290, ui_tr(TXT_APRS_SYM_HINT), C_DIM, C_BG);
}

static void aprs_setup_draw(void)
{
	char t[80], *p;
	list_draw(aprs_ui.list, ui_tr(TXT_APRS_SETUP), "");
	aprs_ui.list->small = 1;
	gfx_fill(0, 268, SAFE_W, 42, C_BG);
	p = put_s(t, "AX.25 "); p = put_u(p, afsk_stats.frames[RXK_AX25], 1, ' ');
	p = put_s(p, " FX.25 "); p = put_u(p, afsk_stats.frames[RXK_FX25], 1, ' ');
	p = put_s(p, " IL2P "); p = put_u(p, afsk_stats.frames[RXK_IL2P], 1, ' ');
	p = put_s(p, " RS "); put_u(p, afsk_stats.fixed, 1, ' ');
	gfx_text_c(&f_tiny, SAFE_W / 2, 272, t, C_CYAN, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 290, ui_tr(TXT_APRS_SETUP_HINT), C_DIM, C_BG);
}
static void asu_change(int dir)
{
	#define CYC(v, n) v = (uint8_t)(((int)(v) + dir + (n)) % (n))
	switch (aprs_ui.list->selected) {
	case ASU_BEACON: saved.beacon = beacon_next(saved.beacon); settings_dirty(); return;
	case ASU_SB: CYC(aprs_cfg.sb, N_SB); break;
	case ASU_FMT: CYC(aprs_cfg.fmt, FMT_N); break;
	case ASU_FEC: CYC(aprs_cfg.fec, FEC_N); break;
	case ASU_SYM: CYC(aprs_cfg.sym, NSYMS + 1); break;
	case ASU_ALT: aprs_cfg.alt = !aprs_cfg.alt; break;
	case ASU_DAO: aprs_cfg.dao = !aprs_cfg.dao; break;
	case ASU_MICE: CYC(aprs_cfg.mice, MICE_M6 + 1); break;	// (Emergency is not on this list: no beacon by mistake)
	case ASU_DIGI: aprs_cfg.digi = !aprs_cfg.digi; break;
	case ASU_STATUS: CYC(aprs_cfg.status_n, N_STATUS_EVERY); break;
	case ASU_QUERY: aprs_cfg.queries = !aprs_cfg.queries; break;
	case ASU_CHIME: aprs_cfg.alert = !aprs_cfg.alert; break;
	case ASU_QUIET: aprs_cfg.quiet = !aprs_cfg.quiet; break;
	case ASU_TXD: CYC(aprs_cfg.txd, N_TXD); break;
	case ASU_EAISIG: CYC(aprs_cfg.eai_local, 3); break;
	case ASU_MANDOWN: CYC(aprs_cfg.mandown, N_MANDOWN); break;
	case ASU_EAIMIN: CYC(aprs_cfg.eai_min, N_EAI_MIN); break;
	case ASU_TOUT: CYC(aprs_cfg.team_out, N_TEAM_OUT); break;
	case ASU_TKM: CYC(aprs_cfg.team_km, N_TEAM_KM); break;
	case ASU_TPOLL: CYC(aprs_cfg.team_poll, N_TEAM_POLL); break;
	}
	#undef CYC
	aprs_cfg_dirty();
}

// ---- the group: who is in range (as the tracker's GROUP page, after Yaesu's ARTS and GM) ----
static int grp_i, grp_q;
static const char *const grp_quick[5] = { "QSL", "73", "TNX", "QRX", "WHERE ARE YOU?" };
static const station_t *grp_station(int i) { for (int k = 0; k < nstations; k++) if (aprs_team_slot(stations[k].call) == i) return &stations[k]; return 0; }
static void aprs_group_draw(int full)
{
	char t[48], *p;
	if (full) { app_title(ui_tr(TXT_QV_GROUP)); gfx_fill(0, 50, SAFE_W, 270, C_BG); }
	for (int i = 0; i < APRS_TEAM; i++) {
		int y = 52 + i * 42;
		int sel = i == grp_i;
		color_t bg = sel ? (SEL_ON ? C_SELBG : C_GROUP) : C_CARD;
		const aprs_team_t *m = &aprs_team[i];
		const station_t *st = grp_station(i);
		gfx_round(CARD_X, y, CARD_W, 39, 10, bg, C_BG);
		if (!aprs_cfg.team[i][0]) { gfx_text(&f_small, 16, y + 10, ui_tr(TXT_APRS_FREE), SEL_TX(C_DIM, sel), bg); continue; }
		t[0] = (char)('1' + i); t[1] = 0;
		circle(22, y + 19, 18, m->state == TEAM_IN ? C_GREEN : C_SEP, bg); gfx_text_c(&f_tiny, 22, y + 13, t, m->state == TEAM_IN ? C_BG : C_TEXT, m->state == TEAM_IN ? C_GREEN : C_SEP);
		gfx_text(&f_small, 38, y + 2, st ? st->call : aprs_cfg.team[i], SEL_TX(C_TEXT, sel), bg);
		gfx_text_r(&f_small, 206, y + 2, m->state == TEAM_IN ? ui_tr(TXT_APRS_GRP_IN) : m->state == TEAM_OUT ? ui_tr(TXT_APRS_GRP_OUT) : "--", SEL_TX(m->state == TEAM_IN ? C_GREEN : m->state == TEAM_OUT ? C_RED : C_DIM, sel), bg);
		p = t;
		if (!m->ever) p = put_s(p, ui_tr(TXT_APRS_NOT_HEARD));
		else {
			if (st && st->lat_e5 != 0x7FFFFFFF && gps.fix) { int d = aprs_bearing(st); p = aprs_put_dist(p, st); p = put_s(p, " "); p = put_u(p, (uint32_t)d, 1, ' '); p = put_s(p, " "); p = put_s(p, aprs_compass(d)); p = put_s(p, "  "); }
			if (m->heard_s < 90) { p = put_u(p, m->heard_s, 1, ' '); p = put_s(p, " s"); } else { p = put_u(p, m->heard_s / 60, 1, ' '); p = put_s(p, " min"); }
		}
		*p = 0;
		gfx_text(&f_tiny, 38, y + 22, t, SEL_TX(C_DIM, sel), bg);
	}
	gfx_fill(0, 264, SAFE_W, 50, C_BG);
	if (aprs_emergency_on()) { p = put_s(t, ui_tr(TXT_APRS_EMERG_ON_CAPS)); if (aprs_eai_by[0]) { p = put_s(p, ui_tr(TXT_APRS_EMERG_BY)); p = put_s(p, aprs_eai_by); } *p = 0; gfx_text_c(&f_tiny, SAFE_W / 2, 264, t, C_RED, C_BG); }
	else { p = put_s(t, "1: \""); p = put_s(p, grp_quick[grp_q]); put_s(p, ui_tr(TXT_APRS_TO_IN)); gfx_text_c(&f_tiny, SAFE_W / 2, 264, t, C_CYAN, C_BG); }
	gfx_text_c(&f_tiny, SAFE_W / 2, 280, ui_tr(TXT_APRS_GROUP_HINT), C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 296, ui_tr(TXT_APRS_GROUP_ADD_HINT), C_DIM, C_BG);
}
static void aprs_group_key(int k)
{
	char t[40], *p;
	if (k == K_UP || k == K_DOWN) grp_i = (grp_i + (k == K_DOWN ? 1 : APRS_TEAM - 1)) % APRS_TEAM;
	else if (k == K_P1 || k == K_P2) grp_q = (grp_q + (k == K_P2 ? 1 : 4)) % 5;
	else if (k == K_HASH) { aprs_map_team = 1; aprs_map = 1; aprs_draw(); return; }
	else if (k == K_OK) {
		const station_t *st = grp_station(grp_i);
		if (!st) { ui_toast(aprs_cfg.team[grp_i][0] ? ui_tr(TXT_APRS_NOT_HEARD_CAP) : ui_tr(TXT_APRS_FREE_ADD)); return; }
		aprs_info_i = (int)(st - stations); aprs_ui.view = AV_INFO; aprs_draw(); return;
	}
	else if (k == K_STAR || k == K_0 || k == K_1) {
		if (!saved.call[0]) { ui_toast(ui_tr(TXT_APRS_CALL_FIRST_SETUP)); return; }
		int n = k == K_1 ? aprs_team_say(grp_quick[grp_q]) : aprs_team_ping(k == K_0 ? -1 : grp_i);
		p = put_s(t, k == K_1 ? ui_tr(TXT_APRS_SENT_TO) : ui_tr(TXT_APRS_PING_TO)); p = put_u(p, (uint32_t)n, 1, ' '); *p = 0;
		ui_toast(n ? t : k == K_1 ? ui_tr(TXT_APRS_NO_IN_RANGE) : ui_tr(TXT_APRS_NO_PING));
		return;
	}
	else return;
	aprs_group_draw(0);
}

// ---- your emergency on the channel, and the man down (as the tracker's EAI, after Yaesu's) ----
// While your emergency is on (Setup, or man down) the APRS beacons go out as before, and, if
// "Emerg. signal" says so, the channel you are on gets a half-second beep every 2.5 s, or the microphone open for 50 s
// of every 60; and your callsign in Morse at the start and every 10 minutes. Man down: no key for the time set starts
// the emergency for "Emerg. lasts", with a warning 30 s before; any key cancels the warning.
static uint32_t eai_ms, eai_id_ms; static uint8_t eai_was, eai_mic, eai_told, md_warned, md_fired;
void aprs_note_banner(const char *head, const char *text, color_t bg, int chimes)
{
	gfx_round(2, 2, SAFE_W - 4, 76, 16, bg, C_BG);
	gfx_text(&f_tiny, 14, 12, head, C_WHITE, bg);
	text_fit(&f_med, 14, 32, text, C_WHITE, bg, SAFE_W - 14);
	ui_overlay_hold(6000);
	while (chimes-- > 0) chime();
}
static void eai_tick(uint32_t idle_key_ms)		// every 100 ms
{
	int on = aprs_emergency_on();
	// man down
	uint32_t lim = (uint32_t)aprs_mandown_min[aprs_cfg.mandown % N_MANDOWN] * 60000u;
	if (idle_key_ms < 2000) { md_warned = 0; md_fired = 0; }
	if (lim && !on && !md_fired && saved.call[0]) {
		if (idle_key_ms >= lim) { md_fired = 1; aprs_emergency_for(aprs_eai_min[aprs_cfg.eai_min % N_EAI_MIN], ""); aprs_note_banner(ui_tr(TXT_APRS_MD_CAPS), ui_tr(TXT_APRS_EMERG_ON), C_RED, 2); on = 1; }
		else if (idle_key_ms + 30000 >= lim && !md_warned) { md_warned = 1; aprs_note_banner(ui_tr(TXT_APRS_MD_COUNTDOWN), ui_tr(TXT_APRS_ANY_KEY), C_ORANGE, 3); }
	}
	// the signal on the channel
	if (on && !eai_was) { eai_ms = 0; eai_id_ms = 600000; }
	if (!on && eai_was && eai_mic) { radio_ptt(0); eai_mic = 0; }
	eai_was = (uint8_t)on;
	if (!on || !aprs_cfg.eai_local) { eai_told = 0; return; }
	// 1.8 test10 (wavex-uv32 #203): beeps, Morse and the open microphone are for FM. On a DMR channel each beep was a
	// call to its talk group, 24 a minute, for the whole network behind a hotspot or repeater. Said once; the position goes on
	if (radio_digital()) {
		if (eai_mic) { radio_ptt(0); eai_mic = 0; }
		if (!eai_told) { eai_told = 1; ui_toast(ui_tr(TXT_APRS_EMERG_FM)); }
		return;
	}
	if (!radio_ham_tx()) { if (eai_mic) { radio_ptt(0); eai_mic = 0; } return; }	// on an amateur band only (as the CW beacon)
	eai_ms += 100; if (eai_id_ms < 600000) eai_id_ms += 100;
	if (rv.tx && !eai_mic) return;			// (a beacon going out, or you on the PTT)
	if (eai_id_ms >= 600000 && !eai_mic) {		// who it is, in Morse
		if (radio_ptt(1)) { char t[24]; eai_id_ms = 0; cwb_expand(t, sizeof t, "SOS DE {CALL}"); if (cwb_wait(300)) cwb_key(t); c7_tone(0); radio_ptt(0); }
		else eai_id_ms = 590000;		// (refused: a digital channel, or busy; again in 10 s)
		return;
	}
	if (aprs_cfg.eai_local == 1) {			// beeps
		if (eai_ms < 2500) return;
		eai_ms = 0;
		if (radio_ptt(1)) { delay_ms(120); c7_tone(1000); delay_ms(500); c7_tone(0); delay_ms(60); radio_ptt(0); }
	} else {					// the microphone open: 50 s on, 10 s to listen (and for the APRS beacon)
		if (eai_ms >= 60000) eai_ms = 0;
		if (eai_ms < 50000 && !eai_mic) eai_mic = (uint8_t)(radio_ptt(1) != 0);
		else if (eai_ms >= 50000 && eai_mic) { radio_ptt(0); eai_mic = 0; }
	}
}

// ---- the app ----
static void aprs_list_set(void) { list_set(aprs_ui.list, nstations, aprs_info_i < nstations ? aprs_info_i : 0, aprs_row); aprs_ui.list->small = 1; aprs_ui.list->icon = aprs_row_icon; aprs_ui.list->icon_width = APRS_SYM_N; }
// 1.5 (GitHub #75: APRS sent only sometimes, positions off): My beacon (2 on the list). How the position goes out (on a DMR
// channel it goes over DMR to BrandMeister's APRS gateway, else on the APRS frequency), the GPS fix, the position as
// sent, when the last one went, what the last try said, whether a digipeater was heard repeating it, and what holds the
// next. Each line is one panel (it is drawn again every second)
static void bk_line(int i, const char *lab, const char *val, color_t c)
{
	int y = 56 + i * 21, w = CARD_W - 16;
	const font_t *f = gfx_text_w(&f_small, val) + gfx_text_w(&f_small, lab) + 10 <= w ? &f_small : &f_tiny;
	// Hungarian diagnostics can be wider than the space beside the label.
	// Keep the full reason in the toast; fit the history row without overlap.
	char compact[116];
	if (ui_language_get() != UI_LANG_EN && gfx_text_w(f, val) + (lab[0] ? gfx_text_w(&f_small, lab) + 10 : 0) > w) {
		int n = utf8_prefix_len(val, (int)sizeof compact - 3);
		memcpy(compact, val, n); compact[n] = 0;
		f = &f_tiny;
		fit_dots(f, compact, w - (lab[0] ? gfx_text_w(&f_small, lab) + 10 : 0));
		val = compact;
	}
	gfx_item_t it[2] = { { &f_small, (int16_t)(CARD_X + 10), (int16_t)y, C_DIM, lab }, { f, (int16_t)(CARD_X + 8 + w - gfx_text_w(f, val)), (int16_t)(y + (f == &f_tiny ? 3 : 0)), c, val } };
	if (!lab[0]) it[1].x = (int16_t)(CARD_X + 8 + (w - gfx_text_w(f, val)) / 2);	// no name: the value in the middle
	gfx_text_panel(CARD_X + 8, y, w, 21, C_CARD, lab[0] ? it : it + 1, lab[0] ? 2 : 1);
}
static char *bk_age(char *p, uint32_t s)	// "45 s ago", "12 min ago", "2 h ago"
{
	if (s < 60) { p = put_u(p, s, 1, ' '); return put_s(p, ui_tr(TXT_TIME_AGO_S)); }
	if (s < 7200) { p = put_u(p, s / 60, 1, ' '); return put_s(p, ui_tr(TXT_TIME_AGO_MIN)); }
	p = put_u(p, s / 3600, 1, ' '); return put_s(p, ui_tr(TXT_TIME_AGO_H));
}
static void aprs_beacon_draw(int full)
{
	char t[112], *p;
	if (full) {
		app_title(ui_tr(TXT_APRS_MY_BEACON));
		gfx_fill(0, 50, SAFE_W, SAFE_H - 50, C_BG);
		gfx_round(CARD_X, 52, CARD_W, 9 * 21 + 10, 14, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, ui_tr(TXT_APRS_BK_HINT), C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 288, ui_tr(TXT_APRS_BK_CALL_HINT), C_DIM, C_BG);
	}
	aprs_my_call(t); bk_line(0, ui_tr(TXT_APRS_CALLSIGN), t[0] ? t : ui_tr(TXT_APRS_BK_NO_CALL), t[0] ? C_TEXT : C_ORANGE);
	int mode = aprs_emergency_on() ? 6 : saved.beacon;
	bk_line(1, ui_tr(TXT_CW_BEACON), mode == 6 ? ui_tr(TXT_APRS_EMERGENCY) : mode < 14 ? ui_tr(v_beacon[mode]) : "?", mode == 6 ? C_RED : mode ? C_TEXT : C_ORANGE);
	if (rv.mode == 1) put_s(t, ui_tr(TXT_APRS_BK_DMR));
	else { p = put_freq(t, radio_aprs_hz(), 3); put_s(p, " FM"); }
	bk_line(2, ui_tr(TXT_APRS_BK_VIA), t, rv.mode == 1 ? C_ORANGE : C_TEXT);
	if (!gps.fix) put_s(t, ui_tr(TXT_APRS_BK_NO_FIX));
	else { p = put_s(t, gps.alt_ok ? ui_tr(TXT_APRS_BK_3D) : ui_tr(TXT_APRS_BK_2D)); p = put_u(p, gps.hdop10 / 10, 1, ' '); *p++ = '.'; *put_u(p, gps.hdop10 % 10, 1, '0') = 0; }
	bk_line(3, "GPS", t, !gps.fix ? C_ORANGE : gps.hdop10 > 50 ? C_ORANGE : C_GREEN);
	if (gps.fix) { p = put_coord(t, gps.lat_e5, 0); p = put_s(p, "  "); put_coord(p, gps.lon_e5, 1); } else put_s(t, "--");
	bk_line(4, "", t, C_TEXT);
	uint32_t try_s, ok_s; int by_dmr;
	const char *last = radio_beacon_last(&try_s, &ok_s, &by_dmr);
	if (ok_s == 0xFFFFFFFFu) put_s(t, ui_tr(TXT_APRS_NONE_YET)); else { p = bk_age(t, ok_s); if (by_dmr) put_s(p, ", DMR"); }
	bk_line(5, ui_tr(TXT_APRS_LAST_SENT), t, ok_s == 0xFFFFFFFFu ? C_DIM : C_TEXT);
	if (!last) put_s(t, "--"); else if (try_s == ok_s) put_s(t, ui_tr(TXT_APRS_SENT)); else {
		const char *why = ui_tr_radio_notice(last);
		if (ui_language_get() != UI_LANG_EN) {
			if (!strcmp(last, ui_tr_english(TXT_RADIO_SET_CALLSIGN_FIRST))) why = ui_tr(TXT_APRS_BK_REASON_CALL);
			else if (!strcmp(last, ui_tr_english(TXT_RADIO_NO_GPS_FIX))) why = ui_tr(TXT_APRS_BK_NO_FIX);
		}
		p = put_s(t, why); p = put_s(p, ", "); bk_age(p, try_s);
	}
	bk_line(6, ui_tr(TXT_APRS_LAST_TRY), t, !last || try_s == ok_s ? C_DIM : C_ORANGE);
	uint16_t dmin = (uint16_t)(aprs_now_min() - aprs_digi_min);
	int repeated = aprs_digi_by[0] && ok_s != 0xFFFFFFFFu && (uint32_t)dmin * 60 <= ok_s + 60;
	if (repeated) { p = put_s(t, aprs_digi_by); p = put_s(p, ", "); put_ago(p, aprs_digi_min); }
	else put_s(t, ok_s == 0xFFFFFFFFu || by_dmr ? "--" : ui_tr(TXT_APRS_NOT_HEARD));
	bk_line(7, ui_tr(TXT_APRS_REPEATED), t, repeated ? C_GREEN : C_DIM);
	uint32_t next_s; const char *hold = aprs_beacon_hold(&next_s);
	if (hold) put_s(t, aprs_hold_label(hold));
	else if (next_s == 0) put_s(t, ui_tr(TXT_APRS_DUE_NOW));
	else { p = put_s(t, ui_tr(TXT_APRS_IN)); p = put_u(p, next_s / 60, 1, ' '); *p++ = ':'; p = put_u(p, next_s % 60, 2, '0'); put_s(p, ui_tr(TXT_APRS_IN_SUFFIX)); }
	bk_line(8, ui_tr(TXT_APRS_NEXT), t, hold ? C_ORANGE : C_TEXT);
}
void aprs_draw(void)
{
	char t[80], *p;
	if (aprs_ui.call_edit) {
		app_title(ui_tr(TXT_APRS_YOUR_CALL));
		gfx_round(CARD_X, 70, CARD_W, 60, 14, C_CARD, C_BG);
		p = put_s(t, saved.call); p = put_s(p, "-"); put_u(p, saved.ssid, 1, ' ');
		gfx_text_c(&f_big, SAFE_W / 2, 84, saved.call[0] ? t : ui_tr(TXT_APRS_NONE), C_TEXT, C_CARD);
		gfx_text_c(&f_small, SAFE_W / 2, 150, ui_tr(TXT_APRS_PHONE_KEYS), C_DIM, C_BG);
		gfx_text_c(&f_small, SAFE_W / 2, 172, ui_tr(TXT_APRS_KEY_CYCLE), C_DIM, C_BG);
		gfx_text_c(&f_small, SAFE_W / 2, 204, ui_tr(TXT_APRS_CALL_KEYS), C_DIM, C_BG);
		gfx_text_c(&f_small, SAFE_W / 2, 226, ui_tr(TXT_APRS_DONE), C_DIM, C_BG);
		return;
	}
	if (aprs_map) { aprs_map_draw(); return; }	// 1.1.3
	if (aprs_ui.view == AV_INFO) { aprs_info_draw(); return; }
	if (aprs_ui.view == AV_MSGS) { aprs_msgs_draw(1); return; }
	if (aprs_ui.view == AV_SETUP) { aprs_setup_draw(); return; }
	if (aprs_ui.view == AV_EDIT) { aprs_edit_draw(); return; }
	if (aprs_ui.view == AV_SYM) { aprs_symgrid_draw(); return; }
	if (aprs_ui.view == AV_GROUP) { aprs_group_draw(1); return; }
	if (aprs_ui.view == AV_BEACON) { aprs_beacon_draw(1); return; }
	list_draw(aprs_ui.list, "APRS", "");
	aprs_ui.list->small = 1;
	if (!nstations) { char lt[80], *q = put_s(lt, ui_tr(TXT_WX_LISTENING)); put_freq(q, radio_aprs_hz(), 3); empty_card(IC_APRS, C_GREEN, lt, ui_tr(TXT_APRS_LIST_EMPTY)); }
	gfx_fill(0, 268, SAFE_W, 42, C_BG);
	// 1.5: "2:" opens My beacon; the call, the beacon mode and the last one sent (or what holds it)
	p = put_s(t, "2: "); aprs_my_call(p); if (!*p) strcpy(p, ui_tr(TXT_APRS_NO_CALL));
	p = t + strlen(t); p = put_s(p, "  "); p = put_s(p, saved.beacon && saved.beacon < 14 ? ui_tr(v_beacon[saved.beacon]) : ui_tr(TXT_APRS_NO_BEACON));
	{ uint32_t ts, os, ns; int dm; radio_beacon_last(&ts, &os, &dm); const char *h = aprs_beacon_hold(&ns);
	  if (saved.beacon && h && (h[0] == 'W' || h[0] == 'P')) p = put_s(p, h[0] == 'W' ? ui_tr(TXT_APRS_FIX_WAIT_SHORT) : ui_tr(TXT_APRS_POOR_FIX_SHORT));
	  else if (os != 0xFFFFFFFFu) { p = put_s(p, ui_tr(TXT_APRS_SENT_SPACE)); if (os < 60) p = put_s(p, ui_tr(TXT_UI_NOW)); else { p = put_u(p, os < 7200 ? os / 60 : os / 3600, 1, ' '); p = put_s(p, os < 7200 ? ui_tr(TXT_APRS_MIN_SHORT) : ui_tr(TXT_APRS_HOUR_SHORT)); } }
	  else { p = put_s(p, "  "); put_s(p, aprs_fec_name(aprs_cfg.fec)); } }
	if (aprs_emergency_on()) gfx_text_c(&f_tiny, SAFE_W / 2, 270, ui_tr(TXT_APRS_EMERG_STOP_HINT), C_RED, C_BG);
	else gfx_text_c(&f_tiny, SAFE_W / 2, 270, t, C_CYAN, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 288, ui_tr(TXT_APRS_MAIN_HINT), C_DIM, C_BG);
}
// 1.1.3: the APRS app puts the radio back where it was when it closes (GitHub #67: the VFO stayed on 144.390)
static int aprs_moved, aprs_pv, aprs_pz, aprs_pi; static uint32_t aprs_ph;
// 1.4: APRS is FM. The app put the VFO on the APRS frequency in the VFO's own mode, so a VFO left on DMR heard no
// packets and P2 sent the position as DMR on 144.390: FM while the app has the VFO there, the VFO's own mode after
static int aprs_pm = -1;
static void aprs_vfo_mode(int m)	// the VFO's mode (a Settings > Mode value) set without moving the radio
{
	ui_setting(SET_MODE)->v = (uint8_t)m; *slot(SET_MODE) = (uint8_t)m; settings_dirty();
	radio_set_dmr(m, ui_setting(SET_CC)->v, ui_setting(SET_TS)->v + 1, TG_OF(ui_setting(SET_TG)->v));
}
void aprs_restore(void)
{
	if (aprs_ui.view == AV_SETUP || aprs_ui.view == AV_EDIT) aprs_cfg_dirty();
	aprs_ui.view = AV_LIST;
	if (!aprs_moved) return;
	aprs_moved = 0;
	// 1.8 (GitHub #241: "switches to VFO by itself"): rf.hz is wherever the receiver is this moment, side B or a scan
	// step included, so leaving APRS then left the radio on the APRS VFO. The radio's own frequency says it
	if (rv.hz == radio_aprs_hz() && radio_is_vfo()) { if (aprs_pv) radio_vfo(aprs_ph); else radio_select(aprs_pz, aprs_pi); }	// (tuned elsewhere meanwhile: left there)
	if (aprs_pm >= 0) { aprs_vfo_mode(aprs_pm); aprs_pm = -1; }
}
void aprs_show_card(int i)	// a station's card, from elsewhere (the Weather app)
{
	open_app(A_APRS);
	if (i < 0 || i >= nstations) return;
	aprs_info_i = i; aprs_map = 0; aprs_ui.view = AV_INFO; aprs_draw();
}
void aprs_open(void)
{
	aprs_ui.call_edit = 0; aprs_ui.view = AV_LIST;
	if (rf.hz != radio_aprs_hz()) {			// the APRS frequency (Settings > APRS frequency)
		if (!aprs_moved) { aprs_moved = 1; aprs_pv = radio_is_vfo(); aprs_pz = radio_zone(); aprs_pi = radio_index(); aprs_ph = rv.hz; }
		radio_vfo(radio_aprs_hz());
		if (ui_setting(SET_MODE)->v != 0 && aprs_pm < 0) { aprs_pm = ui_setting(SET_MODE)->v; aprs_vfo_mode(0); }
	}
	radio_decoders(DEC_APRS);
	aprs_list_set();
}
static void call_type(int k)		// phone-style letters on the digit keys
{
	static const char *const keys[10] = { "0", "1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };
	int d = k - K_0;
	if (k == aprs_ui.tap_key && aprs_ui.tap_ms < 1200 && aprs_ui.call_len > 0) { aprs_ui.tap_n++; aprs_ui.call_len--; }
	else aprs_ui.tap_n = 0;
	if (aprs_ui.call_len >= 9) return;
	const char *c = keys[d];
	saved.call[aprs_ui.call_len++] = c[aprs_ui.tap_n % (int)strlen(c)];
	saved.call[aprs_ui.call_len] = 0;
	aprs_ui.tap_key = k; aprs_ui.tap_ms = 0;
}
int aprs_back_key(void)		// Back inside the app: 1 if it stayed in the app
{
	if (aprs_ui.call_edit) { if (aprs_ui.call_len) { saved.call[--aprs_ui.call_len] = 0; aprs_ui.tap_key = 0; } aprs_draw(); return 1; }
	if (aprs_ui.view == AV_EDIT) {
		int n = (int)strlen(aed_buf);
		if (n) { aed_buf[n - 1] = 0; aed_tapkey = -1; aprs_edit_draw(); return 1; }
		aprs_ui.view = aprs_ui.edit_return; aprs_cfg_dirty();
		if (aprs_ui.view == AV_SETUP) list_set(aprs_ui.list, N_ASU, aed_kind ? ASU_CALL : ASU_COMMENT, asu_row);
		aprs_draw(); return 1;
	}
	if (aprs_ui.view == AV_SYM) { aprs_ui.view = AV_SETUP; list_set(aprs_ui.list, N_ASU, ASU_SYM, asu_row); aprs_ui.list->small = 1; aprs_draw(); return 1; }
	if (aprs_ui.view == AV_SETUP) { aprs_cfg_dirty(); aprs_ui.view = AV_LIST; aprs_list_set(); aprs_draw(); return 1; }
	if (aprs_map && aprs_map_team) { aprs_map = 0; aprs_map_team = 0; aprs_ui.view = AV_GROUP; aprs_draw(); return 1; }
	if (aprs_ui.view != AV_LIST || aprs_map) { aprs_ui.view = AV_LIST; aprs_map = 0; aprs_list_set(); aprs_draw(); return 1; }
	return 0;
}
void aprs_key(int k)
{
	if (aprs_ui.call_edit) {
		if (k >= K_0 && k <= K_9) call_type(k);
		else if (k == K_P1 || k == K_P2) saved.ssid = (uint8_t)((saved.ssid + (k == K_P2 ? 1 : 15)) % 16);
		else if (k == K_OK) { aprs_ui.call_edit = 0; settings_dirty(); if (aprs_ui.view == AV_SETUP) list_set(aprs_ui.list, N_ASU, ASU_CALL, asu_row); }
		aprs_draw();
		return;
	}
	if (aprs_ui.view == AV_EDIT) {
		int n = (int)strlen(aed_buf);
		if (aprs_type(k, aed_buf, &n, aed_max, aed_kind)) { aprs_edit_draw(); return; }
		if (k == K_HASH && n) { aed_buf[n - 1] = 0; aed_tapkey = -1; aprs_edit_draw(); return; }
		if (k == K_OK) {
			if (aed_kind) { char c[8]; int s; if (aed_buf[0] && !ax25_parse_call(aed_buf, n, c, &s)) { ui_toast(ui_tr(TXT_APRS_BAD_CALL)); return; } }
			aprs_ui.view = aprs_ui.edit_return;
			if (aprs_ui.view == AV_SETUP) { aprs_cfg_dirty(); list_set(aprs_ui.list, N_ASU, aprs_ui.list->selected, asu_row); }
			aprs_draw();
		}
		return;
	}
	if (aprs_map) {
		if (k == K_0 || k == K_BACK) { aprs_map = 0; if (aprs_map_team) { aprs_map_team = 0; aprs_ui.view = AV_GROUP; } else aprs_list_set(); aprs_draw(); return; }
		if (k == K_UP || k == K_DOWN) { int n = (int)(sizeof map_km / sizeof map_km[0]); aprs_range = (aprs_range + (k == K_UP ? 1 : n - 1)) % n; aprs_draw(); return; }
		if ((k == K_P1 || k == K_P2) && nstations) { aprs_ui.list->selected = (aprs_ui.list->selected + (k == K_P2 ? 1 : nstations - 1)) % nstations; aprs_draw(); return; }
		if (k == K_OK && nstations) { aprs_info_i = aprs_ui.list->selected; aprs_map = 0; aprs_map_team = 0; aprs_ui.view = AV_INFO; aprs_draw(); }
		return;
	}
	if (aprs_ui.view == AV_GROUP) { aprs_group_key(k); return; }
	if (aprs_ui.view == AV_BEACON) {		// 1.5: My beacon
		if (k == K_P2) { const char *w = radio_beacon(); aprs_beacon_draw(0); ui_toast(ui_tr_radio_notice(w)); }
		else if (k == K_HASH) { saved.beacon = beacon_next(saved.beacon); settings_dirty(); aprs_beacon_draw(0); }
		else if (k == K_STAR) { aprs_ui.call_edit = 1; aprs_ui.call_len = (int)strlen(saved.call); aprs_ui.tap_key = 0; aprs_ui.view = AV_LIST; aprs_list_set(); aprs_draw(); }
		return;
	}
	if (aprs_ui.view == AV_INFO) {
		if ((k == K_UP || k == K_DOWN) && nstations) { aprs_info_i = (aprs_info_i + (k == K_DOWN ? 1 : nstations - 1)) % nstations; aprs_info_draw(); return; }
		if (k == K_HASH && aprs_info_i < nstations) {		// GO TO: the compass, pointing at this station
			const station_t *st = &stations[aprs_info_i];
			if (st->lat_e5 == 0x7FFFFFFF) ui_toast(ui_tr(TXT_APRS_STATION_NO_POS)); else nav_goto(1, st->call, st->lat_e5, st->lon_e5);
			return;
		}
		if (k == K_9 && aprs_info_i < nstations) {		// 9: drop this station from the list
			aprs_station_del(aprs_info_i);
			if (!nstations) { aprs_ui.view = AV_LIST; aprs_list_set(); aprs_draw(); }
			else { if (aprs_info_i >= nstations) aprs_info_i = nstations - 1; aprs_info_draw(); }
			ui_toast(ui_tr(TXT_APRS_OFF_LIST)); return;
		}
		if (k == K_0 && aprs_info_i < nstations) {		// QSY: to the frequency it announces
			aprs_qsy_t q;
			if (!aprs_qsy_of(&stations[aprs_info_i], &q)) ui_toast(ui_tr(TXT_APRS_NO_FREQ));
			else if (q.hz < 16000000 || q.hz > rf_rx_max()) ui_toast(ui_tr(TXT_APRS_OUT_FREQ));
			else aprs_qsy_tune(&q);
			return;
		}
		if (k == K_STAR && aprs_info_i < nstations && !(stations[aprs_info_i].flags & ST_OBJ)) {	// into the group, or out of it
			int was = aprs_team_slot(stations[aprs_info_i].call) >= 0, n = aprs_team_toggle(stations[aprs_info_i].call);
			aprs_info_draw();
			ui_toast(n < 0 ? ui_tr(TXT_APRS_FULL_GROUP) : was ? ui_tr(TXT_APRS_GROUP_REMOVED) : ui_tr(TXT_APRS_GROUP_ADDED));
			return;
		}
		if ((k == K_OK || k == K_1) && aprs_info_i < nstations && !(stations[aprs_info_i].flags & ST_OBJ)) {
			strcpy(aprs_to, stations[aprs_info_i].call); aprs_ui.view = AV_MSGS; aprs_msgs_draw(1);
		}
		return;
	}
	if (aprs_ui.view == AV_MSGS) {
		if (aprs_type(k, aprs_comp, &aprs_clen, 67, 0)) { aprs_msgs_draw(0); return; }
		aed_tapkey = -1;
		if (k == K_HASH && aprs_clen) { aprs_comp[--aprs_clen] = 0; aprs_msgs_draw(0); return; }
		if (k == K_STAR) { aprs_edit_open(ui_tr(TXT_APRS_MSG_TO), aprs_to, 9, 1, AV_MSGS); return; }
		if (k == K_UP || k == K_DOWN) { aprs_next_to(k == K_DOWN ? 1 : -1); aprs_msgs_draw(0); return; }
		if (k == K_P1 || k == K_P2) {
			static const char *const quick[] = { "QSL", "73", "OK", "YES", "NO", "QRV?", "ON MY WAY", "CALL ME", "WHERE ARE YOU?", "ALL GOOD" };
			static int qi = -1; int nq = (int)(sizeof quick / sizeof quick[0]);
			qi = k == K_P2 ? (qi + 1) % nq : (qi + nq - 1) % nq;
			strcpy(aprs_comp, quick[qi]); aprs_clen = (int)strlen(aprs_comp);
			aprs_msgs_draw(0); return;
		}
		if (k == K_OK) {
			if (!aprs_to[0]) { ui_toast(ui_tr(TXT_APRS_WHO_TO)); return; }
			if (!aprs_clen) return;
			if (!saved.call[0]) { ui_toast(ui_tr(TXT_APRS_CALL_FIRST_SETUP)); return; }
			if (aprs_msg_send(aprs_to, aprs_comp)) { aprs_clen = 0; aprs_comp[0] = 0; aprs_msgs_draw(0); }
			else ui_toast(ui_tr(TXT_APRS_BAD_TO));
		}
		return;
	}
	if (aprs_ui.view == AV_SYM) {
		int n = NSYMS + 1;
		if (k == K_P2) sym_i = (sym_i + 1) % n;
		else if (k == K_P1) sym_i = (sym_i + n - 1) % n;
		else if (k == K_DOWN) sym_i = sym_i + SYM_COLS < n ? sym_i + SYM_COLS : sym_i % SYM_COLS;
		else if (k == K_UP) sym_i = sym_i >= SYM_COLS ? sym_i - SYM_COLS : sym_i;
		else if (k == K_OK) { aprs_cfg.sym = (uint8_t)sym_i; aprs_cfg_dirty(); aprs_ui.view = AV_SETUP; list_set(aprs_ui.list, N_ASU, ASU_SYM, asu_row); aprs_ui.list->small = 1; aprs_draw(); return; }
		else return;
		aprs_symgrid_draw();
		return;
	}
	if (aprs_ui.view == AV_SETUP) {
		if (k == K_OK || k == K_P2 || k == K_P1) {
			if (aprs_ui.list->selected == ASU_SYM) { sym_i = aprs_cfg.sym <= NSYMS ? aprs_cfg.sym : 0; aprs_ui.view = AV_SYM; aprs_symgrid_draw(); return; }
			if (aprs_ui.list->selected == ASU_EMERG) {
				if (k != K_OK) return;
				if (aprs_emergency_on()) { aprs_emergency(0); ui_toast(ui_tr(TXT_APRS_EMERG_OFF)); }
				else if (!saved.call[0]) ui_toast(ui_tr(TXT_RADIO_SET_CALLSIGN_FIRST));
				else if (emerg_arm) { emerg_arm = 0; aprs_emergency(1); ui_toast(gps.fix ? ui_tr(TXT_APRS_EMERG_BEACONS) : ui_tr(TXT_APRS_EMERG_NO_FIX)); }
				else { emerg_arm = 5000; ui_toast(ui_tr(TXT_APRS_EMERG_ARM)); }
				list_row(aprs_ui.list, aprs_ui.list->selected);
				return;
			}
			if (aprs_ui.list->selected == ASU_COMMENT) { aprs_edit_open(ui_tr(TXT_APRS_COMMENT), aprs_cfg.comment, 40, 0, AV_SETUP); return; }
			if (aprs_ui.list->selected == ASU_STATTXT) { aprs_edit_open(ui_tr(TXT_APRS_STATUS_TEXT), aprs_cfg.status, 40, 0, AV_SETUP); return; }
			if (aprs_ui.list->selected == ASU_CALL) { aprs_ui.call_edit = 1; aprs_ui.call_len = (int)strlen(saved.call); aprs_ui.tap_key = 0; aprs_draw(); return; }
			asu_change(k == K_P1 ? -1 : 1);
			list_row(aprs_ui.list, aprs_ui.list->selected);
			if (aprs_ui.list->selected == ASU_QUIET) ui_toast(aprs_cfg.quiet ? ui_tr(TXT_APRS_PACKETS_MUTED) : ui_tr(TXT_APRS_PACKETS_HEARD));
			if (aprs_ui.list->selected == ASU_FEC) { ui_toast(aprs_cfg.fec == FEC_AX25 ? ui_tr(TXT_APRS_FEC_AX25) : aprs_cfg.fec == FEC_IL2P ? ui_tr(TXT_APRS_FEC_IL2P) : ui_tr(TXT_APRS_FEC_FX25)); }
			return;
		}
		list_key(aprs_ui.list, k);
		return;
	}
	// the list
	if (k == K_0) { aprs_map = 1; aprs_draw(); return; }	// 1.1.3: the map
	if (k == K_1) { if (!aprs_to[0]) aprs_next_to(1); aprs_ui.view = AV_MSGS; aprs_msgs_draw(1); return; }
	if (k == K_9) { aprs_ui.view = AV_SETUP; list_set(aprs_ui.list, N_ASU, 0, asu_row); aprs_ui.list->small = 1; aprs_setup_draw(); return; }
	if (k == K_5) { aprs_ui.view = AV_GROUP; aprs_group_draw(1); return; }		// the group (GM)
	if (k == K_2) { aprs_ui.view = AV_BEACON; aprs_beacon_draw(1); return; }	// 1.5: My beacon
	if (k == K_STAR) { aprs_ui.call_edit = 1; aprs_ui.call_len = (int)strlen(saved.call); aprs_ui.tap_key = 0; aprs_draw(); return; }
	if (k == K_HASH) { saved.beacon = beacon_next(saved.beacon); settings_dirty(); aprs_draw(); return; }
	if (k == K_P2) { const char *w = radio_beacon(); aprs_draw(); ui_toast(ui_tr_radio_notice(w)); return; }
	if (k == K_OK && aprs_ui.list->count) { aprs_info_i = aprs_ui.list->selected; aprs_ui.view = AV_INFO; aprs_draw(); return; }
	list_key(aprs_ui.list, k);
}

// a message came in with the messages not on the screen: a banner (as Text's)
static void aprs_banner(void)
{
	const aprs_msg_t *m = aprs_nmsgs ? &aprs_msgs[aprs_nmsgs - 1] : 0;
	if (!m || m->state != MS_GOT) return;
	const color_t bg = C_GROUP;
	char t[80], *p;
	gfx_round(2, 2, SAFE_W - 4, 76, 16, bg, C_BG);
	gfx_round(12, 10, 26, 26, 7, C_GREEN, bg);
	gfx_icon(15, 13, icons_small[IC_APRS], ICON_SMALL, C_WHITE, C_GREEN);
	gfx_text(&f_tiny, 46, 15, ui_tr(TXT_APRS_MSG_BANNER), C_DIM, bg);
	gfx_text_r(&f_tiny, SAFE_W - 14, 15, ui_tr(TXT_UI_NOW), C_DIM, bg);
	p = put_s(t, ui_tr(TXT_UI_FROM_PREFIX)); put_s(p, m->call);
	gfx_text(&f_small, 14, 36, t, C_TEXT, bg);
	text_fit(&f_small, 14, 55, m->text, C_DIM, bg, SAFE_W - 14);
	ui_overlay_hold(5000);
	if (aprs_cfg.alert) chime();
}
static void aprs_emerg_banner(const char *call)	// an emergency heard: a red banner over any screen, two chimes
{
	const color_t bg = C_RED;
	char t[80], *p;
	const station_t *st = 0;
	for (int i = 0; i < nstations; i++) if (!strcmp(stations[i].call, call)) st = &stations[i];
	gfx_round(2, 2, SAFE_W - 4, 76, 16, bg, C_BG);
	gfx_text(&f_tiny, 14, 12, ui_tr(TXT_APRS_EMERG_BANNER), C_WHITE, bg);
	gfx_text(&f_med, 14, 28, call, C_WHITE, bg);
	t[0] = 0;
	if (st && st->lat_e5 != 0x7FFFFFFF && gps.fix) { int d = aprs_bearing(st); p = aprs_put_dist(t, st); p = put_s(p, "  "); p = put_u(p, (uint32_t)d, 1, ' '); p = put_s(p, " "); put_s(p, aprs_compass(d)); }
	else if (st && st->text[0]) { const char *text = aprs_station_text(st); int n = utf8_prefix_len(text, 30); memcpy(t, text, n); t[n] = 0; }
	gfx_text(&f_small, 14, 54, t, C_WHITE, bg);
	ui_overlay_hold(8000);
	chime(); chime();
}
void aprs_ui_tick(uint32_t idle_ms)		// every 100 ms
{
	aprs_ui.tap_ms += 100;
	{ char ec[10]; if (aprs_emerg_new(ec)) { aprs_emerg_banner(ec); ui_mark_emergency_heard(); } }
	{ char tc[10]; int e = aprs_team_event(tc); if (e) aprs_note_banner(e == TEAM_IN ? ui_tr(TXT_CW_IN_RANGE) : ui_tr(TXT_CW_OUT_RANGE), tc, e == TEAM_IN ? RGB(0x1E, 0x8E, 0x3E) : C_ORANGE, e == TEAM_IN ? 1 : 2); }
	eai_tick(idle_ms);
	{ static uint8_t gt; if (ui_is_app(A_APRS) && aprs_ui.view == AV_GROUP && !aprs_map && !ui_overlay_visible() && ++gt >= 10) { gt = 0; aprs_group_draw(0); } }
	{ static uint8_t bt; if (ui_is_app(A_APRS) && aprs_ui.view == AV_BEACON && !aprs_ui.call_edit && !ui_overlay_visible() && ++bt >= 10) { bt = 0; aprs_beacon_draw(0); } }	// 1.5
	emerg_arm = emerg_arm > 100 ? emerg_arm - 100 : 0;
	int nm = aprs_msg_new(), ch = aprs_new();
	int here = ui_is_app(A_APRS) && !aprs_ui.call_edit;
	if (ch && here) {
		if (aprs_ui.view == AV_LIST && !aprs_map) { int keep = aprs_ui.list->selected; list_set(aprs_ui.list, nstations, keep, aprs_row); aprs_ui.list->small = 1; aprs_ui.list->icon = aprs_row_icon; aprs_ui.list->icon_width = APRS_SYM_N; aprs_draw(); }
		else if (aprs_map || aprs_ui.view == AV_INFO) aprs_draw();
		else if (aprs_ui.view == AV_MSGS) aprs_msgs_draw(0);
	}
	if (nm) {
		if (!(here && aprs_ui.view == AV_MSGS)) ui_mark_aprs_unread();
		if (here && aprs_ui.view == AV_MSGS) { if (aprs_cfg.alert) chime(); }
		else { if (!aprs_to[0] && aprs_nmsgs) strcpy(aprs_to, aprs_msgs[aprs_nmsgs - 1].call); aprs_banner(); }
	}
}

void aprs_open_msgs(void) { aprs_ui.view = AV_MSGS; aprs_msgs_draw(1); }
