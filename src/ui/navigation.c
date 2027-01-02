// SPDX-License-Identifier: GPL-3.0-or-later
#include "navigation.h"
#include "aprs.h"
#include "chrome.h"
#include "clock.h"
#include "draw.h"
#include "fmath.h"
#include "fonts.h"
#include "format.h"
#include "geo.h"
#include "gps.h"
#include "icons.h"
#include "mini.h"
#include "preferences.h"
#include "radio.h"
#include "route.h"
#include "sats.h"
#include "settings.h"
#include "ui.h"

int have_pos(void) { return gps.fix || saved.last_lat != 0x7FFFFFFF; }

// ---- GPS: a sky view of the satellites, their signals and the position ----
// APRS+ (Copyright (C) 2026 Manuel - EA7JRS): the satellites in the colour of their constellation (as the GNSS page of the
// APRS LoRa+ app: GPS green, Galileo blue, BeiDou red, GLONASS grey), solid when they are part of the fix; signal bars;
// 2D / 3D and HDOP; the last position with its age when the fix is lost; metric, nautical or imperial units (OK) and
// the position in degrees or in degrees and minutes (#).
static uint8_t gps_page;			// 0 the satellites and the position, 1 the compass and GO TO, 2 sunrise and sunset
static void nav_draw(int full); static void nav_key(int k); static void sun_draw(int full);
static color_t gps_sys_color(const gps_sat_t *s)
{
	static const color_t c[5] = { C_GREEN, C_GRAY, C_RED, C_BLUE, RGB(200, 200, 205) };
	return c[GPS_SYS(s) > 4 ? 4 : GPS_SYS(s)];
}
void gps_draw_part(int full)
{
	char t[80], *p;
	if (gps_page) { if (gps_page == 1) nav_draw(full); else sun_draw(full); return; }
	if (full) app_title("GPS");
	// sky: rings for 0, 30 and 60 degrees of elevation, north up. Issue #74: drawn again only when a satellite moves, comes
	// or goes (it is made of filled circles, so each drawing blinks); the same for the signal bars and the legend below
	static uint32_t sky_seen, bars_seen; static int16_t legend_seen = -1;
	uint32_t sky = 2166136261u, bars = 2166136261u;
	for (int i = 0; i < gps.nsat; i++) {
		const gps_sat_t *s = &gps.sat[i];
		sky = (sky ^ (uint32_t)(s->elev | s->az << 8 | (s->snr ? 1u : 0u) << 17 | (uint32_t)(s->sys & GPS_SAT_USED ? 1 : 0) << 18 | (uint32_t)s->sys << 19)) * 16777619u;
		bars = (bars ^ (uint32_t)(s->snr | s->prn << 8 | (uint32_t)s->sys << 16)) * 16777619u;
	}
	sky ^= (uint32_t)gps.nsat << 24; bars ^= (uint32_t)gps.nsat << 24;
	static uint16_t prn_at[32];		// the numbers under the bars: drawn again only when they change
	if (full) { sky_seen = ~sky; bars_seen = ~bars; legend_seen = -1; for (int i = 0; i < 32; i++) prn_at[i] = 0xFFFF; }
	int told = 0;				// the module says which satellites it uses (GSA)? if not, all drawn solid
	for (int i = 0; i < gps.nsat; i++) if (gps.sat[i].sys & GPS_SAT_USED) told = 1;
	int cx = 50, cy = 98, r = 44;
	if (sky != sky_seen) { sky_seen = sky;
	gfx_round(cx - r, cy - r, 2 * r, 2 * r, r, C_CARD, C_BG);
	gfx_round(cx - r * 2 / 3, cy - r * 2 / 3, r * 4 / 3, r * 4 / 3, r * 2 / 3, C_GROUP, C_CARD);
	gfx_round(cx - r / 3, cy - r / 3, r * 2 / 3, r * 2 / 3, r / 3, C_SEP, C_GROUP);
	gfx_text_c(&f_tiny, cx, cy - r + 1, "N", C_DIM, C_CARD);
	static const int16_t sn[16] = { 0, 383, 707, 924, 1000, 924, 707, 383, 0, -383, -707, -924, -1000, -924, -707, -383 };
	for (int pass = 0; pass < 2; pass++)	// the ones in the fix on top
	for (int i = 0; i < gps.nsat; i++) {
		const gps_sat_t *s = &gps.sat[i];
		int in = !told || (s->sys & GPS_SAT_USED);
		if (in != pass) continue;
		int rr = (90 - (s->elev > 90 ? 90 : s->elev)) * r / 90;
		int a = ((s->az + 11) / 22) & 15;			// 16 directions
		int x = cx + rr * sn[a] / 1000, y = cy - rr * sn[(a + 4) & 15] / 1000;
		color_t under = rr > r * 2 / 3 ? C_CARD : rr > r / 3 ? C_GROUP : C_SEP;
		color_t c = s->snr ? gps_sys_color(s) : C_DIM;
		gfx_round(x - 4, y - 4, 8, 8, 4, c, under);
		if (!in) gfx_round(x - 2, y - 2, 4, 4, 2, under, c);	// seen but not in the fix: a ring
	}
	}
	// facts on the right, drawn in one go (issue #74)
	int x = 104, y = 52;
	gfx_item_t it[5]; char bf[5][32]; int ni = 0;
#define GP_ADD(y_, s_, c_) do { strncpy(bf[ni], s_, 31); bf[ni][31] = 0; it[ni] = (gfx_item_t){ &f_small, (int16_t)x, (int16_t)(y_), c_, bf[ni] }; ni++; } while (0)
	const char *st = !ui_gps_on() ? "GPS off" : !gps.fix ? (gps.sentences ? "Searching" : "No data") : gps.mode == 2 ? "2D fix" : gps.mode == 3 ? (gps.quality == 2 ? "3D fix +SBAS" : "3D fix") : "Fix";
	GP_ADD(y, st, gps.fix ? (gps.mode == 2 || !gps_good() ? C_ORANGE : C_GREEN) : C_ORANGE);
	p = put_u(t, gps.used, 1, ' '); p = put_s(p, " of "); p = put_u(p, gps.in_view, 1, ' '); put_s(p, " sats");
	GP_ADD(y + 19, t, C_TEXT);
	if (gps.hdop10 && gps.hdop10 < 990) {
		p = put_s(t, "HDOP "); p = put_u(p, gps.hdop10 / 10, 1, ' '); *p++ = '.'; p = put_u(p, gps.hdop10 % 10, 1, '0');
		GP_ADD(y + 38, t, gps.hdop10 <= 20 ? C_TEXT : gps.hdop10 <= 50 ? C_ORANGE : C_RED);
		if (gps.fix) {			// a rough figure: HDOP x 5 m
			int e = gps_error_m();	// (EA7JRS: less once standing still a while, the fixes averaged)
			p = put_s(t, "about "); p = put_u(p, ui_units() == 2 ? (uint32_t)e * 328 / 100 : (uint32_t)e, 1, ' '); p = put_s(p, ui_units() == 2 ? " ft" : " m");
			if (gps.avg_n >= 10) put_s(p, " avg");
			GP_ADD(y + 57, t, gps.avg_n >= 10 ? C_GREEN : C_DIM);
		}
	}
	if (!gps.fix && gps.had_fix) {		// the last position and how old it is
		p = put_s(t, "Last ");
		if (gps.age_s < 60) { p = put_u(p, gps.age_s, 1, ' '); put_s(p, " s ago"); }
		else if (gps.age_s < 3600) { p = put_u(p, gps.age_s / 60, 1, ' '); put_s(p, " min ago"); }
		else { p = put_u(p, gps.age_s / 3600, 1, ' '); put_s(p, " h ago"); }
		GP_ADD(y + 57, t, C_ORANGE);
	}
	if (gps.have_time) {
		p = put_u(t, gps.hour, 2, '0'); *p++ = ':'; p = put_u(p, gps.minute, 2, '0'); *p++ = ':';
		p = put_u(p, gps.second, 2, '0'); put_s(p, " UTC");
		GP_ADD(y + 76, t, C_DIM);
	}
#undef GP_ADD
	gfx_text_panel(x, y, SAFE_W - x, 96, C_BG, it, ni);
	// signals: a bar for each satellite, by constellation; a column at a time, the bar and the space over it, so the
	// row is never cleared (issue #74)
	if (bars != bars_seen) { bars_seen = bars;
	int n = gps.nsat, pitch = 212 / (n < 12 ? 12 : n), k = 0;
	if (pitch > 14) pitch = 14;
	static int pitch_was;
	if (pitch != pitch_was) { pitch_was = pitch; for (int i = 0; i < 32; i++) prn_at[i] = 0xFFFF; }
	if (!n) gfx_fill(0, 145, SAFE_W, 33, C_BG);
	for (int sys = 0; sys < 5 && n; sys++)
	for (int i = 0; i < n; i++) {
		const gps_sat_t *s = &gps.sat[i];
		if ((GPS_SYS(s) > 4 ? 4 : GPS_SYS(s)) != sys) continue;
		int bx = 4 + k++ * pitch, h = s->snr * 22 / 50;
		if (h > 22) h = 22;
		color_t c = gps_sys_color(s);
		if (told && !(s->sys & GPS_SAT_USED)) c = gfx_blend(c, C_BG, 6);
		gfx_fill(bx, 145, pitch, 167 - 145 - h, C_BG);
		if (h) gfx_fill(bx, 167 - h, pitch - 2, h, c);
		gfx_fill(bx + pitch - 2, 167 - h, 2, h, C_BG);
		gfx_fill(bx, 167, pitch - 2, 1, C_SEP);
		gfx_fill(bx + pitch - 2, 167, 2, 1, C_BG);
		if (k - 1 >= 32 || prn_at[k - 1] != s->prn) {
			if (k - 1 < 32) prn_at[k - 1] = (uint16_t)s->prn;
			gfx_fill(bx, 168, pitch, 10, C_BG);
			if (pitch >= 10) { char d[3] = { (char)('0' + s->prn % 100 / 10), (char)('0' + s->prn % 10), 0 }; tiny_num(bx + (pitch - 9) / 2, 170, d, C_DIM); }
		}
	}
	if (n) gfx_fill(4 + k * pitch, 145, SAFE_W - 4 - k * pitch, 33, C_BG);
	for (int i = k; i < 32; i++) prn_at[i] = 0xFFFF;
	}
	// position card
	if (full) gfx_round(CARD_X, 178, CARD_W, 112, 14, C_CARD, C_BG);
	const char *lab[6] = { "Latitude", "Longitude", "Grid", "Altitude", "Speed", "Course" };
	int have = gps.fix || gps.had_fix;
	color_t vc = gps.fix ? C_TEXT : C_DIM;
	gfx_item_t pv[12]; char pb[6][32];	// the labels and the values, drawn in one go (issue #74)
	int32_t bla = gps.lat_e5, blo = gps.lon_e5; gps_best(&bla, &blo);	// (EA7JRS: standing still, the averaged position)
	for (int i = 0; i < 6; i++) {
		int yy = 180 + i * 18;
		pv[i] = (gfx_item_t){ &f_small, 16, (int16_t)yy, C_DIM, lab[i] };
		p = t;
		if (!have) put_s(p, "--");
		else if (i == 0) put_coord(p, bla, 0);
		else if (i == 1) put_coord(p, blo, 1);
		else if (i == 2) geo_locator(bla, blo, 8, t);	// Maidenhead locator, 8 characters (IM66um52)
		else if (i == 3) {
			if (!gps.fix || !gps.alt_ok) put_s(p, gps.fix ? "2D: none" : "--");
			else if (ui_units() == 2) { p = put_fix(p, gps.alt_dm * 328 / 1000, 0); put_s(p, " ft"); }
			else { p = put_fix(p, gps.alt_dm / 10, 0); put_s(p, " m"); }
		}
		else if (!gps.fix) put_s(p, "--");
		else if (i == 4) put_speed(p, gps.speed_kmh10);
		else if (!gps.hdg_conf) put_s(p, "--");
		else {				// true course; stopped: the one of the last movement, dimmed (EA7JRS: slow, from the movement, ~)
			static const char *const pt[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
			int c = (gps.hdg10 + 5) / 10 % 360;
			p = put_u(p, (uint32_t)c, 3, '0'); p = put_s(p, " T  "); p = put_s(p, pt[(c * 2 + 45) / 90 % 8]);
			if (gps.hdg_conf == 1) put_s(p, " ~");
		}
		strncpy(pb[i], t, 31); pb[i][31] = 0;
		pv[6 + i] = (gfx_item_t){ &f_small, (int16_t)(204 - gfx_text_w(&f_small, pb[i])), (int16_t)yy, i == 5 && !gps.speed_kmh10 ? C_DIM : vc, pb[i] };
	}
	gfx_text_panel(16, 180, 190, 6 * 18, C_CARD, pv, 12);
	// the constellations and the keys
	int lk = !ui_gps_on() ? 2 : gps.sentences != 0;	// 1.5 (Discord: where is GPS on?): off says how to turn it on
	if (legend_seen == lk) return;
	legend_seen = (int16_t)lk;
	gfx_fill(0, 290, SAFE_W, 18, C_BG);
	if (lk == 2) gfx_text_c(&f_tiny, SAFE_W / 2, 291, "GPS is off: * turns it on", C_ORANGE, C_BG);
	else if (!gps.sentences) gfx_text_c(&f_tiny, SAFE_W / 2, 291, "No data from the GPS yet", C_DIM, C_BG);
	else {
		static const char *const nm[4] = { "GPS", "GLO", "BDS", "GAL" };
		static const color_t nc[4] = { C_GREEN, C_GRAY, C_RED, C_BLUE };
		int lx = 6;
		for (int i = 0; i < 4; i++) { gfx_round(lx, 295, 6, 6, 3, nc[i], C_BG); gfx_text(&f_tiny, lx + 8, 291, nm[i], C_DIM, C_BG); lx += 10 + gfx_text_w(&f_tiny, nm[i]) + 4; }
		for (int i = 0; i < 3; i++) gfx_round(SAFE_W - 28 + i * 9, 295, 6, 6, 3, i ? C_SEP : C_TEXT, C_BG);	// page 1 of 3 (Down: the compass, the sun)
	}
}
void gps_draw(void) { gps_draw_part(1); }
void gps_key(int k)
{
	if (k == K_UP || k == K_DOWN || k == K_P1 || k == K_P2) { gps_page = (uint8_t)((gps_page + (k == K_DOWN || k == K_P2 ? 1 : 2)) % 3); gps_draw_part(1); return; }
	if (gps_page) { if (gps_page == 1) nav_key(k); return; }
	static const char *const un[3] = { "Metric: km, m, km/h", "Nautical: nm, m, knots", "Imperial: mi, ft, mph" };
	if (k == K_OK) { saved.x[134] = (uint8_t)((ui_units() + 1) % 3 + 1); settings_dirty(); gps_draw_part(0); ui_toast(un[ui_units()]); }
	else if (k == K_HASH) { saved.x[135] ^= 1; settings_dirty(); gps_draw_part(0); ui_toast(saved.x[135] ? "Degrees and minutes" : "Decimal degrees"); }
	else if (k == K_STAR) {			// 1.5: the GPS on or off from here too (Settings > Scan & more > GPS)
		ui_setting(SET_GPS)->v ^= 1; *slot(SET_GPS) = ui_setting(SET_GPS)->v; settings_dirty(); ui_preferences_apply(SET_GPS, 0);
		status_bar(); gps_draw_part(0); ui_toast(ui_gps_on() ? "GPS on: a fix takes a minute" : "GPS off");
	}
}


// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32, APRS+: the compass and GO TO, as the COMPASS page of the APRS LoRa+ tracker, with the dial of the project. The second page of the GPS app
// (Up / Down). The rose turns so that your course is at the top (#: north at the top); with a destination (GO TO on an
// APRS station's card or on a waypoint) an arrow points at it, with the distance, the bearing, how much to turn and the
// time left at the speed you are closing. The radio has no magnetometer: the heading is the GPS course, so it is the
// one of the last movement when you stand still.

static uint8_t nav_kind;		// 0 no destination, 1 an APRS station (followed as it moves), 2 a waypoint
static uint8_t nav_north, nav_arrived, nav_mag;	// nav_mag: courses and bearings from magnetic north
static char nav_name[12];
static int32_t nav_la, nav_lo;
static int nav_last = -1;		// what the rose shows (so it is only drawn again when it changes)

void nav_goto(int kind, const char *name, int32_t la, int32_t lo)
{
	nav_kind = (uint8_t)kind; nav_la = la; nav_lo = lo; nav_arrived = 0;
	int n = 0; while (name[n] && n < 11) { nav_name[n] = name[n]; n++; } nav_name[n] = 0;
	gps_page = 1; open_app(A_GPS);
}
static uint32_t nav_metres(void) { return geo_metres_e5(gps.lat_e5, gps.lon_e5, nav_la, nav_lo); }
// The magnetic declination where you are (WMM, geo.h), in tenths of a degree, + east: worked out again when you have
// moved a quarter of a degree or the date changes
static int nav_decl10(void)
{
	static int32_t at_la = 0x7FFFFFFF, at_lo; static uint8_t at_day; static int16_t d10;
	if (!(gps.fix || gps.had_fix)) return 0;
	int32_t dla = gps.lat_e5 - at_la, dlo = gps.lon_e5 - at_lo;
	if (at_la == 0x7FFFFFFF || dla > 25000 || dla < -25000 || dlo > 25000 || dlo < -25000 || at_day != gps.day) {
		double y = gps.have_time ? wmm_year(2000 + gps.year, gps.month, gps.day) : 2027.0;
		double d = wmm_declination(gps.lat_e5 / 1e5, gps.lon_e5 / 1e5, gps.alt_ok ? gps.alt_dm / 10000.0 : 0.0, y) * 10.0;
		d10 = (int16_t)(d < 0 ? d - 0.5 : d + 0.5);
		at_la = gps.lat_e5; at_lo = gps.lon_e5; at_day = gps.day;
	}
	return d10;
}
// a point at so many degrees from the top, r from the centre and `side` to the right of that ray
static void nav_at(int cx, int cy, int deg, int r, int side, int *x, int *y)
{
	double t = deg * M_PI_D / 180.0, ux = m_sin(t), uy = -m_cos(t);
	double fx = r * ux - side * uy, fy = r * uy + side * ux;
	*x = cx + (int)(fx + (fx < 0 ? -0.5 : 0.5)); *y = cy + (int)(fy + (fy < 0 ? -0.5 : 0.5));
}
// The dial of the APRS LoRa+ project (the rotor dial of the app, the Display and sat-aprs): dark, ticks every 5 degrees,
// numbers every 30, a red N; a two-tone blue needle with a grey counterweight (your course); the destination in amber,
// a dashed line and an index on the rim. The same colours whatever the theme.
#define NV_FACE	RGB(0x0B, 0x16, 0x26)
#define NV_RIM	RGB(0x33, 0x41, 0x55)
#define NV_RING	RGB(0x1E, 0x29, 0x3B)
#define NV_MAJ	RGB(0xE2, 0xE8, 0xF0)
#define NV_MID	RGB(0x94, 0xA3, 0xB8)
#define NV_MIN	RGB(0x47, 0x55, 0x69)
#define NV_N	RGB(0xF8, 0x71, 0x71)
#define NV_AMB	RGB(0xFB, 0xBF, 0x24)
#define NV_B1	RGB(0x7D, 0xD3, 0xFC)
#define NV_B2	RGB(0x02, 0x84, 0xC7)
static void nav_dial(int cx, int cy, int r, int rot, int hdg, int moving, int brg, int live)
{
	int x0, y0, x1, y1, x2, y2;
	circle(cx, cy, 2 * r + 4, NV_RIM, C_BG); circle(cx, cy, 2 * r, NV_FACE, NV_RIM);
	for (int a = 0; a < 360; a += 4) { nav_at(cx, cy, a, r * 58 / 100, 0, &x0, &y0); gfx_fill(x0, y0, 1, 1, NV_RING); }
	for (int a = 0; a < 360; a += 5) {
		int major = a % 30 == 0, mid = a % 10 == 0;
		nav_at(cx, cy, a - rot, r - 2, 0, &x0, &y0); nav_at(cx, cy, a - rot, r - (major ? 11 : mid ? 8 : 5), 0, &x1, &y1);
		line(x0, y0, x1, y1, major ? 2 : 1, major ? NV_MAJ : mid ? NV_MID : NV_MIN);
	}
	for (int a = 0; a < 360; a += 30) {
		nav_at(cx, cy, a - rot, r - 22, 0, &x0, &y0);
		if (a % 90 == 0) { static const char *const nesw[4] = { "N", "E", "S", "W" }; gfx_text_c(&f_small, x0, y0 - 9, nesw[a / 90], a ? RGB(0xF1, 0xF5, 0xF9) : NV_N, NV_FACE); }
		else { char d[4]; *put_u(d, (uint32_t)a, 1, ' ') = 0; tiny_num(x0 - (a < 100 ? 3 : 5), y0 - 2, d, NV_MID); }
	}
	if (brg >= 0) {			// the destination: a dashed line and an index on the rim
		color_t c = live ? NV_AMB : gfx_blend(NV_AMB, NV_FACE, 7);
		for (int k = 10; k < r - 14; k += 7) { nav_at(cx, cy, brg - rot, k, 0, &x0, &y0); nav_at(cx, cy, brg - rot, k + 3, 0, &x1, &y1); line(x0, y0, x1, y1, 2, c); }
		nav_at(cx, cy, brg - rot, r - 12, 0, &x0, &y0); nav_at(cx, cy, brg - rot, r + 1, -6, &x1, &y1); nav_at(cx, cy, brg - rot, r + 1, 6, &x2, &y2);
		nav_tri(x0, y0, x1, y1, x2, y2, c);
	}
	if (hdg >= 0) {			// the needle: your course (dimmed when it is the one of the last movement)
		int a = hdg - rot;
		color_t b1 = moving ? NV_B1 : gfx_blend(NV_B1, NV_FACE, 7), b2 = moving ? NV_B2 : gfx_blend(NV_B2, NV_FACE, 7);
		nav_at(cx, cy, a, 0, -4, &x0, &y0); nav_at(cx, cy, a, -(r * 32 / 100), 0, &x1, &y1); nav_at(cx, cy, a, 0, 4, &x2, &y2);
		nav_tri(x0, y0, x1, y1, x2, y2, NV_MIN);
		nav_at(cx, cy, a, r * 80 / 100, 0, &x1, &y1);
		nav_at(cx, cy, a, 0, -5, &x0, &y0); nav_tri(x0, y0, x1, y1, cx, cy, b1);
		nav_at(cx, cy, a, 0, 5, &x0, &y0); nav_tri(x0, y0, x1, y1, cx, cy, b2);
	}
	circle(cx, cy, 14, NV_B1, NV_FACE); circle(cx, cy, 10, RGB(0x0F, 0x17, 0x2A), NV_B1); circle(cx, cy, 4, NV_B1, NV_FACE);
}
// 1.5: each figure painted once with its background (it was cleared first, a blink every second: issue #74)
static void nav_corner(int k, const char *lab, const char *val, color_t c)	// 0 top left, 1 top right, 2 bottom left, 3 bottom right
{
	int right = k & 1, yl = k < 2 ? 49 : 195, yv = k < 2 ? 64 : 176, lw = k < 2 ? 68 : 54, x = right ? SAFE_W - lw : 0;
	gfx_text_box(&f_tiny, x, yl, lw, 15, right ? lw - 4 - gfx_text_w(&f_tiny, lab) : 4, 0, lab, C_DIM, C_BG);
	gfx_text_box(&f_small, right ? SAFE_W - 50 : 0, yv, 50, 19, right ? 46 - gfx_text_w(&f_small, val) : 4, 0, val, c, C_BG);
}
static void nav_row(int i, const char *lab, const char *val, color_t c)
{
	int y = 215 + i * 18;
	gfx_item_t it[2] = { { &f_small, 16, (int16_t)y, C_DIM, lab }, { &f_small, (int16_t)(204 - gfx_text_w(&f_small, val)), (int16_t)y, c, val } };
	gfx_text_panel(12, y, 198, 18, C_CARD, it, 2);
}
static void nav_var(char *t, int pos, int d10)	// "1.2 W" (WMM)
{
	if (!pos) { put_s(t, "--"); return; }
	int a = d10 < 0 ? -d10 : d10;
	char *p = put_u(t, (uint32_t)a / 10, 1, ' '); *p++ = '.'; p = put_u(p, (uint32_t)a % 10, 1, '0'); put_s(p, d10 < 0 ? " W" : " E");
}
static void nav_draw(int full)
{
	char t[80], *p;
	const int cx = SAFE_W / 2, cy = 129, r = 72;
	if (nav_kind == 1)		// an APRS station: where it is now
		for (int i = 0; i < nstations; i++) if (!strcmp(stations[i].call, nav_name) && stations[i].lat_e5 != 0x7FFFFFFF) { nav_la = stations[i].lat_e5; nav_lo = stations[i].lon_e5; }
	if (full) {
		if (nav_kind) { p = put_s(t, "TO "); put_s(p, nav_name); app_title(t); } else app_title("Compass");
		gfx_round(CARD_X, 211, CARD_W, 80, 14, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 294, nav_kind ? "#: N up  0: true/mag  *: end" : "Up Dn: GPS  #: N up  0: true/mag", C_DIM, C_BG);
		nav_last = -1;
	}
	int pos = gps.fix || gps.had_fix;
	int decl10 = nav_decl10(), shift = nav_mag ? (decl10 + (decl10 < 0 ? -5 : 5)) / 10 : 0;	// true to the north chosen
	int hdg = gps.hdg_conf ? ((gps.hdg10 + 5) / 10 - shift + 720) % 360 : -1;	// (EA7JRS: filtered, gps.c; slow: from the movement)
	int moving = gps.fix && gps.speed_kmh10 > 0;
	int rot = nav_north || hdg < 0 ? 0 : hdg;	// what is at the top
	int brg = -1; uint32_t m = 0;
	if (nav_kind && pos) { brg = (wp_bearing(nav_la, nav_lo) - shift + 720) % 360; m = nav_metres(); }
	int dbrg = brg >= 0 && m < 30 ? -1 : brg;	// there: no direction to show
	int key = rot | (hdg + 1) << 9 | (dbrg + 1) << 18 | moving << 28 | (nav_north && hdg >= 0) << 29;
	// The dial is redrawn whole when the course changes, each second on the move, and that long drawing kept the
	// processor from the digital voice decoder, so frames were made up quieter (GitHub bug 35, OE1PNN: the receiver
	// quieter with the compass open). While a signal is heard the dial waits; the figures go on
	if (key != nav_last && (full || !rv.rx || nav_last < 0)) {
		nav_last = key;
		nav_dial(cx, cy, r, rot, hdg, moving, dbrg, gps.fix);
		if (!pos) gfx_text_c(&f_small, cx, cy + 14, "Needs a GPS fix", C_ORANGE, NV_FACE);
		else if (hdg < 0) {		// 1.5 (GitHub #75): say what gives a heading (the radio has no magnetic compass)
			gfx_text_c(&f_tiny, cx, cy - 20, "No heading yet:", NV_AMB, NV_FACE);
			gfx_text_c(&f_tiny, cx, cy + 12, "move a bit", NV_AMB, NV_FACE);
		}
	}
	// the figures: four in the corners of the dial, the rest on the card
	static const char *const su[3] = { "SPD km/h", "SPD kn", "SPD mph" };
	int u = ui_units();
	color_t vc = gps.fix ? C_TEXT : C_DIM;
	if (hdg < 0) put_s(t, "---"); else *put_u(t, (uint32_t)hdg, 3, '0') = 0;
	nav_corner(0, nav_mag ? "COG M" : "COG T", t, moving ? NV_B1 : C_DIM);
	if (!gps.fix) put_s(t, "--");
	else if (u == 1) { uint32_t k = ((uint32_t)gps.speed_kmh10 * 540 + 500) / 1000; p = put_u(t, k / 10, 1, ' '); *p++ = '.'; *put_u(p, k % 10, 1, '0') = 0; }
	else *put_u(t, (u == 2 ? (uint32_t)gps.speed_kmh10 * 621 / 1000 + 5 : (uint32_t)gps.speed_kmh10 + 5) / 10, 1, ' ') = 0;
	nav_corner(1, su[u], t, vc);
	if (!nav_kind) {
		if (gps.fix && gps.alt_ok) *put_fix(t, u == 2 ? gps.alt_dm * 328 / 1000 : gps.alt_dm / 10, 0) = 0; else put_s(t, "--");
		nav_corner(2, u == 2 ? "ALT ft" : "ALT m", t, vc);
		{ int e = gps_error_m();	// EA7JRS: the likely error, in metres (feet), from the HDOP and the average
		if (e) *put_u(t, (uint32_t)(u == 2 ? e * 328 / 100 : e), 1, ' ') = 0; else put_s(t, "--");
		nav_corner(3, u == 2 ? "ERR ft" : "ERR m", t, gps.hdop10 > 50 ? C_RED : gps.hdop10 > 20 ? C_ORANGE : gps.avg_n >= 10 ? C_GREEN : vc); }
		if (pos) geo_locator(gps.lat_e5, gps.lon_e5, 6, t); else put_s(t, "--");
		nav_row(0, "Grid", t, vc);
		nav_var(t, pos, decl10); nav_row(1, "Variation", t, vc);
		nav_row(2, "Heading", hdg < 0 ? "move to get one" : !gps.hdg_live ? "last movement" : gps.hdg_conf == 2 ? "GPS course, +-5" : "slow, +-15", hdg < 0 ? C_ORANGE : gps.hdg_live && gps.hdg_conf == 2 ? C_GREEN : C_DIM);	// EA7JRS: how far to trust it	// 1.5: no magnetic compass, so the heading is the GPS course
		nav_row(3, "", "GO TO: APRS, Waypoints", C_DIM);
		return;
	}
	const char *du = "DST";
	if (!pos) { nav_corner(2, nav_mag ? "BRG M" : "BRG T", "---", C_DIM); nav_corner(3, "DST", "--", C_DIM); }
	else {
		if (dbrg < 0) put_s(t, "---"); else *put_u(t, (uint32_t)brg, 3, '0') = 0;
		nav_corner(2, nav_mag ? "BRG M" : "BRG T", t, gps.fix ? NV_AMB : C_DIM);
		if (u != 2 && m < 1000) { *put_u(t, m, 1, ' ') = 0; du = "DST m"; }
		else if (u == 2 && m < 300) { *put_u(t, m * 328 / 100, 1, ' ') = 0; du = "DST ft"; }
		else {
			uint32_t v = m / 100; v = u == 1 ? v * 540 / 1000 : u == 2 ? v * 621 / 1000 : v;
			if (v < 1000) { p = put_u(t, v / 10, 1, ' '); *p++ = '.'; *put_u(p, v % 10, 1, '0') = 0; } else *put_u(t, v / 10, 1, ' ') = 0;
			du = u == 1 ? "DST nm" : u == 2 ? "DST mi" : "DST km";
		}
		nav_corner(3, du, t, gps.fix ? NV_AMB : C_DIM);
	}
	if (m >= 60) nav_arrived = 0;
	int arrived = pos && gps.fix && m < 30;
	if (arrived && !nav_arrived) { nav_arrived = 1; ui_toast("You have arrived"); }
	int d = 0, a = 0, vmg10 = 0, steer = pos && moving && hdg >= 0;
	if (steer) { d = (brg - hdg + 540) % 360 - 180; a = d < 0 ? -d : d; vmg10 = (int)(gps.speed_kmh10 * m_cos(d * M_PI_D / 180.0)); }
	if (arrived) nav_row(0, "Turn", "Arrived", C_GREEN);
	else if (!steer) nav_row(0, "Turn", "--", C_DIM);
	else {
		if (a < 5) put_s(t, "on course"); else { p = put_u(t, (uint32_t)a, 1, ' '); put_s(p, d < 0 ? " left" : " right"); }
		nav_row(0, a < 5 ? "Steer" : "Turn", t, a < 5 ? C_GREEN : a > 90 ? C_ORANGE : C_TEXT);
	}
	if (steer && vmg10 >= 10 && !arrived) {			// at the speed you are closing
		uint32_t min = (uint32_t)((uint64_t)m * 60 / ((uint64_t)vmg10 * 100));
		if (min < 100) { p = put_u(t, min ? min : 1, 1, ' '); put_s(p, " min"); }
		else { p = put_u(t, min / 60, 1, ' '); p = put_s(p, " h "); *put_u(p, min % 60, 2, '0') = 0; }
		nav_row(1, "Time left", t, C_TEXT);
		put_speed(t, (uint32_t)vmg10); nav_row(2, "Closing at", t, C_TEXT);
	} else {
		nav_row(1, "Time left", "--", C_DIM);
		nav_row(2, "Closing at", steer && !arrived ? "moving away" : "--", steer && !arrived ? C_ORANGE : C_DIM);
	}
	nav_var(t, pos, decl10); nav_row(3, "Variation", t, vc);
}
static void nav_key(int k)
{
	if (k == K_HASH) { nav_north ^= 1; nav_last = -1; nav_draw(0); ui_toast(nav_north ? "North up" : "Course up"); }
	else if (k == K_STAR && nav_kind) { nav_kind = 0; nav_draw(1); ui_toast("Destination cleared"); }
	else if (k == K_0) { nav_mag ^= 1; nav_last = -1; nav_draw(0); ui_toast(nav_mag ? "Magnetic north" : "True north"); }
	else if (k == K_OK) { saved.x[134] = (uint8_t)((ui_units() + 1) % 3 + 1); settings_dirty(); nav_draw(0); }
}

// ---- satellites: next passes, live look angles, Doppler-corrected tuning ----
double jd_now(void)
{
	return jd_of(2000 + gps.year, gps.month, gps.day, gps.hour, gps.minute, gps.second);
}
double obs_lat(void) { return gps.fix ? gps.lat_e5 / 1e5 : saved.last_lat / 1e5; }
double obs_lon(void) { return gps.fix ? gps.lon_e5 / 1e5 : saved.last_lon / 1e5; }
static char *put_local(char *p, double jd)	// a time as local h:mm
{
	double utc_min = (jd + 0.5 - (double)(long long)(jd + 0.5)) * 1440.0;
	int z = ui_setting(SET_TZ)->v;
	int m = (int)(utc_min + 0.5) + (z < NTZ ? tz_off(z) : 0) + clock_dst_active() * 60;
	m = ((m % 1440) + 1440) % 1440;
	int h = m / 60;
	if (!ui_setting(SET_HOURS)->v) h = h % 12 ? h % 12 : 12;
	p = put_u(p, (uint32_t)h, 1, ' '); *p++ = ':';
	return put_u(p, (uint32_t)(m % 60), 2, '0');
}
// ---- the third page of the GPS app: sunrise and sunset today, the light left (at night, the time to sunrise) and how
// long the day is. Worked out only with this page open, and kept: again for another day or 0.09 degrees (10 km) away.
// The once-a-second call then only counts the minutes, and paints the one line that changed ----
enum { SUN_NODATE, SUN_NOPOS, SUN_DOWN, SUN_UP, SUN_DAY, SUN_NIGHT };
static struct { int32_t la, lo, day; double rise, set, next; int8_t all; uint8_t state; int left; } sun;
static int sun_calcs;			// (tests: how often it was worked out)
static char *put_hmin(char *p, int m) { p = put_u(p, (uint32_t)m / 60, 1, ' '); p = put_s(p, " h "); p = put_u(p, (uint32_t)m % 60, 1, ' '); return put_s(p, " min"); }
static int sun_times(double noon, double *rise, double *set) { sun_calcs++; return geo_sun_times(noon, sun.la / 1e5, sun.lo / 1e5, rise, set); }
static int sun_work(void)		// 1: rise and set are new
{
	int old = sun.state, fresh = 0;
	if (!gps.have_time) { sun.state = SUN_NODATE; return old != SUN_NODATE; }
	if (!have_pos()) { sun.state = SUN_NOPOS; return old != SUN_NOPOS; }
	int z = ui_setting(SET_TZ)->v; double now = jd_now(), off = ((z < NTZ ? tz_off(z) : 0) + clock_dst_active() * 60) / 1440.0;
	int32_t la = gps.fix ? gps.lat_e5 : saved.last_lat, lo = gps.fix ? gps.lon_e5 : saved.last_lon, day = (int32_t)(now + 0.5 + off);
	int32_t dla = la - sun.la, dlo = lo - sun.lo;
	if (day != sun.day || dla > 9000 || dla < -9000 || dlo > 9000 || dlo < -9000) {
		sun.la = la; sun.lo = lo; sun.day = day; sun.next = 0; fresh = 1;
		sun.all = (int8_t)sun_times(day - off, &sun.rise, &sun.set);
	}
	if (sun.all) { sun.state = sun.all > 0 ? SUN_UP : SUN_DOWN; sun.left = 0; return fresh || old != sun.state; }
	double to = now < sun.rise ? sun.rise : sun.set;
	sun.state = now < sun.rise || now >= sun.set ? SUN_NIGHT : SUN_DAY;
	if (now >= sun.set) {			// after sunset: tomorrow's sunrise, looked for once
		double s;
		if (!sun.next && sun_times(day + 1 - off, &sun.next, &s)) sun.next = sun.rise + 1;
		to = sun.next;
	}
	sun.left = (int)((to - now) * 1440.0 + 0.5);
	return fresh || old != sun.state;
}
static void sun_row(int i, const char *lab, const char *val)
{
	int y = 172 + i * 26;
	gfx_item_t it[2] = { { &f_small, 16, (int16_t)y, C_DIM, lab }, { &f_small, (int16_t)(204 - gfx_text_w(&f_small, val)), (int16_t)y, C_TEXT, val } };
	gfx_text_panel(12, y, 196, 20, C_CARD, it, 2);
}
static void sun_draw(int full)
{
	static int left; static uint8_t fix;
	char t[24];
	if (sun_work() || gps.fix != fix) full = 1;
	if (full) {
		fix = gps.fix; left = -1;
		app_title("Sun");
		gfx_text_c(&f_tiny, SAFE_W / 2, 294, "Up: compass   Down: satellites", C_DIM, C_BG);
		if (sun.state <= SUN_NOPOS) { empty_card(IC_WEATHER, C_ORANGE, sun.state ? "No position yet" : "No date yet", sun.state ? "It needs a GPS fix, once" : "The GPS or CLOCK sets it"); return; }
		gfx_round(CARD_X, 56, CARD_W, 96, 14, C_CARD, C_BG);
		gfx_round(CARD_X, 162, CARD_W, 66, 14, C_CARD, C_BG);
		for (int i = 0; i < 2; i++) {
			int x = i ? 160 : 60;
			gfx_text_c(&f_small, x, 70, i ? "Sunset" : "Sunrise", C_DIM, C_CARD);
			if (sun.all) put_s(t, "--"); else *put_local(t, i ? sun.set : sun.rise) = 0;
			gfx_text_c(&f_big, x, 98, t, C_TEXT, C_CARD);
		}
		if (sun.all) put_s(t, sun.all > 0 ? "24 h" : "0 h"); else *put_hmin(t, (int)((sun.set - sun.rise) * 1440.0 + 0.5)) = 0;
		sun_row(1, "Day length", t);
		if (sun.all) sun_row(0, sun.all > 0 ? "No sunset today" : "No sunrise today", "");
		if (!gps.fix) gfx_text_c(&f_tiny, SAFE_W / 2, 240, "From your last GPS position", C_DIM, C_BG);
	}
	if (sun.state < SUN_DAY || sun.left == left) return;
	left = sun.left;
	*put_hmin(t, left) = 0;
	sun_row(0, sun.state == SUN_DAY ? "Light left" : "Sunrise in", t);
}
#ifndef __csky__
int ui_demo_sun(char *t)		// tests: what the page says, "state rise set left", and how often it was worked out
{
	char *p = put_u(t, sun.state, 1, ' ');
	if (sun.state >= SUN_DAY) { *p++ = ' '; p = put_local(p, sun.rise); *p++ = ' '; p = put_local(p, sun.set); *p++ = ' '; p = put_u(p, (uint32_t)sun.left, 1, ' '); }
	*p = 0;
	return sun_calcs;
}
#endif
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: the Satellites app, as the SAT tab of the APRS LoRa+ project. The list sorted by the next pass with a
// countdown; three pages for a satellite: the figures (pass to the second, where it rises, peaks and sets, the two passes
// after it, the age of the orbit data), the sky (the path of the pass and where the satellite is now) and pointing (the
// APRS LoRa+ dial, course up while you walk, with the azimuth in amber). Doppler: the two links followed on every page,
// each one on its own (the 70 cm one moves three times as fast as the 2 m one), the shift shown, a trim for a satellite or
// a radio that is off frequency and the 74.4 Hz tone that arms SO-50.
#define SAT_TRK 13			// points of the path on the sky page
#define SAT_STEP 400			// Hz either link may drift before the radio is tuned again
#define SAT_OLD 14			// days after which the orbit data is called old
static int sat_view = -1, sat_tuned;	// the satellite on screen (its number, not its row)
static uint8_t sat_ord[MAXSATS], sat_page, sat_arm;
static int16_t sat_trim;		// Hz, on the downlink
static uint32_t sat_dn, sat_up;	// where the radio was left
static pass_t sat_nx[2];		// the two passes after the next one
static psearch_t sat_q;
static int8_t sat_nxi;			// which of them is being searched (2: done)
static int16_t trk_az[SAT_TRK]; static int8_t trk_el[SAT_TRK]; static uint8_t trk_n;
static double sat_base;		// the pass the path and the later passes belong to
static int sat_last = -1;

static double obs_alt(void) { return gps.fix && gps.alt_ok ? gps.alt_dm / 10000.0 : 0.05; }
static int sat_ready(void) { return gps.have_time && have_pos(); }
static int sat_class(int s, double now)	// 0 in a pass, 1 a pass to come, 2 searching, 3 none today
{
	const pass_t *p = &passes[s];
	if (p->state == 2) return p->set_jd <= now ? 2 : p->rise_jd <= now ? 0 : 1;
	return p->state == 3 ? 3 : 2;
}
static int sat_sort(ui_list_t *list)		// the rows by what comes first; 1 when the order changed
{
	double now = sat_ready() ? jd_now() : 0;
	int moved = 0, sel = list->selected > 0 && list->selected < NSATS ? sat_ord[list->selected] : -1;	// (the top row stays the top row)
	for (int i = 1; i < NSATS; i++) {
		int s = sat_ord[i], c = sat_class(s, now), j = i;
		double k = c == 0 ? passes[s].set_jd : passes[s].rise_jd;
		while (j > 0) {
			int o = sat_ord[j - 1], oc = sat_class(o, now);
			double ok = oc == 0 ? passes[o].set_jd : passes[o].rise_jd;
			if (oc < c || (oc == c && (c > 1 || ok <= k))) break;
			sat_ord[j] = (uint8_t)o; j--; moved = 1;
		}
		sat_ord[j] = (uint8_t)s;
	}
	list->dimmed = 0;
	for (int i = 0; i < NSATS; i++) {
		int s = sat_ord[i], c = sat_class(s, now);
		if (c == 3 || (c == 1 && passes[s].max_el < 10.0)) list->dimmed |= 1u << i;	// a pass too low to work
		if (moved && s == sel) { list->selected = i; if (list->selected < list->top || list->selected >= list->top + list_visible(list)) list->top = list->selected >= list_visible(list) ? list->selected - list_visible(list) + 1 : 0; }
	}
	return moved;
}
static char *put_cd(char *p, double days)	// a countdown: 4:05, 1 h 23
{
	uint32_t s = days <= 0 ? 0 : (uint32_t)(days * 86400.0 + 0.5);
	if (s < 6000) { p = put_u(p, s / 60, 1, ' '); *p++ = ':'; return put_u(p, s % 60, 2, '0'); }
	p = put_u(p, s / 3600, 1, ' '); p = put_s(p, " h "); return put_u(p, s / 60 % 60, 2, '0');
}
static char *put_shift(char *p, uint32_t now, uint32_t nominal)	// the Doppler shift: +9.8k
{
	int32_t d = (int32_t)(now - nominal), a = d < 0 ? -d : d;
	*p++ = d < 0 ? '-' : '+';
	p = put_u(p, (uint32_t)(a + 50) / 1000, 1, ' '); *p++ = '.'; p = put_u(p, (uint32_t)(a + 50) / 100 % 10, 1, '0'); *p++ = 'k'; *p = 0;
	return p;
}
static char *put_deg(char *p, double el) { int e = (int)(el + 0.5); p = put_u(p, (uint32_t)(e < 0 ? 0 : e), 1, ' '); return put_s(p, " deg"); }
static void sat_row(int i, char *a, char *b)
{
	int s = sat_ord[i];
	strcpy(a, satdefs[s].name);
	if (!sat_ready()) { put_s(b, "needs GPS"); return; }
	double now = jd_now();
	const pass_t *ps = &passes[s];
	char *p = b;
	switch (sat_class(s, now)) {
	case 0: {
		look_t L;
		look(&sats[s], now, obs_lat(), obs_lon(), obs_alt(), &L);
		p = put_s(p, "UP "); p = put_u(p, (uint32_t)(L.el < 0 ? 0 : L.el), 1, ' '); p = put_s(p, "  "); p = put_cd(p, ps->set_jd - now); put_s(p, " left");
		return; }
	case 1:
		if (ps->rise_jd - now < 100.0 / 1440) { p = put_u(p, (uint32_t)((ps->rise_jd - now) * 1440.0 + 0.5), 1, ' '); p = put_s(p, " min"); }
		else p = put_local(p, ps->rise_jd);
		p = put_s(p, "  "); put_deg(p, ps->max_el);
		return;
	case 3: put_s(p, "none today"); return;
	default: put_s(p, "..."); return;
	}
}
static void sats_open(ui_list_t *list, int sel)
{
	if (sat_view < 0 && list->row != sat_row) for (int i = 0; i < MAXSATS; i++) sat_ord[i] = (uint8_t)i;
	list_set(list, NSATS, sel, sat_row); list->small = 1;
	sat_sort(list);
}
static void sat_hint(ui_list_t *list)		// under the list: what OK does, or that the orbit data is old
{
	char t[40], *p;
	int old = 0, y = LIST_Y + list_visible(list) * list_row_height(list) + 8;
	if (gps.have_time) for (int i = 0; i < NSATS; i++) { int a = sats_age_days(i, jd_now()); if (a > old) old = a; }
	gfx_fill(0, y, SAFE_W, 14, C_BG);
	if (old > SAT_OLD) { p = put_s(t, "Orbit data "); p = put_u(p, (uint32_t)old, 1, ' '); put_s(p, " days old: update it"); gfx_text_c(&f_tiny, SAFE_W / 2, y, t, C_ORANGE, C_BG); }
	else gfx_text_c(&f_tiny, SAFE_W / 2, y, "OK: pass, sky, pointing and tuning", C_DIM, C_BG);
}

// ---- the work between ticks: the path of the pass, then the two passes after it, then everybody's next pass ----
void sat_work(void)
{
	if (!sat_ready()) return;
	if (sat_view >= 0 && passes[sat_view].state == 2) {
		const pass_t *ps = &passes[sat_view];
		if (sat_base != ps->rise_jd) { sat_base = ps->rise_jd; trk_n = 0; sat_nxi = -1; sat_nx[0].state = sat_nx[1].state = 0; }
		if (trk_n < SAT_TRK) {
			look_t L;
			look(&sats[sat_view], ps->rise_jd + (ps->set_jd - ps->rise_jd) * trk_n / (SAT_TRK - 1), obs_lat(), obs_lon(), obs_alt(), &L);
			trk_az[trk_n] = (int16_t)L.az; trk_el[trk_n] = (int8_t)(L.el < 0 ? 0 : L.el); trk_n++;
			return;
		}
		if (sat_nxi < 2) {
			if (sat_nxi < 0) { sat_nxi = 0; pass_begin(&sat_q, &sats[sat_view], &sat_nx[0], ps->set_jd + 1.0 / 1440); return; }
			if (pass_step(&sat_q, obs_lat(), obs_lon())) {
				if (sat_nx[sat_nxi].state != 2 || ++sat_nxi >= 2) sat_nxi = 2;
				else pass_begin(&sat_q, &sats[sat_view], &sat_nx[1], sat_nx[0].set_jd + 1.0 / 1440);
			}
			return;
		}
	}
	sats_step(jd_now(), obs_lat(), obs_lon(), 1);
}

// ---- Doppler: the radio follows both links while "tuned" ----
static uint16_t sat_tone(void) { const satdef_t *d = &satdefs[sat_view]; return sat_arm && d->tone ? 744 : d->tone; }
static void sat_follow(const look_t *L, int force)
{
	const satdef_t *d = &satdefs[sat_view];
	uint32_t dn = (uint32_t)((int32_t)doppler(d->down, L->rate_kms, 0) + sat_trim), up = doppler(d->up, L->rate_kms, 1);
	if (!sat_tuned || rv.tx) return;
	uint32_t a = dn > sat_dn ? dn - sat_dn : sat_dn - dn, b = up > sat_up ? up - sat_up : sat_up - up;
	if (force || a >= SAT_STEP || b >= SAT_STEP) { radio_split(dn, up, sat_tone()); sat_dn = dn; sat_up = up; }
}
static void sat_line(int y, const char *l, color_t lc, const char *r, color_t rc)
{
	gfx_fill(12, y, 198, 18, C_CARD);
	if (l) gfx_text(&f_small, 16, y, l, lc, C_CARD);
	if (r) gfx_text_r(&f_small, 204, y, r, rc, C_CARD);
}
static void sat_status(int y, color_t bg)	// what OK did, the trim and the tone
{
	char t[40], *p;
	if (bg == C_BG) gfx_fill(0, y, SAFE_W, 18, bg); else gfx_fill(12, y, 198, 18, bg);
	if (!sat_tuned) { gfx_text_c(&f_small, SAFE_W / 2, y, "OK: tune the radio", C_ORANGE, bg); return; }
	p = put_s(t, "Following Doppler");
	if (sat_trim) { p = put_s(p, " "); *p++ = sat_trim < 0 ? '-' : '+'; p = put_u(p, (uint32_t)(sat_trim < 0 ? -sat_trim : sat_trim) / 1000, 1, ' '); *p++ = '.'; p = put_u(p, (uint32_t)(sat_trim < 0 ? -sat_trim : sat_trim) / 100 % 10, 1, '0'); *p++ = 'k'; *p = 0; }
	if (sat_arm && satdefs[sat_view].tone) put_s(p, " T74.4");
	gfx_text_c(&f_small, SAFE_W / 2, y, t, C_GREEN, bg);
}
// when the pass begins or ends, for a corner or a line: label and countdown; 0 when there is no pass
static int sat_when(char *lab, char *val, double now)
{
	const pass_t *ps = &passes[sat_view];
	int c = sat_class(sat_view, now);
	if (c > 1) { put_s(lab, c == 3 ? "NO PASS" : "PASS"); put_s(val, c == 3 ? "today" : "..."); return 0; }
	put_s(lab, c ? "AOS IN" : "LOS IN"); *put_cd(val, (c ? ps->rise_jd : ps->set_jd) - now) = 0;
	return 1;
}
static void sat_page_data(int full, const look_t *L, double now)
{
	char t[48], r[24], *p;
	const satdef_t *d = &satdefs[sat_view];
	const pass_t *ps = &passes[sat_view];
	if (full) gfx_round(CARD_X, 52, CARD_W, 212, 14, C_CARD, C_BG);
	gfx_fill(12, 58, 198, 34, C_CARD);
	p = put_s(t, "Az "); p = put_u(p, (uint32_t)L->az, 1, ' '); p = put_s(p, "   El ");
	if (L->el < 0) { *p++ = '-'; p = put_u(p, (uint32_t)(-L->el), 1, ' '); } else p = put_u(p, (uint32_t)L->el, 1, ' ');
	gfx_text(&f_big, 16, 58, t, L->el > 0 ? C_GREEN : C_TEXT, C_CARD);
	p = put_u(t, (uint32_t)L->range_km, 1, ' '); put_s(p, " km");
	int rr = (int)(L->rate_kms * 1000); p = put_s(r, rr < 0 ? "-" : "+"); p = put_u(p, (uint32_t)(rr < 0 ? -rr : rr), 1, ' '); put_s(p, " m/s");
	sat_line(94, t, C_DIM, r, C_DIM);
	uint32_t dn = (uint32_t)((int32_t)doppler(d->down, L->rate_kms, 0) + sat_trim), up = doppler(d->up, L->rate_kms, 1);
	gfx_fill(12, 114, 198, 50, C_CARD);
	p = put_s(t, "RX "); put_freq(p, dn, 4); gfx_text(&f_med, 16, 114, t, C_TEXT, C_CARD);
	put_shift(r, dn, (uint32_t)((int32_t)d->down + sat_trim)); gfx_text_r(&f_small, 204, 118, r, C_CYAN, C_CARD);
	p = put_s(t, "TX "); put_freq(p, up, 4); gfx_text(&f_med, 16, 139, t, C_TEXT, C_CARD);
	put_shift(r, up, d->up); gfx_text_r(&f_small, 204, 143, r, C_CYAN, C_CARD);
	int c = sat_class(sat_view, now);
	char lab[12], val[12];
	if (sat_when(lab, val, now)) {
		p = put_s(t, c ? "AOS in " : "LOS in "); put_s(p, val);
		p = put_s(r, "max "); put_deg(p, ps->max_el);
		sat_line(166, t, c ? C_CYAN : C_GREEN, r, ps->max_el < 10.0 ? C_DIM : C_TEXT);
		p = put_local(t, ps->rise_jd); p = put_s(p, " - "); p = put_local(p, ps->set_jd); *p = 0;
		p = put_u(r, (uint32_t)((ps->set_jd - ps->rise_jd) * 1440.0 + 0.5), 1, ' '); put_s(p, " min");
		sat_line(184, t, C_TEXT, r, C_DIM);
		p = put_s(t, "Az "); p = put_u(p, (uint32_t)ps->rise_az, 1, ' '); p = put_s(p, " > "); p = put_u(p, (uint32_t)ps->max_az, 1, ' '); p = put_s(p, " > "); *put_u(p, (uint32_t)ps->set_az, 1, ' ') = 0;
		sat_line(202, t, C_DIM, 0, 0);
		p = put_s(t, "Then ");
		for (int k = 0; k < 2; k++) if (sat_nx[k].state == 2) { p = put_local(p, sat_nx[k].rise_jd); *p++ = ' '; *p++ = '('; p = put_u(p, (uint32_t)(sat_nx[k].max_el + 0.5), 1, ' '); p = put_s(p, ")  "); }
		if (sat_nx[0].state != 2) put_s(p, sat_nxi >= 2 ? "no more today" : "...");
		sat_line(220, t, C_DIM, 0, 0);
	} else {
		sat_line(166, c == 3 ? "No pass in the next day" : "Looking for the pass...", C_DIM, 0, 0);
		gfx_fill(12, 184, 198, 54, C_CARD);
	}
	int age = sats_age_days(sat_view, now);
	p = put_s(r, "data "); p = put_u(p, (uint32_t)age, 1, ' '); put_s(p, " d");
	sat_line(240, d->note, C_DIM, r, age > SAT_OLD ? C_ORANGE : C_DIM);
	sat_status(268, C_BG);
}
// The sky: north up, the horizon on the rim, rings at 30 and 60 degrees; the path of the pass from green (rise) to red (set)
static void sat_sky_xy(int cx, int cy, int r, int az, int el, int *x, int *y) { nav_at(cx, cy, az, r * (90 - (el < 0 ? 0 : el)) / 90, 0, x, y); }
static void sat_sky(int cx, int cy, int r, const look_t *L, int pass)
{
	int x0, y0, x1, y1, x2, y2;
	circle(cx, cy, 2 * r + 4, NV_RIM, C_BG); circle(cx, cy, 2 * r, NV_FACE, NV_RIM);
	for (int a = 0; a < 360; a += 6) { nav_at(cx, cy, a, r / 3, 0, &x0, &y0); gfx_fill(x0, y0, 1, 1, NV_MIN); nav_at(cx, cy, a + 2, r * 2 / 3, 0, &x0, &y0); gfx_fill(x0, y0, 1, 1, NV_MIN); }
	for (int k = 4; k < r; k += 5) { gfx_fill(cx - k, cy, 1, 1, NV_RING); gfx_fill(cx + k, cy, 1, 1, NV_RING); gfx_fill(cx, cy - k, 1, 1, NV_RING); gfx_fill(cx, cy + k, 1, 1, NV_RING); }
	for (int a = 0; a < 360; a += 30) {
		nav_at(cx, cy, a, r - 2, 0, &x0, &y0); nav_at(cx, cy, a, r - (a % 90 ? 6 : 9), 0, &x1, &y1);
		line(x0, y0, x1, y1, a % 90 ? 1 : 2, a % 90 ? NV_MID : NV_MAJ);
	}
	static const char *const nesw[4] = { "N", "E", "S", "W" };
	for (int a = 0; a < 360; a += 90) { nav_at(cx, cy, a, r - 19, 0, &x0, &y0); gfx_text_c(&f_small, x0, y0 - 9, nesw[a / 90], a ? RGB(0xF1, 0xF5, 0xF9) : NV_N, NV_FACE); }
	nav_at(cx, cy, 135, r / 3 + 6, 0, &x0, &y0); tiny_num(x0 - 3, y0 - 2, "60", NV_MID);
	nav_at(cx, cy, 135, r * 2 / 3 + 6, 0, &x0, &y0); tiny_num(x0 - 3, y0 - 2, "30", NV_MID);
	if (pass && trk_n > 1) {
		for (int i = 1; i < trk_n; i++) {
			sat_sky_xy(cx, cy, r, trk_az[i - 1], trk_el[i - 1], &x0, &y0); sat_sky_xy(cx, cy, r, trk_az[i], trk_el[i], &x1, &y1);
			line(x0, y0, x1, y1, 2, NV_B1);
		}
		sat_sky_xy(cx, cy, r, trk_az[0], trk_el[0], &x0, &y0); circle(x0, y0, 9, C_GREEN, NV_FACE);
		if (trk_n == SAT_TRK) { sat_sky_xy(cx, cy, r, trk_az[trk_n - 1], trk_el[trk_n - 1], &x0, &y0); circle(x0, y0, 9, C_RED, NV_FACE); }
	}
	if (L->el > 0) { sat_sky_xy(cx, cy, r, (int)L->az, (int)L->el, &x0, &y0); circle(x0, y0, 13, RGB(0x0F, 0x17, 0x2A), NV_FACE); circle(x0, y0, 9, NV_AMB, RGB(0x0F, 0x17, 0x2A)); }
	else {				// below the horizon: where it is, on the rim
		color_t c = gfx_blend(NV_AMB, NV_FACE, 7);
		nav_at(cx, cy, (int)L->az, r - 10, 0, &x0, &y0); nav_at(cx, cy, (int)L->az, r + 1, -5, &x1, &y1); nav_at(cx, cy, (int)L->az, r + 1, 5, &x2, &y2);
		nav_tri(x0, y0, x1, y1, x2, y2, c);
	}
}
static void sat_page_sky(int full, const look_t *L, double now)
{
	char t[40], lab[12], *p;
	const int cx = SAFE_W / 2, cy = 129, r = 72;
	const satdef_t *d = &satdefs[sat_view];
	const pass_t *ps = &passes[sat_view];
	int pass = sat_class(sat_view, now) < 2;
	if (full) { gfx_round(CARD_X, 211, CARD_W, 80, 14, C_CARD, C_BG); sat_last = -1; }
	int x, y;
	sat_sky_xy(cx, cy, r, (int)L->az, (int)L->el, &x, &y);
	int key = x | y << 9 | (L->el > 0) << 18 | trk_n << 19 | pass << 24;
	if (key != sat_last) { sat_last = key; sat_sky(cx, cy, r, L, pass); }
	*put_u(t, (uint32_t)L->az, 3, '0') = 0; nav_corner(0, "AZ", t, NV_AMB);
	p = t; if (L->el < 0) *p++ = '-'; *put_u(p, (uint32_t)(L->el < 0 ? -L->el : L->el), 1, ' ') = 0; nav_corner(1, "EL", t, L->el > 0 ? C_GREEN : C_DIM);
	int have = sat_when(lab, t, now);
	nav_corner(2, lab, t, !have ? C_DIM : lab[0] == 'L' ? C_GREEN : C_CYAN);
	if (have) *put_u(t, (uint32_t)(ps->max_el + 0.5), 1, ' ') = 0; else put_s(t, "--");
	nav_corner(3, "MAX EL", t, have && ps->max_el >= 10.0 ? C_TEXT : C_DIM);
	if (have) { p = put_local(t, ps->rise_jd); p = put_s(p, " - "); *put_local(p, ps->set_jd) = 0; } else put_s(t, "--");
	nav_row(0, "Pass", t, C_TEXT);
	uint32_t dn = (uint32_t)((int32_t)doppler(d->down, L->rate_kms, 0) + sat_trim), up = doppler(d->up, L->rate_kms, 1);
	p = put_freq(t, dn, 4); *p++ = ' '; put_shift(p, dn, (uint32_t)((int32_t)d->down + sat_trim)); nav_row(1, "RX", t, C_TEXT);
	p = put_freq(t, up, 4); *p++ = ' '; put_shift(p, up, d->up); nav_row(2, "TX", t, C_TEXT);
	sat_status(215 + 3 * 18, C_CARD);
}
// Pointing: the APRS LoRa+ dial with the satellite's azimuth in amber. Walking, the top is your course (no compass in the radio)
static void sat_page_point(int full, const look_t *L, double now)
{
	char t[40], lab[12], *p;
	const int cx = SAFE_W / 2, cy = 129, r = 72;
	if (full) { gfx_round(CARD_X, 211, CARD_W, 80, 14, C_CARD, C_BG); sat_last = -1; }
	int hdg = gps.hdg_conf ? (gps.hdg10 + 5) / 10 % 360 : -1, moving = gps.fix && gps.speed_kmh10 > 0;	// (EA7JRS: the filtered heading)
	int rot = moving && hdg >= 0 ? hdg : 0, az = (int)L->az % 360, up = L->el > 0;
	int key = rot | (hdg + 1) << 9 | az << 18 | moving << 27 | up << 28;
	if (key != sat_last) { sat_last = key; nav_dial(cx, cy, r, rot, hdg, moving, az, up); }
	*put_u(t, (uint32_t)az, 3, '0') = 0; nav_corner(0, "AZ T", t, NV_AMB);
	p = t; if (L->el < 0) *p++ = '-'; *put_u(p, (uint32_t)(L->el < 0 ? -L->el : L->el), 1, ' ') = 0; nav_corner(1, "EL", t, up ? C_GREEN : C_DIM);
	if (hdg < 0) put_s(t, "---"); else *put_u(t, (uint32_t)hdg, 3, '0') = 0;
	nav_corner(2, "COG T", t, moving ? NV_B1 : C_DIM);
	int have = sat_when(lab, t, now);
	nav_corner(3, lab, t, !have ? C_DIM : lab[0] == 'L' ? C_GREEN : C_CYAN);
	if (moving && hdg >= 0) {
		int dd = (az - hdg + 540) % 360 - 180, a = dd < 0 ? -dd : dd;
		if (a < 5) put_s(t, "ahead"); else { p = put_u(t, (uint32_t)a, 1, ' '); put_s(p, dd < 0 ? " left" : " right"); }
		nav_row(0, "Turn", t, a < 5 ? C_GREEN : C_TEXT);
	} else nav_row(0, "Top of the dial", "north", C_DIM);
	// the elevation: a bar from the horizon to overhead, the peak of the pass marked
	nav_row(1, "Raise", "", C_DIM);
	gfx_round(70, 215 + 18 + 5, 134, 8, 4, NV_RING, C_CARD);
	if (up) gfx_round(70, 215 + 18 + 5, 8 + (int)(L->el * 126 / 90), 8, 4, C_GREEN, NV_RING);
	if (have) gfx_fill(70 + 4 + (int)(passes[sat_view].max_el * 126 / 90), 215 + 18 + 3, 2, 12, NV_AMB);
	if (!up) put_s(t, "below the horizon"); else { p = put_deg(t, L->el); put_s(p, L->el > 60 ? ", overhead" : L->el < 15 ? ", low" : ""); }
	nav_row(2, "", t, up ? C_TEXT : C_DIM);
	sat_status(215 + 3 * 18, C_CARD);
}
static void sat_detail(int full)
{
	static const char *const hint[3] = { "Up Dn: sky, pointing   * #: trim", "Up Dn: pointing, figures  * #: trim", "Up Dn: figures, sky   * #: trim" };
	if (full) {
		app_title(satdefs[sat_view].name);
		gfx_fill(0, 48, SAFE_W, 246, C_BG);
	}
	if (!sat_ready()) { if (full) { gfx_round(CARD_X, 52, CARD_W, 212, 14, C_CARD, C_BG); gfx_text_c(&f_small, SAFE_W / 2, 120, "Needs a GPS fix once", C_DIM, C_CARD); } return; }
	if (full) gfx_text_c(&f_tiny, SAFE_W / 2, 294, !sat_page && satdefs[sat_view].tone ? "Up Dn: sky  * #: trim  0: 74.4 Hz" : hint[sat_page], C_DIM, C_BG);
	look_t L;
	double now = jd_now();
	look(&sats[sat_view], now, obs_lat(), obs_lon(), obs_alt(), &L);
	sat_follow(&L, 0);
	if (sat_page == 1) sat_page_sky(full, &L, now); else if (sat_page == 2) sat_page_point(full, &L, now); else sat_page_data(full, &L, now);
}
void sats_draw(ui_list_t *list)
{
	if (sat_view >= 0) { sat_detail(1); return; }
	sat_sort(list);
	list_draw(list, "Satellites", "");
	sat_hint(list);
}
void sats_refresh(ui_list_t *list)		// every second or so
{
	if (sat_view >= NSATS) { sat_view = -1; sat_tuned = 0; sats_open(list, 0); sats_draw(list); return; }	// (a new list came from the website)
	if (sat_view >= 0) { sat_detail(0); return; }
	if (sat_sort(list)) { sats_draw(list); return; }
	for (int i = list->top; i < list->top + list_visible(list) && i < NSATS; i++) list_row(list, i);
}
void sats_key(ui_list_t *list, int k)
{
	if (sat_view < 0) {
		if (k == K_OK && NSATS) {
			sat_view = sat_ord[list->selected]; sat_tuned = 0; sat_page = 0; sat_trim = 0; sat_arm = 0; sat_dn = sat_up = 0;
			sat_base = 0; trk_n = 0; sat_nxi = -1; sat_nx[0].state = sat_nx[1].state = 0;
			sats_draw(list); return;
		}
		list_key(list, k);
		return;
	}
	look_t L;
	int force = 0;
	if (k == K_UP || k == K_DOWN) { sat_page = (uint8_t)((sat_page + (k == K_DOWN ? 1 : 2)) % 3); sat_detail(1); return; }
	if (k == K_OK) { radio_sat_begin(); sat_tuned = 1; force = 1; }	// (FM; Back puts back what the radio was on)
	else if (k == K_STAR || k == K_HASH) { int v = sat_trim + (k == K_HASH ? 500 : -500); sat_trim = (int16_t)(v > 5000 ? 5000 : v < -5000 ? -5000 : v); force = 1; }
	else if (k == K_0 && satdefs[sat_view].tone) { sat_arm = !sat_arm; force = 1; ui_toast(sat_arm ? "Tone 74.4 Hz (arms SO-50)" : "The satellite's tone"); }
	else return;
	if (sat_ready()) { look(&sats[sat_view], jd_now(), obs_lat(), obs_lon(), obs_alt(), &L); sat_follow(&L, force); }
	sat_detail(0);
}


void sats_launch(ui_list_t *list)
{
	sat_view = -1;
	sat_tuned = 0;
	list->row = 0;
	sats_open(list, 0);
}

int sats_back(ui_list_t *list)
{
	if (sat_view < 0) return 0;
	int was = sat_view;
	sat_view = -1;
	sat_tuned = 0;
	sats_open(list, 0);
	for (int i = 0; i < NSATS; i++)
		if (sat_ord[i] == was) sats_open(list, i);
	sats_draw(list);
	return 1;
}

void sats_check_tuning(void)
{
	if (radio_sat_on() && !(ui_is_app(A_SAT) && sat_view >= 0 && sat_tuned)) radio_sat_end();
}
