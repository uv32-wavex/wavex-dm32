// SPDX-License-Identifier: GPL-3.0-or-later
#include "clock.h"
#include "board.h"
#include "chrome.h"
#include "draw.h"
#include "fonts.h"
#include "format.h"
#include "gps.h"
#include "mini.h"
#include "preferences.h"
#include "route.h"
#include "settings.h"
#include "tick.h"
#include "ui.h"
#include "language.h"

static struct {
	uint32_t seconds_acc, stopwatch_ms, stopwatch_refresh_ms;
	uint32_t timer_ms, timer_minutes, timer_refresh_ms, alarm_ms, rtc_refresh_ms;
	uint8_t day, month, year, dst, time_known;
	uint8_t stopwatch_running, timer_running, timer_page, alarm;
	uint8_t editing, digits_entered, rtc_confirm, rtc_ok;
	char digits[11];
	uint8_t rtc_now[7];
} clock;

void time_text(char *t)
{
	static const char none[] = "--:--";	// no time from the GPS yet: don't show a made-up one
	if (!clock.time_known) { strcpy(t, none); return; }
	int h = rv.hour;
	if (!ui_setting(SET_HOURS)->v) h = h % 12 ? h % 12 : 12;
	char *p = put_u(t, (uint32_t)h, 1, ' ');
	*p++ = ':';
	put_u(p, rv.minute, 2, '0');
}

// 1.7: a time of day as the Clock setting says (12 h: "9:05", 24 h: "09:05"); the Inbox and P25's recent calls were
// always 24 h ("00:30" beside a "12:30" clock)
char *put_hm(char *p, int h, int m)
{
	if (!ui_setting(SET_HOURS)->v) { h = h % 12 ? h % 12 : 12; p = put_u(p, (uint32_t)h, 1, ' '); }
	else p = put_u(p, (uint32_t)h, 2, '0');
	*p++ = ':'; return put_u(p, (uint32_t)m, 2, '0');
}

// Local time and date from the GPS: UTC plus the zone, plus an hour in daylight saving
static int32_t days_from_civil(int y, int m, int d)	// days since 1 Jan 2000
{
	y -= m <= 2;
	int era = y / 400, yoe = y - era * 400;
	int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + doe - 730425;
}
static void civil_from_days(int32_t z, int *y, int *m, int *d)
{
	z += 730425;
	int era = z / 146097, doe = z - era * 146097;
	int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	int mp = (5 * doy + 2) / 153;
	*d = doy - (153 * mp + 2) / 5 + 1;
	*m = mp < 10 ? mp + 3 : mp - 9;
	*y = yoe + era * 400 + (*m <= 2);
}
static int32_t nth_sunday(int y, int m, int n)		// n = 1..4, or 5 for the last Sunday
{
	int32_t first = days_from_civil(y, m, 1);
	int dow = (int)((first + 6) % 7);		// 1 Jan 2000 was a Saturday: 0 = Sunday
	int32_t sun = first + (7 - dow) % 7;
	if (n < 5) return sun + 7 * (n - 1);
	int32_t next = days_from_civil(m == 12 ? y + 1 : y, m == 12 ? 1 : m + 1, 1);
	while (sun + 7 < next) sun += 7;
	return sun;
}
// Daylight saving in zone z at a UTC time (minutes since 2000), by itself, to turn a typed local time into UTC too
static int dst_at(int z, int y, int32_t utc)
{
	int dst = 0;
	if (tz_dst[z] == 1) {		// US: 2:00 local, 2nd Sunday of March to 1st Sunday of November
		int32_t on = nth_sunday(y, 3, 2) * 1440 + 120 - tz_min[z];
		int32_t off = nth_sunday(y, 11, 1) * 1440 + 60 - tz_min[z];
		dst = utc >= on && utc < off;
	} else if (tz_dst[z] == 2) {	// Europe: 1:00 UTC, last Sunday of March to last Sunday of October
		dst = utc >= nth_sunday(y, 3, 5) * 1440 + 60 && utc < nth_sunday(y, 10, 5) * 1440 + 60;
	} else if (tz_dst[z] == 3) {	// 1.1.3 Australia: 2:00 standard time, 1st Sunday of October to 1st Sunday of April
		dst = utc >= nth_sunday(y, 10, 1) * 1440 + 120 - tz_min[z] || utc < nth_sunday(y, 4, 1) * 1440 + 120 - tz_min[z];
	} else if (tz_dst[z] == 4) {	// 1.1.3 New Zealand: 2:00 standard time, last Sunday of September to 1st Sunday of April
		dst = utc >= nth_sunday(y, 9, 5) * 1440 + 120 - tz_min[z] || utc < nth_sunday(y, 4, 1) * 1440 + 120 - tz_min[z];
	}
	return dst;
}
// The clock is the GPS's time, running by itself (gps.c), or one from APRS or typed. With no date (a time of
// day from APRS) the date last known (1.5: saved.x[43..44], year 7 bits, month 4, day 5) says whether it is summer time, and no date is shown.
void local_time(void)
{
	int z = ui_setting(SET_TZ)->v, dated = gps.have_time;
	int yy = gps.year, mo = gps.month, dd = gps.day;
	if (dated && ((int)xbits(43, 11, 5) != dd || (int)xbits(43, 7, 4) != mo || (int)xbits(43, 0, 7) != yy)) { xbits_set(43, 0, 7, (uint32_t)yy); xbits_set(43, 7, 4, (uint32_t)mo); xbits_set(43, 11, 5, (uint32_t)dd); settings_dirty(); }
	if (!dated) { yy = (int)xbits(43, 0, 7); mo = (int)xbits(43, 7, 4); dd = (int)xbits(43, 11, 5); }
	int known = yy >= 24 && mo >= 1 && mo <= 12 && dd >= 1;		// (a date to go by, at least for the season)
	int y = 2000 + (known ? yy : 26);
	int32_t day = days_from_civil(y, known ? mo : 1, known ? dd : 1);
	int32_t utc = day * 1440 + gps.hour * 60 + gps.minute;	// minutes since 2000, UTC
	if (z >= NTZ) z = 8;
	int dst = known ? dst_at(z, y, utc) : 0;
	int32_t loc = utc + tz_off(z) + dst * 60;
	int32_t ld = loc >= 0 ? loc / 1440 : (loc - 1439) / 1440;
	int32_t mins = loc - ld * 1440;
	int ly, lm, ldd;
	civil_from_days(ld, &ly, &lm, &ldd);
	rv.hour = (uint8_t)(mins / 60);
	rv.minute = (uint8_t)(mins % 60);
	if (dated) { clock.day = (uint8_t)ldd; clock.month = (uint8_t)lm; clock.year = (uint8_t)(ly - 2000); } else clock.day = 0;	// (no date to show)
	clock.dst = (uint8_t)dst;
}

// ---- clock: the time, the date and a stopwatch ----
// (Copyright (C) 2026 Manuel - EA7JRS.) Seconds, the day of the week, UTC beside the local time, where the time
// comes from and how long ago, and a page to type it when there is no GPS (Down).
static void clock_set_draw(int full)
{
	char t[24];
	if (full) {
		app_title(ui_tr(TXT_CLOCK_SET));
		gfx_round(CARD_X, 56, CARD_W, 116, 14, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 182, ui_tr(TXT_CLOCK_LOCAL_HINT), C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 198, ui_tr(TXT_CLOCK_INPUT_ORDER), C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 222, ui_tr(TXT_CLOCK_SET_HINT), C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 238, ui_tr(TXT_CLOCK_DELETE_HINT), C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, ui_tr(TXT_CLOCK_GPS_AUTO), C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, ui_tr(TXT_CLOCK_GPS_TIME), C_DIM, C_BG);
	}
	char d[16];		// the time and the date typed so far, in one panel painted whole (it is drawn every second)
	for (int i = 0; i < 4; i++) t[i + (i >= 2)] = i < clock.digits_entered ? clock.digits[i] : '-';
	t[2] = ':'; t[5] = 0;
	for (int i = 0; i < 6; i++) d[i + i / 2] = 4 + i < clock.digits_entered ? clock.digits[4 + i] : '-';
	d[2] = d[5] = '/'; d[8] = 0;
	{ const char *dmy = ui_tr(TXT_CLOCK_DMY);
	  gfx_item_t it[3] = { { &f_freq, (int16_t)(SAFE_W / 2 - gfx_text_w(&f_freq, t) / 2), 66, clock.digits_entered >= 4 ? C_TEXT : C_ORANGE, t },
			       { &f_med, (int16_t)(SAFE_W / 2 - gfx_text_w(&f_med, d) / 2), 122, clock.digits_entered > 4 ? (clock.digits_entered == 10 ? C_TEXT : C_ORANGE) : C_DIM, d },
			       { &f_tiny, (int16_t)(SAFE_W / 2 - gfx_text_w(&f_tiny, dmy) / 2), 150, C_DIM, dmy } };
	  gfx_text_panel(12, 60, 198, 108, C_CARD, it, 3); }
}
// a local time (day: days from 1 Jan 2000, its year) to UTC, set as the clock from src (known: the date is a real one,
// for summer time; dated: the date is set too)
static int clock_set_local(int src, int32_t day, int y, int hh, int mi, int ss, int known, int dated)
{
	int z = ui_setting(SET_TZ)->v < NTZ ? ui_setting(SET_TZ)->v : 8;
	int32_t utc = day * 1440 + hh * 60 + mi - tz_off(z);
	utc -= (known ? dst_at(z, y, utc - 60) : 0) * 60;	// (summer time, as it would be an hour before: right except in the hour of the change)
	int32_t ud = utc >= 0 ? utc / 1440 : (utc - 1439) / 1440, um = utc - ud * 1440;
	int uy, umo, udd;
	civil_from_days(ud, &uy, &umo, &udd);
	return gps_set_time(src, dated ? uy : 0, umo, udd, (int)(um / 60), (int)(um % 60), ss);
}
// 1.7 (Eric, PR #157): the radio's battery-backed clock (RTC). Its 7 registers as board_rtc_read gives them: seconds,
// minutes, hours, the day (days from 1 Jan 1970, low and high byte), control (bits 1-2: 2 running) and valid (bit 0).
// It keeps the local time (as the factory firmware sets it)
static int clock_rtc_date(const uint8_t rtc[7], int *year, int *month, int *date)
{
	if ((rtc[5] & 6u) != 2u || !(rtc[6] & 1u) || rtc[2] > 23 || rtc[1] > 59 || rtc[0] > 59) return 0;
	civil_from_days((rtc[3] | (rtc[4] << 8)) - 10957, year, month, date);
	return *year >= 2024 && *year <= 2079;
}
int ui_seed_rtc_local(const uint8_t rtc[7])	// at power-on (main.c): the clock from the RTC, until the GPS has the time
{
	int year, month, date;
	if (!clock_rtc_date(rtc, &year, &month, &date) ||
	    !clock_set_local(GPS_TIME_RTC, days_from_civil(year, month, date), year, rtc[2], rtc[1], rtc[0], 1, 1)) return 0;
	clock.time_known = 1;
	local_time();
	return 1;
}
static int clock_gps_ready(void) { return gps.time_src == GPS_TIME_GPS && gps.have_time && gps.tod_ok && gps.fix && gps.time_age_s < 3; }
static int clock_set_apply(void)	// the local time typed, to UTC
{
	int hh = (clock.digits[0] - '0') * 10 + clock.digits[1] - '0', mi = (clock.digits[2] - '0') * 10 + clock.digits[3] - '0';
	if (clock.digits_entered != 4 && clock.digits_entered != 10) return 0;
	if (hh > 23 || mi > 59) return 0;
	int dated = clock.digits_entered == 10;
	int dd = dated ? (clock.digits[4] - '0') * 10 + clock.digits[5] - '0' : (int)xbits(43, 11, 5), mo = dated ? (clock.digits[6] - '0') * 10 + clock.digits[7] - '0' : (int)xbits(43, 7, 4);
	int yy = dated ? (clock.digits[8] - '0') * 10 + clock.digits[9] - '0' : (int)xbits(43, 0, 7);
	int known = yy >= 24 && yy < 80 && mo >= 1 && mo <= 12 && dd >= 1 && dd <= 31;
	if (dated && !known) return 0;
	int y = 2000 + (known ? yy : 26);
	int ok = clock_set_local(GPS_TIME_HAND, days_from_civil(y, known ? mo : 1, known ? dd : 1), y, hh, mi, 0, known, dated);
	// 1.8 (GitHub #241: "the time must be set again every time the radio is switched on"): only a GPS time was written
	// into the radio's battery-backed clock, so a time typed without GPS was gone at power-off. A typed time with its
	// date goes there too (local time, as power-on reads it back)
	if (ok && known) board_rtc_write((uint16_t)(days_from_civil(y, mo, dd) + 10957), (uint8_t)hh, (uint8_t)mi, 0);
	return ok;
}
// a centred line of text painted once over the full width (issue #74: no clearing first)
// Localize the displayed date; the keypad's day/month/year input order stays unchanged.
static char *clock_date_text(char *p, int year, int month, int day)
{
    static const ui_text_id_t mon[12] = { TXT_CLOCK_JAN, TXT_CLOCK_FEB, TXT_CLOCK_MAR, TXT_CLOCK_APR, TXT_CLOCK_MAY, TXT_CLOCK_JUN, TXT_CLOCK_JUL, TXT_CLOCK_AUG, TXT_CLOCK_SEP, TXT_CLOCK_OCT, TXT_CLOCK_NOV, TXT_CLOCK_DEC };
    if (ui_language_get() == UI_LANG_HU) {
        p = put_u(p, (uint32_t)year, 4, '0'); p = put_s(p, ". ");
        p = put_s(p, ui_tr(mon[(month + 11) % 12])); *p++ = ' ';
        p = put_u(p, (uint32_t)day, 1, ' '); return put_s(p, ".");
    }
    p = put_u(p, (uint32_t)day, 1, ' '); *p++ = ' ';
    p = put_s(p, ui_tr(mon[(month + 11) % 12])); *p++ = ' ';
    return put_u(p, (uint32_t)year, 4, '0');
}
static void clock_rtc_draw(int full)	// 1.7 (Eric, PR #157): Up: the radio's clock set from the GPS, the two compared
{
	char t[40], *p;
	if (full) {
		app_title(ui_tr(TXT_CLOCK_RTC));
		line_c(&f_tiny, 236, 16, 238, ui_tr(TXT_CLOCK_RTC_OFF), C_DIM);
		line_c(&f_tiny, 258, 24, 262, ui_tr(TXT_CLOCK_RTC_HINT), C_DIM);
		clock.rtc_ok = (uint8_t)board_rtc_read(clock.rtc_now); clock.rtc_refresh_ms = 0;
	}
	int ready = clock_gps_ready(), y, mo, d;
	if (clock.time_known) { p = put_u(t, rv.hour, 2, '0'); *p++ = ':'; p = put_u(p, rv.minute, 2, '0'); *p++ = ':'; put_u(p, gps.second, 2, '0'); } else put_s(t, "--:--:--");	// (24 h, as the RTC keeps it)
	line_c(&f_freq, 52, 44, 56, t, C_TEXT);
	if (clock.day) clock_date_text(t, 2000 + clock.year, clock.month, clock.day); else put_s(t, ui_tr(TXT_CLOCK_NO_DATE));
	line_c(&f_small, 96, 20, 96, t, C_TEXT);
	line_c(&f_tiny, 116, 20, 118, ready ? ui_tr(TXT_CLOCK_GPS_LOCAL) : ui_tr(TXT_CLOCK_WAIT_GPS), ready ? C_GREEN : C_ORANGE);
	int ok = clock.rtc_ok && clock_rtc_date(clock.rtc_now, &y, &mo, &d);
	if (ok) { p = put_u(t, clock.rtc_now[2], 2, '0'); *p++ = ':'; p = put_u(p, clock.rtc_now[1], 2, '0'); *p++ = ':'; put_u(p, clock.rtc_now[0], 2, '0'); } else put_s(t, "--:--:--");
	line_c(&f_freq, 140, 44, 144, t, ok ? C_TEXT : C_DIM);
	if (ok) clock_date_text(t, y, mo, d); else put_s(t, clock.rtc_ok ? ui_tr(TXT_CLOCK_NOT_SET) : ui_tr(TXT_CLOCK_READ_FAIL));
	line_c(&f_small, 184, 20, 184, t, ok ? C_TEXT : C_DIM);
	line_c(&f_tiny, 204, 20, 206, ui_tr(TXT_CLOCK_RTC_CURRENT), C_TEAL);
}
static void clock_part(int full)
{
	char t[80], *p;
	if (clock.rtc_confirm) { clock_rtc_draw(full); return; }
	if (clock.editing) { clock_set_draw(full); return; }
	if (full) app_title(ui_tr(TXT_PREF_HOURS));
	time_text(t);
	// issue #74: each line painted once with its background, not cleared first (the time redraws every second)
	int w = gfx_text_w(&f_freq, t), x0 = (SAFE_W - w - (clock.time_known ? 30 : 0)) / 2;
	char sx[4] = ""; if (clock.time_known) *put_u(sx, gps.second, 2, '0') = 0;	// the seconds
	// 1.7: on the 12 h clock, AM or PM above the seconds (the big time alone didn't say which)
	{ gfx_item_t it[3] = { { &f_freq, (int16_t)x0, 56, C_TEXT, t }, { &f_small, (int16_t)(x0 + w + 6), 74, C_DIM, sx }, { &f_tiny, (int16_t)(x0 + w + 7), 60, C_DIM, rv.hour < 12 ? ui_tr(TXT_CLOCK_AM) : ui_tr(TXT_CLOCK_PM) } };
	  gfx_text_panel(0, 56, SAFE_W, 44, C_BG, it, clock.time_known ? (ui_setting(SET_HOURS)->v ? 2 : 3) : 1); }
	if (clock.time_known) {
		static const ui_text_id_t wd[7] = { TXT_CLOCK_SAT, TXT_CLOCK_SUN, TXT_CLOCK_MON, TXT_CLOCK_TUE, TXT_CLOCK_WED, TXT_CLOCK_THU, TXT_CLOCK_FRI };	// (1 Jan 2000 was a Saturday)
		static const char *const std[] = { "HST", "AKST", "PST", "MST", "MST", "CST", "EST", "AST", "UTC", "GMT", "CET",
			"EET", "MSK", "GST", "IST", "ICT", "CST", "AWST", "JST", "ACST", "AEST", "AEST", "NZST", "NST", "BRT", "AZOT", "SAST", "UTC" };
		static const char *const sum[] = { "HST", "AKDT", "PDT", "MDT", "MST", "CDT", "EDT", "ADT", "UTC", "BST", "CEST",
			"EEST", "MSK", "GST", "IST", "ICT", "CST", "AWST", "JST", "ACDT", "AEDT", "AEST", "NZDT", "NDT", "BRT", "AZOST", "SAST", "UTC" };
		int z = ui_setting(SET_TZ)->v < NTZ ? ui_setting(SET_TZ)->v : 8;
		p = t;
		if (clock.day) {
			int32_t dn = days_from_civil(2000 + clock.year, clock.month, clock.day);
			const char *weekday = ui_tr(wd[((dn % 7) + 7) % 7]);
            if (ui_language_get() == UI_LANG_HU) {
                p = clock_date_text(p, 2000 + clock.year, clock.month, clock.day);
                p = put_s(p, ", "); p = put_s(p, weekday);
            } else {
                p = put_s(p, weekday); *p++ = ' ';
                p = clock_date_text(p, 2000 + clock.year, clock.month, clock.day);
            }
            p = put_s(p, "  ");
		} else p = put_s(p, ui_tr(TXT_CLOCK_NO_DATE_SP));
		if (z == TZ_CUSTOM) put_utc_off(p, tz_custom()); else put_s(p, clock.dst ? sum[z] : std[z]);
		if (ui_language_get() != UI_LANG_EN && gfx_text_w(&f_small, t) > SAFE_W) line_c(&f_tiny, 100, 21, 104, t, C_DIM);
		else line_c(&f_small, 100, 21, 102, t, C_DIM);
		p = put_s(t, "UTC "); p = put_u(p, gps.hour, 2, '0'); *p++ = ':'; p = put_u(p, gps.minute, 2, '0'); *p++ = ':'; *put_u(p, gps.second, 2, '0') = 0;
		line_c(&f_small, 121, 20, 121, t, C_TEXT);
		// where it comes from, and how long it has run by itself
		const char *const src[6] = { "", ui_tr(TXT_CLOCK_SRC_GPS), ui_tr(TXT_CLOCK_SRC_STATION), ui_tr(TXT_CLOCK_SRC_MANUAL), ui_tr(TXT_CLOCK_SRC_RTC), ui_tr(TXT_CLOCK_SRC_RDS) };
		p = put_s(t, src[gps.time_src < 6 ? gps.time_src : 0]);
		uint32_t a = gps.time_age_s;
		if (gps.time_src == GPS_TIME_GPS && a < 3) p = put_s(p, ui_tr(TXT_CLOCK_IN_STEP));
		else if (a < 90) { p = put_s(p, ", "); p = put_u(p, a, 1, ' '); p = put_s(p, ui_tr(TXT_TIME_AGO_S)); }
		else if (a < 5400) { p = put_s(p, ", "); p = put_u(p, a / 60, 1, ' '); p = put_s(p, ui_tr(TXT_TIME_AGO_MIN)); }
		else { p = put_s(p, ", "); p = put_u(p, a / 3600, 1, ' '); p = put_s(p, ui_tr(TXT_TIME_AGO_H)); }
		*p = 0;
		line_c(&f_tiny, 141, 15, 141, t, gps.time_src == GPS_TIME_GPS && a < 3 ? C_GREEN : C_ORANGE);
	} else {
		line_c(&f_small, 100, 21, 102, ui_tr(TXT_CLOCK_NO_TIME), C_DIM);
		line_c(&f_tiny, 121, 20, 124, ui_tr(TXT_CLOCK_FROM_GPS), C_DIM);
		line_c(&f_tiny, 141, 15, 141, ui_tr(TXT_CLOCK_TYPE_TIME), C_DIM);
	}
	if (full) {
		gfx_round(CARD_X, 162, CARD_W, 90, 14, C_CARD, C_BG);
		gfx_text(&f_small, 16, 168, clock.timer_page ? ui_tr(TXT_CLOCK_TIMER) : ui_tr(TXT_CLOCK_STOPWATCH), C_DIM, C_CARD);
		// 1.7: the timer's keys on two lines (one was cut at both edges), each with its colon
		gfx_text_c(&f_tiny, SAFE_W / 2, 260, clock.timer_page ? ui_tr(TXT_CLOCK_TIMER_HINT) : ui_tr(TXT_CLOCK_STOP_HINT), C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 278, clock.timer_page ? ui_tr(TXT_CLOCK_TIMER_MODE) : ui_tr(TXT_CLOCK_MANUAL_HINT), C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 294, ui_tr(TXT_CLOCK_SYNC_HINT), C_DIM, C_BG);	// (PR #157)
	}
	gfx_item_t sw = { &f_freq, 16, 190, C_TEXT, t };	// issue #74: painted once, not cleared first
	if (clock.timer_page) {
		uint32_t s = (clock.timer_running || clock.timer_ms) ? (clock.timer_ms + 999) / 1000 : clock.timer_minutes * 60;
		p = put_u(t, s / 60, 2, '0'); *p++ = ':'; put_u(p, s % 60, 2, '0');
		sw.fg = clock.alarm ? C_RED : clock.timer_running ? C_GREEN : C_TEXT;
	} else {
		uint32_t s = clock.stopwatch_ms / 1000;
		p = put_u(t, s / 60, 2, '0'); *p++ = ':'; p = put_u(p, s % 60, 2, '0'); *p++ = '.'; put_u(p, (clock.stopwatch_ms % 1000) / 100, 1, '0');
		sw.fg = clock.stopwatch_running ? C_GREEN : C_TEXT;
	}
	gfx_text_panel(16, 190, 190, 46, C_CARD, &sw, 1);
}
void clock_draw(void) { clock_part(1); }

int clock_confirm_key(int k)
{
	if (!clock.rtc_confirm) return 0;
	if (k != K_OK && k != K_BACK) return 1;
	clock.rtc_confirm = 0;
	int ready = k == K_OK && clock_gps_ready(), r = RTC_WRITE_FAILED;
	if (ready) {
		local_time();
		if (clock.day && clock.year >= 24 && clock.year < 80) r = board_rtc_write((uint16_t)(days_from_civil(2000 + clock.year, clock.month, clock.day) + 10957), rv.hour, rv.minute, gps.second);
	}
	clock_part(1);
	if (k == K_OK) ui_toast(!ready ? ui_tr(TXT_CLOCK_WAIT_TIME) : r == RTC_WRITE_IN_SYNC ? ui_tr(TXT_CLOCK_RTC_RIGHT) : r == RTC_WRITE_UPDATED ? ui_tr(TXT_CLOCK_RTC_SET) : ui_tr(TXT_CLOCK_RTC_FAIL));
	return 1;
}

void clock_key(int k)
{
	if (clock.editing) {			// the time typed
		if (k >= K_0 && k <= K_9 && clock.digits_entered < 10) clock.digits[clock.digits_entered++] = (char)('0' + k - K_0);
		else if (k == K_STAR && clock.digits_entered) clock.digits_entered--;
		else if (k == K_UP || k == K_DOWN) { clock.editing = 0; clock_part(1); return; }
		else if (k == K_OK) { if (clock_set_apply()) { clock.editing = 0; local_time(); clock.time_known = 1; status_bar(); clock_part(1); ui_toast(ui_tr(TXT_CLOCK_TIME_SET)); return; } ui_toast(clock.digits_entered == 4 || clock.digits_entered == 10 ? ui_tr(TXT_CLOCK_INVALID) : ui_tr(TXT_CLOCK_DIGITS)); }
		clock_part(0);
		return;
	}
	if (k == K_UP) { clock.rtc_confirm = 1; clock_part(1); return; }	// 1.7 (PR #157): the radio's clock from the GPS
	if (k == K_DOWN) { clock.editing = 1; clock.digits_entered = 0; clock_part(1); return; }
	if (k == K_HASH) { clock.timer_page = !clock.timer_page; clock_part(1); return; }
	if (clock.timer_page) {
		if (clock.alarm) { clock.alarm = 0; clock.timer_ms = 0; }
		else if (k >= K_0 && k <= K_9 && !clock.timer_running) { clock.timer_minutes = (clock.timer_minutes * 10 + (uint32_t)(k - K_0)) % 1000; clock.timer_ms = 0; }
		else if (k == K_OK) { if (!clock.timer_running && !clock.timer_ms) clock.timer_ms = clock.timer_minutes * 60000u; if (clock.timer_ms) clock.timer_running = !clock.timer_running; }
		else if (k == K_STAR) { clock.timer_running = 0; clock.timer_ms = 0; clock.timer_minutes = 0; }
		clock_part(0);
		return;
	}
	if (k == K_OK) clock.stopwatch_running = !clock.stopwatch_running;
	if (k == K_STAR) { clock.stopwatch_running = 0; clock.stopwatch_ms = 0; }
	clock_part(0);
	return;
}

void ui_tick_clock_app(uint32_t ms)
{
	if (ui_is_app(A_CLOCK) && clock.rtc_confirm && (clock.rtc_refresh_ms += ms) >= 1000) { clock.rtc_refresh_ms = 0; clock.rtc_ok = (uint8_t)board_rtc_read(clock.rtc_now); clock_part(0); }	// (PR #157)
	if (clock.timer_running) {				// the countdown: at zero the alarm, whatever screen is up
		if (clock.timer_ms <= ms) { clock.timer_ms = 0; clock.timer_running = 0; clock.alarm = 1; ui_toast(ui_tr(TXT_CLOCK_TIMER_DONE)); if (ui_is_app(A_CLOCK)) clock_part(0); }
		else {
			clock.timer_ms -= ms;
			clock.timer_refresh_ms += ms;
			if (clock.timer_refresh_ms >= 250 && ui_is_app(A_CLOCK)) { clock.timer_refresh_ms = 0; clock_part(0); }
		}
	}
	if (clock.alarm) {				// blink until a key on the clock (or 30 s)
		clock.alarm_ms += ms;
		if (clock.alarm_ms % 1000 < ms) { ui_toast(ui_tr(TXT_CLOCK_TIMER_DONE)); backlight((clock.alarm_ms / 1000) & 1); }
		if (clock.alarm_ms > 30000) { clock.alarm = 0; clock.alarm_ms = 0; backlight(1); }
	}
	if (clock.stopwatch_running) {
		clock.stopwatch_ms += ms;
		if (ui_is_app(A_CLOCK)) {
			clock.stopwatch_refresh_ms += ms;
			if (clock.stopwatch_refresh_ms >= 100) { clock.stopwatch_refresh_ms = 0; clock_part(0); }
		}
	}
}

void clock_second_refresh(void)
{
	if (ui_is_app(A_CLOCK) && !clock.stopwatch_running) clock_part(0);
}

void clock_init(void) { clock.time_known = gps.tod_ok; if (clock.time_known) local_time(); }
int clock_has_time(void) { return clock.time_known; }
int clock_dst_active(void) { return clock.dst; }
void ui_time_sync(void) { local_time(); clock.time_known = 1; }

int clock_update_time(uint32_t ms)
{
	int newly_known = 0;
	clock.seconds_acc += ms;
	if (gps.tod_ok) { local_time(); if (!clock.time_known) { clock.time_known = 1; newly_known = 1; } }	// (any time, not only the GPS's)
	else if (clock.seconds_acc >= 60000) { clock.seconds_acc -= 60000; if (++rv.minute == 60) { rv.minute = 0; rv.hour = (uint8_t)((rv.hour + 1) % 24); } }
	if (clock.seconds_acc >= 60000) clock.seconds_acc = 0;
	return newly_known;
}
