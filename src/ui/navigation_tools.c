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
#include "geo.h"
#include "name_entry.h"
#include "navigation.h"
#include "sats.h"
#include "track.h"
#include "waypts.h"

// ---- Waypoints (1.7, GitHub #167): up to 20 named places (waypts.h), saved where you are, typed in, or from the PC.
// The list says how far and which way each is; OK opens one: the rose points at it, with the distance, the bearing,
// where you are and when you are there; # GO TO (with turn and time left). 1.6 had three, in the settings ----
static int wp_i;			// the point open (its index in waypts.c)
static uint8_t wp_v;			// 0 the list, 1 a point, 2 typing a position (latitude, then longitude), 3 typing a name
static uint8_t wp_field;		// typing: 0 latitude, 1 longitude
static char wp_buf[14]; static uint8_t wp_neg; static int32_t wp_lat;
static uint32_t wp_del_ms, wp_move_ms;	// '*' (delete) and OK (move here) want a second press within 3 s
static const char *dir16(int b) { static const char *const n[16] = { "N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE", "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW" }; return n[((b * 10 + 112) / 225) % 16]; }
static char *put_dist_m(char *p, uint32_t m)	// 1.5: metres (feet) when close, else as put_dist10
{
	int u = ui_units();
	if (u != 2 && m < 1000) { p = put_u(p, m, 1, ' '); return put_s(p, " m"); }
	if (u == 2 && m < 300) { p = put_u(p, m * 328 / 100, 1, ' '); return put_s(p, " ft"); }
	return put_dist10(p, (m + 50) / 100);
}
static void wp_row(int i, char *a, char *b)
{
	if (i == 0) { put_s(a, "Save where you are"); put_s(b, gps.fix ? "+" : ""); return; }
	if (i == 1) { put_s(a, "Type a position"); put_s(b, ">"); return; }
	const waypt_t *w = waypts_get(i - 2);
	if (!w) { a[0] = b[0] = 0; return; }
	put_s(a, w->name);
	if (gps.fix) { uint32_t m = geo_metres_e5(gps.lat_e5, gps.lon_e5, w->lat, w->lon); char *p = put_dist_m(b, m); if (m >= 30) { p = put_s(p, " "); put_s(p, dir16(wp_bearing(w->lat, w->lon))); } }
	else put_s(b, ">");
}
static const char *wp_hint(void)
{
	if (wp_del_ms) return "* again: delete this waypoint";
	if (ui_screen_list()->selected >= 2) return "OK: open   #: GO TO   *: delete   0: rename";
	if (waypts_count() >= WP_MAX) return "20 waypoints: delete one to add";
	return ui_screen_list()->selected == 0 && !gps.fix ? "Needs a GPS fix (outside)" : "OK: add one";
}
static void wp_list(int sel) { list_set(ui_screen_list(), 2 + waypts_count(), sel, wp_row); list_draw(ui_screen_list(), "Waypoints", wp_hint()); }
// 1.5 (GitHub #75: "only a point and a line"): an arrow with a head, the four points of the compass, the distance and
// the bearing in large, where you are, and when you are there; the rose is drawn again only when what it shows changes
static uint32_t wp_key = 0xFFFFFFFFu;
static uint8_t wp_there;
static void wp_arrow(int cx, int cy, int r, int b, int w, color_t c)
{
	double t2 = b * M_PI_D / 180, sn = m_sin(t2), cs = m_cos(t2);
	int xe = cx + (int)((r - 4) * sn), ye = cy - (int)((r - 4) * cs);		// the tip
	int xb = cx + (int)((r - 20) * sn), yb = cy - (int)((r - 20) * cs);		// the base of the head
	line(cx, cy, xb, yb, w, c);
	nav_tri(xe, ye, xb + (int)(9 * cs), yb + (int)(9 * sn), xb - (int)(9 * cs), yb - (int)(9 * sn), c);
}
static void wp_card(const char *title, const char *big, const char *help, const char *keys)	// typing a position or a name
{
	app_title(title);
	gfx_round(CARD_X, 80, CARD_W, 60, 14, C_CARD, C_BG);
	gfx_text_c(gfx_text_w(&f_big, big) <= CARD_W - 16 ? &f_big : &f_med, SAFE_W / 2, 94, big, C_TEXT, C_CARD);
	gfx_text_c(&f_small, SAFE_W / 2, 160, help, C_DIM, C_BG);
	gfx_text_c(&f_small, SAFE_W / 2, 184, keys, C_DIM, C_BG);
}
void waypt_draw(int full)
{
	char t[80], *p;
	if (wp_v == 0) { if (full) { ui_screen_list()->row = wp_row; ui_screen_list()->count = 2 + waypts_count(); if (ui_screen_list()->selected >= ui_screen_list()->count) ui_screen_list()->selected = ui_screen_list()->count - 1; list_draw(ui_screen_list(), "Waypoints", wp_hint()); } else list_rows(ui_screen_list()); return; }
	if (wp_v == 2) {
		p = t; if (wp_neg) *p++ = '-'; p = put_s(p, wp_buf); put_s(p, "_");
		gfx_clear(C_BG);
		wp_card(wp_field ? "Longitude" : "Latitude", t, wp_field ? "Degrees, -180 to 180" : "Degrees, -90 to 90", wp_field ? "*: decimal point   #: E / W" : "*: decimal point   #: N / S");
		gfx_text_c(&f_small, SAFE_W / 2, 208, wp_field ? "OK: save   Back: delete" : "OK: next   Back: delete", C_DIM, C_BG);
		return;
	}
	if (wp_v == 3) {
		p = put_s(t, wp_buf); put_s(p, "_");
		gfx_clear(C_BG);
		wp_card("Name", t, "0-9: letters (12 at most)", "Back: delete    OK: save");
		return;
	}
	const waypt_t *w = waypts_get(wp_i);
	if (!w) { wp_v = 0; waypt_draw(1); return; }
	const int cx = SAFE_W / 2, cy = 162, r = 50;
	int fix = gps.fix;
	int32_t la = w->lat, lo = w->lon;
	uint32_t m = fix ? geo_metres_e5(gps.lat_e5, gps.lon_e5, la, lo) : 0;
	int there = fix && m < 30, b = fix && !there ? wp_bearing(la, lo) : -1;
	int course = fix && gps.speed_kmh10 >= 30 && gps.hdg_conf ? (gps.hdg10 + 5) / 10 % 360 : -1;	// moving: your course as a thin line
	uint32_t key = (uint32_t)wp_i | (uint32_t)fix << 5 | (uint32_t)there << 6 | (uint32_t)(b + 1) << 7 | (uint32_t)(course + 1) << 16;
	if (full) {
		gfx_clear(C_BG);
		app_title(w->name);
		gfx_round(CARD_X, 50, CARD_W, 212, 14, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, "P1 P2: other   #: GO TO   0: rename", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "OK twice: move it here   * twice: delete", C_DIM, C_BG);
		wp_key = 0xFFFFFFFFu;
		p = put_coord(t, la, 0); p = put_s(p, "  "); put_coord(p, lo, 1);
		gfx_text_box(&f_tiny, CARD_X + 4, 60, CARD_W - 8, 16, (CARD_W - 8 - gfx_text_w(&f_tiny, t)) / 2, 1, t, C_DIM, C_CARD);
	}
	if (key != wp_key) {					// the rose: north up, the arrow points at the waypoint
		circle(cx, cy, 2 * r + 8, C_CARD, C_CARD);
		for (int a = 0; a < 360; a += 6) { double t2 = a * M_PI_D / 180; gfx_fill(cx + (int)(r * m_sin(t2)), cy - (int)(r * m_cos(t2)), 2, 2, a % 90 ? C_SEP : C_DIM); }
		gfx_text_c(&f_tiny, cx, cy - r + 5, "N", C_RED, C_CARD);
		gfx_text_c(&f_tiny, cx, cy + r - 16, "S", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, cx + r - 9, cy - 6, "E", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, cx - r + 9, cy - 6, "W", C_DIM, C_CARD);
		if (course >= 0) { double t2 = course * M_PI_D / 180; line(cx, cy, cx + (int)((r - 10) * m_sin(t2)), cy - (int)((r - 10) * m_cos(t2)), 1, C_DIM); }
		if (!fix) gfx_text_c(&f_small, cx, cy - 10, "Needs a GPS fix", C_DIM, C_CARD);
		else if (there) { circle(cx, cy, 34, C_GREEN, C_CARD); gfx_text_c(&f_small, cx, cy - 9, "OK", ink_on(C_GREEN), C_GREEN); }
		else { wp_arrow(cx, cy, r, b, 4, C_GREEN); circle(cx, cy, 10, C_TEXT, C_CARD); }
		wp_key = key;
	}
	// the figures, in panels (no flicker when they change)
	if (!fix) put_s(t, "Waiting for the GPS");
	else { p = put_dist_m(t, m); if (b >= 0) { p = put_s(p, "  "); p = put_u(p, (uint32_t)b, 1, ' '); p = put_s(p, " deg "); put_s(p, dir16(b)); } }
	// 1.8 (#208): "223.7 km   341 deg NNW" ran off the card in the medium type: the largest type that fits
	const font_t *ft = !fix ? &f_small : gfx_text_w(&f_med, t) <= CARD_W - 12 ? &f_med : gfx_text_w(&f_small, t) <= CARD_W - 12 ? &f_small : &f_tiny;
	gfx_text_box(ft, CARD_X + 4, 216, CARD_W - 8, 24, (CARD_W - 8 - gfx_text_w(ft, t)) / 2, ft == &f_med ? 0 : ft == &f_small ? 4 : 6, t, fix ? C_TEXT : C_DIM, C_CARD);
	color_t c2 = C_DIM;
	if (there) { put_s(t, ui_units() == 2 ? "You are there (within 100 ft)" : "You are there (within 30 m)"); c2 = C_GREEN; }
	else if (fix) { p = put_s(t, "You "); p = put_coord(p, gps.lat_e5, 0); p = put_s(p, " "); put_coord(p, gps.lon_e5, 1); }
	else put_s(t, "Outside, with a view of the sky");
	gfx_text_box(&f_tiny, CARD_X + 4, 242, CARD_W - 8, 16, (CARD_W - 8 - gfx_text_w(&f_tiny, t)) / 2, 2, t, c2, C_CARD);
	if (there && !wp_there) ui_toast("You have arrived");
	wp_there = (uint8_t)(fix && m < 60 ? (there || wp_there) : 0);	// (again only after 60 m away)
}
static void wp_open(int i) { wp_i = i; wp_v = 1; wp_del_ms = wp_move_ms = 0; wp_there = 0; waypt_draw(1); }
void waypt_open(void) { wp_v = 0; wp_del_ms = wp_move_ms = 0; list_set(ui_screen_list(), 2 + waypts_count(), 0, wp_row); }	// (open_app draws it)
static void wp_type_start(void) { wp_v = 2; wp_field = 0; wp_buf[0] = 0; wp_neg = 0; waypt_draw(1); }
static int32_t wp_parse(const char *s, int neg, int32_t max, int *ok)	// "45.12345" to 1e-5 degree
{
	int32_t whole = 0, frac = 0; int nf = 0, dot = 0, any = 0;
	for (; *s; s++) {
		if (*s == '.') { if (dot) { *ok = 0; return 0; } dot = 1; continue; }
		any = 1;
		if (!dot) { whole = whole * 10 + (*s - '0'); if (whole > 180) { *ok = 0; return 0; } }
		else if (nf < 5) { frac = frac * 10 + (*s - '0'); nf++; }
	}
	while (nf < 5) { frac *= 10; nf++; }
	int32_t v = whole * 100000 + frac;
	*ok = any && v <= max;
	return neg ? -v : v;
}
void waypt_key(int k)
{
	int dig = k >= K_0 && k <= K_9 ? k - K_0 : -1;
	if (wp_v == 2) {					// typing a position
		int n = (int)strlen(wp_buf);
		if (dig >= 0 && n < 9) { wp_buf[n] = (char)('0' + dig); wp_buf[n + 1] = 0; }
		else if (k == K_STAR && n < 9) { int dot = 0; for (int i = 0; i < n; i++) dot |= wp_buf[i] == '.'; if (!dot) { wp_buf[n] = '.'; wp_buf[n + 1] = 0; } }
		else if (k == K_HASH) wp_neg = !wp_neg;
		else if (k == K_OK) {
			int ok = 0; int32_t v = wp_parse(wp_buf, wp_neg, wp_field ? 18000000 : 9000000, &ok);
			if (!ok) { ui_toast(wp_field ? "Longitude: -180 to 180" : "Latitude: -90 to 90"); return; }
			if (!wp_field) { wp_lat = v; wp_field = 1; wp_buf[0] = 0; wp_neg = 0; }
			else {
				waypt_t w; memset(&w, 0, sizeof w); w.lat = wp_lat; w.lon = v;
				if (!waypts_valid(w.lat, w.lon)) { ui_toast("Not a position"); return; }
				char *p = put_s(w.name, "Point "); put_u(p, (uint32_t)waypts_count() + 1, 1, ' ');
				int i = waypts_add(&w);
				if (i < 0) { ui_toast(waypts_count() >= WP_MAX ? "20 waypoints: delete one first" : "Not saved: flash busy"); return; }
				wp_i = i; wp_v = 3; strcpy(wp_buf, w.name); ui_name_multitap_reset();	// then its name
				waypt_draw(1); ui_toast("Saved: now its name"); return;
			}
		}
		else return;
		waypt_draw(1); return;
	}
	if (wp_v == 3) {					// typing a name
		if (dig >= 0) { ui_name_multitap(wp_buf, WP_NAME, k); waypt_draw(1); return; }
		if (k == K_OK) {
			const waypt_t *o = waypts_get(wp_i); if (!o) { wp_v = 0; waypt_draw(1); return; }
			waypt_t w = *o; int n = 0; while (wp_buf[n] == ' ') n++;
			if (!wp_buf[n]) { ui_toast("Type a name"); return; }
			memset(w.name, 0, sizeof w.name); strncpy(w.name, wp_buf + n, WP_NAME);
			if (!waypts_set(wp_i, &w)) { ui_toast("Not saved: flash busy"); return; }
			wp_open(wp_i); ui_toast("Saved"); return;
		}
		return;
	}
	if (wp_v == 1) {					// a point
		const waypt_t *w = waypts_get(wp_i); if (!w) { wp_v = 0; waypt_draw(1); return; }
		if (k != K_STAR) wp_del_ms = 0;
		if (k != K_OK) wp_move_ms = 0;
		if (k == K_P1 || k == K_P2 || k == K_UP || k == K_DOWN) { int n = waypts_count(); wp_open((wp_i + (k == K_P2 || k == K_DOWN ? 1 : n - 1)) % n); return; }
		if (k == K_HASH) { nav_goto(2, w->name, w->lat, w->lon); return; }
		if (k == K_0) { strcpy(wp_buf, w->name); ui_name_multitap_reset(); wp_v = 3; waypt_draw(1); return; }
		if (k == K_STAR) {
			if (!wp_del_ms) { wp_del_ms = 1; ui_toast("* again: delete it"); return; }
			wp_del_ms = 0;
			if (!waypts_del(wp_i)) { ui_toast("Not saved: flash busy"); return; }
			wp_v = 0; wp_list(wp_i + 2 < 2 + waypts_count() ? wp_i + 2 : 1 + waypts_count()); ui_toast("Deleted"); return;
		}
		if (k == K_OK) {
			if (!gps.fix) { ui_toast("No GPS fix yet"); return; }
			if (!wp_move_ms) { wp_move_ms = 1; ui_toast("OK again: move it to where you are"); return; }
			wp_move_ms = 0;
			waypt_t m = *w; gps_best(&m.lat, &m.lon);
			if (!waypts_set(wp_i, &m)) { ui_toast("Not saved: flash busy"); return; }
			wp_open(wp_i); ui_toast(gps.avg_n >= 10 ? "Moved here (averaged)" : "Moved here"); return;
		}
		return;
	}
	// the list
	if (list_key(ui_screen_list(), k)) { wp_del_ms = 0; list_hint(ui_screen_list(), wp_hint()); return; }
	if (k != K_STAR) { int was = wp_del_ms != 0; wp_del_ms = 0; if (was) list_hint(ui_screen_list(), wp_hint()); }
	int pi = ui_screen_list()->selected - 2;
	if (k == K_OK) {
		if (ui_screen_list()->selected == 0) {
			if (!gps.fix) { ui_toast("No GPS fix yet"); return; }
			waypt_t w; memset(&w, 0, sizeof w); gps_best(&w.lat, &w.lon);
			char *p = put_s(w.name, "Point "); put_u(p, (uint32_t)waypts_count() + 1, 1, ' ');
			int i = waypts_add(&w);
			if (i < 0) { ui_toast(waypts_count() >= WP_MAX ? "20 waypoints: delete one first" : "Not saved: flash busy"); return; }
			wp_list(i + 2); ui_toast(gps.avg_n >= 10 ? "Saved here (averaged)   0: name it" : "Saved here   0: name it"); return;
		}
		if (ui_screen_list()->selected == 1) { if (waypts_count() >= WP_MAX) { ui_toast("20 waypoints: delete one first"); return; } wp_type_start(); return; }
		wp_open(pi); return;
	}
	if (pi < 0 || !waypts_get(pi)) return;
	if (k == K_HASH) { const waypt_t *w = waypts_get(pi); nav_goto(2, w->name, w->lat, w->lon); return; }
	if (k == K_0) { wp_i = pi; strcpy(wp_buf, waypts_get(pi)->name); ui_name_multitap_reset(); wp_v = 3; waypt_draw(1); return; }
	if (k == K_STAR) {
		if (!wp_del_ms) { wp_del_ms = 1; list_hint(ui_screen_list(), wp_hint()); return; }
		wp_del_ms = 0;
		if (!waypts_del(pi)) { ui_toast("Not saved: flash busy"); return; }
		wp_list(ui_screen_list()->selected < 2 + waypts_count() ? ui_screen_list()->selected : 1 + waypts_count()); ui_toast("Deleted"); return;
	}
}
int waypt_back(void)		// Back inside the app: typing deletes, then out to the list
{
	if (wp_v == 2) { int n = (int)strlen(wp_buf); if (n) { wp_buf[n - 1] = 0; waypt_draw(1); return 1; } if (wp_field) { wp_field = 0; waypt_draw(1); return 1; } wp_v = 0; wp_list(1); return 1; }
	if (wp_v == 3) { int n = (int)strlen(wp_buf); if (n) { wp_buf[n - 1] = 0; waypt_draw(1); return 1; } wp_open(wp_i); return 1; }
	if (wp_v == 1) { wp_v = 0; wp_list(wp_i + 2); return 1; }
	return 0;
}
void waypt_tick(uint32_t ms)	// the distances and the rose follow you
{
	static uint32_t acc; static uint8_t last_del;
	if (wp_del_ms && (wp_del_ms += ms) > 3000) { wp_del_ms = 0; if (wp_v == 0) list_hint(ui_screen_list(), wp_hint()); }
	if (wp_move_ms && (wp_move_ms += ms) > 3000) wp_move_ms = 0;
	(void)last_del;
	if ((acc += ms) < 2000 || ui_overlay_visible()) return;
	acc = 0;
	if (wp_v == 0 && gps.fix) list_rows(ui_screen_list()); else if (wp_v == 1) waypt_draw(0);
}

// ---- the sleep timer: the radio turns itself off after the time set (main.c asks ui_sleep_due) ----
static uint32_t sleep_left_ms;
void sleep11_set(int v) { static const uint32_t m[] = { 0, 15, 30, 60, 120 }; sleep_left_ms = m[v % 5] * 60000u; }
void sleep11_tick(uint32_t ms)
{
	if (!sleep_left_ms) return;
	uint32_t was = sleep_left_ms;
	sleep_left_ms = sleep_left_ms > ms ? sleep_left_ms - ms : 1;
	if (was > 60000 && sleep_left_ms <= 60000) ui_toast("Sleep: off in 1 minute");
}
int ui_sleep_due(void) { return sleep_left_ms == 1; }

// ---- the satellite pass alarm: a chime and a note this long before a pass begins ----
static double pa_said[MAXSATS];
void pass_alarm_tick(uint32_t ms)
{
	static uint32_t t;
	if (!ui_setting(SET_SATALARM)->v || !gps.have_time || !have_pos() || (t += ms) < 200) return;
	t = 0;
	if (!ui_is_app(A_SAT)) sats_step(jd_now(), obs_lat(), obs_lon(), 1);
	double now = jd_now(), lead = (ui_setting(SET_SATALARM)->v == 1 ? 5.0 : 10.0) / 1440.0;
	for (int i = 0; i < NSATS; i++) {
		double r = passes[i].rise_jd;
		if (r > now && r - now <= lead && pa_said[i] != r && passes[i].max_el >= 10.0) {
			pa_said[i] = r;
			char t2[80], *p = put_s(t2, satdefs[i].name); p = put_s(p, " pass in "); put_u(p, (uint32_t)((r - now) * 1440.0 + 0.5), 1, ' '); p = t2 + strlen(t2); put_s(p, " min");
			backlight(1); ui_toast(t2); beep_tone(880, 120); beep_tone(0, 60); beep_tone(1175, 160); beep_done();
		}
	}
}

// ---- Tools > GPS track ----
static uint32_t tr_clear_ms = 999999;
void trackapp_draw(void)
{
	char t[80], *p;
	app_title("GPS track");
	gfx_round(CARD_X, 56, CARD_W, 150, 14, C_CARD, C_BG);
	uint32_t ev = track_every();
	p = put_s(t, ev ? "Logging every " : "Not logging");
	if (ev) { if (ev >= 60) { p = put_u(p, ev / 60, 1, ' '); put_s(p, " min"); } else { p = put_u(p, ev, 1, ' '); put_s(p, " s"); } }
	gfx_text(&f_small, 16, 66, t, ev ? C_GREEN : C_DIM, C_CARD);
	p = put_u(t, track_points(), 1, ' '); put_s(p, " points saved");
	gfx_text(&f_med, 16, 96, t, C_TEXT, C_CARD);
	gfx_text(&f_small, 16, 130, gps.fix ? "GPS: fix" : "GPS: no fix yet", gps.fix ? C_GREEN : C_ORANGE, C_CARD);
	gfx_text(&f_tiny, 16, 160, "GPX file: on the cable, at", C_DIM, C_CARD);
	gfx_text(&f_tiny, 16, 178, "wavexradio.com/dm32 > Track", C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 262, "OK: start / stop   * twice: clear", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 278, "Settings > Scan & more: how often", C_DIM, C_BG);
}
void trackapp_key(int k)
{
	if (k == K_OK) { ui_setting(SET_TRACK)->v = track_every() ? 0 : (ui_setting(SET_TRACK)->v ? ui_setting(SET_TRACK)->v : 2); if (!track_every() && !ui_setting(SET_TRACK)->v) ui_setting(SET_TRACK)->v = 2; settings_apply(SET_TRACK); trackapp_draw(); return; }
	if (k == K_STAR) { if (tr_clear_ms < 2000) { track_clear(); ui_toast("Track cleared"); trackapp_draw(); tr_clear_ms = 999999; } else { tr_clear_ms = 0; ui_toast("Press * again to clear"); } }
}


void mark_here(void)		// SK2 key set to Mark here: a waypoint where you are, with no menu
{
	if (!gps.fix) { ui_toast("No GPS fix yet"); return; }
	if (waypts_count() >= WP_MAX) { ui_toast("20 waypoints: delete one first"); return; }
	waypt_t w; memset(&w, 0, sizeof w); gps_best(&w.lat, &w.lon);
	char *p = put_s(w.name, "Mark "); put_u(p, (uint32_t)waypts_count() + 1, 1, ' ');
	if (waypts_add(&w) < 0) { ui_toast("Not saved: flash busy"); return; }
	ui_toast(gps.avg_n >= 10 ? "Marked here (averaged)" : "Marked here");
}

void trackapp_elapsed(uint32_t ms) { tr_clear_ms += ms; }

void trackapp_refresh(uint32_t ms)
{
	static uint32_t elapsed, last_points;
	if (ui_overlay_visible() || (elapsed += ms) < 1000) return;
	elapsed = 0;
	if (track_points() != last_points) {
		last_points = track_points();
		trackapp_draw();
	}
}
