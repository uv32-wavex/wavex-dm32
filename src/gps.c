// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 GPS: an NMEA reader for RMC, GGA, GSA and GSV from any constellation (GP, GL, GB/BD, GA, GQ, GN).
// APRS+ changes: Copyright (C) 2026 Manuel - EA7JRS
//  - GSA: 2D / 3D, PDOP / HDOP and the satellites that are part of the fix; GGA: fix quality and HDOP
//  - the fix expires when the module stops sending it (it stayed for ever), and the last position keeps its age
//  - satellites kept one by one with a life of a few seconds: the list no longer depends on GPGSV opening the cycle
//    (a module with no GPS satellites in its GSV never cleared it), and the same satellite on two signals counts once
//  - the altitude only from a 3D fix; standing still, no speed and the course of the last movement (GPS wander)
#include "gps.h"
#include "mini.h"

gps_t gps;

static char line[96];
static int len;
static uint16_t upend[24], usedl[24];	// satellites in the fix (system << 8 | number): this cycle's GSA, and the last whole cycle
static uint8_t nupend, nusedl;
static uint32_t rmc_ms, quiet_ms, age_ms, clk_ms, clk_age_ms;
#define SAT_TTL 6		// cycles (RMC) a satellite stays without being seen again

static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

// field i of the sentence (0 = the talker and type), copied into out
static int field(const char *s, int i, char *out, int n)
{
	while (i && *s) { if (*s++ == ',') i--; }
	int k = 0;
	while (*s && *s != ',' && *s != '*' && k < n - 1) out[k++] = *s++;
	out[k] = 0;
	return k;
}

static int32_t num(const char *s, int *frac_digits)	// "123.45" -> 12345, 2
{
	int32_t v = 0; int neg = 0, f = -1;
	if (*s == '-') { neg = 1; s++; }
	for (; *s; s++) {
		if (*s == '.') { f = 0; continue; }
		if (*s < '0' || *s > '9') break;
		v = v * 10 + (*s - '0');
		if (f >= 0) f++;
	}
	if (frac_digits) *frac_digits = f < 0 ? 0 : f;
	return neg ? -v : v;
}

static int32_t scale(const char *s, int digits)	// a decimal number times 10^digits
{
	int f;
	int32_t v = num(s, &f);
	while (f < digits) { v *= 10; f++; }
	while (f > digits) { v /= 10; f--; }
	return v;
}

// "4042.1234" and "N" -> degrees x 100000
static int32_t coord(const char *s, const char *hemi, int deg_digits)
{
	if (!*s) return 0;
	int32_t d = 0;
	for (int i = 0; i < deg_digits && s[i]; i++) d = d * 10 + (s[i] - '0');
	int32_t min_e5 = scale(s + deg_digits, 5);		// minutes x 100000
	int32_t v = d * 100000 + min_e5 / 60;
	return (*hemi == 'S' || *hemi == 'W') ? -v : v;
}

static int nfields(const char *s) { int n = 0; for (; *s && *s != '*'; s++) if (*s == ',') n++; return n; }

static uint8_t sys_of(char talker, int prn, int sysid)
{
	static const uint8_t by_id[6] = { 4, 0, 1, 3, 2, 4 };	// NMEA 4.10 system ID: 1 GPS, 2 GLONASS, 3 Galileo, 4 BeiDou, 5 QZSS
	if (sysid >= 1 && sysid <= 5) return by_id[sysid];
	switch (talker) {
	case 'P': return prn >= 33 && prn <= 64 ? 4 : 0;	// (SBAS comes as GP 33..64)
	case 'L': return 1;
	case 'B': case 'D': return 2;
	case 'A': return 3;
	case 'N': return prn >= 65 && prn <= 96 ? 1 : prn >= 1 && prn <= 32 ? 0 : 4;
	}
	return 4;
}

static void mark_used(void)
{
	for (int i = 0; i < gps.nsat; i++) {
		gps_sat_t *s = &gps.sat[i];
		s->sys &= 7;
		for (int k = 0; k < nusedl; k++) if (usedl[k] == (uint16_t)(s->sys << 8 | s->prn)) { s->sys |= GPS_SAT_USED; break; }
	}
}

static void sat_seen(uint8_t sys, int prn, int el, int az, int snr)
{
	gps_sat_t *s = 0;
	for (int i = 0; i < gps.nsat; i++) if (GPS_SYS(&gps.sat[i]) == sys && gps.sat[i].prn == prn) { s = &gps.sat[i]; break; }
	if (s) { if (s->ttl == SAT_TTL && s->snr > snr) snr = s->snr; }	// seen already this cycle on another signal: the stronger
	else if (gps.nsat < GPS_MAX_SATS) s = &gps.sat[gps.nsat++];
	else if (snr) { for (int i = 0; i < gps.nsat; i++) if (!gps.sat[i].snr) { s = &gps.sat[i]; break; } }	// full: a heard one before a silent one
	if (!s) return;
	s->sys = (uint8_t)(sys | (s->prn == prn ? s->sys & GPS_SAT_USED : 0));
	s->prn = (uint8_t)prn; s->elev = (uint8_t)(el > 90 ? 90 : el); s->az = (uint16_t)(az % 360); s->snr = (uint8_t)(snr > 99 ? 99 : snr); s->ttl = SAT_TTL;
	gps.in_view = gps.nsat;
}

static void cycle(void)		// once a second, with RMC: the fix's satellites of the whole cycle, and the old ones out
{
	if (nupend || gps.mode == 1) { memcpy(usedl, upend, sizeof usedl); nusedl = nupend; }
	nupend = 0;
	int n = 0;
	for (int i = 0; i < gps.nsat; i++) if (gps.sat[i].ttl && --gps.sat[i].ttl) gps.sat[n++] = gps.sat[i];
	gps.nsat = gps.in_view = (uint8_t)n;
	mark_used();
}

static void parse(void)
{
	// checksum
	char *star = 0;
	uint8_t x = 0;
	for (char *p = line + 1; *p; p++) { if (*p == '*') { star = p; break; } x ^= (uint8_t)*p; }
	if (!star || hexv(star[1]) < 0 || hexv(star[2]) < 0 || x != (hexv(star[1]) << 4 | hexv(star[2]))) return;
	gps.sentences++;
	quiet_ms = 0;
	const char *type = line + 3;	// after "$GP"
	char f[16], g[8];
	if (!memcmp(type, "RMC", 3)) {
		rmc_ms = 0;
		// the time, only with a date that can be one (a module that has neither yet counts from 1980, or sends nothing):
		// then it sets the clock, which runs by itself between sentences and after the last one (gps_tick)
		char d[8];
		field(line, 1, f, sizeof f);
		field(line, 9, d, sizeof d);
		if (strlen(f) >= 6 && strlen(d) == 6) {
			int yy = (d[4] - '0') * 10 + d[5] - '0';
			if (yy >= 24 && yy < 80) {
				gps.hour = (uint8_t)((f[0] - '0') * 10 + f[1] - '0');
				gps.minute = (uint8_t)((f[2] - '0') * 10 + f[3] - '0');
				gps.second = (uint8_t)((f[4] - '0') * 10 + f[5] - '0');
				gps.day = (uint8_t)((d[0] - '0') * 10 + d[1] - '0');
				gps.month = (uint8_t)((d[2] - '0') * 10 + d[3] - '0');
				gps.year = (uint8_t)yy;
				gps.have_time = gps.tod_ok = 1; gps.time_src = GPS_TIME_GPS; gps.time_age_s = 0; clk_ms = 0; clk_age_ms = 0;
			}
		}
		field(line, 2, g, sizeof g);
		field(line, 3, f, sizeof f);
		gps.fix = g[0] == 'A' && f[0];
		if (gps.fix) {
			field(line, 4, g, sizeof g); gps.lat_e5 = coord(f, g, 2);
			field(line, 5, f, sizeof f); field(line, 6, g, sizeof g); gps.lon_e5 = coord(f, g, 3);
			field(line, 7, f, sizeof f);
			uint16_t v = (uint16_t)(scale(f, 1) * 1852 / 1000);	// knots -> km/h
			if (v < 15) v = 0;					// under 1.5 km/h: standing still
			gps.speed_kmh10 = v;
			if (v && field(line, 8, f, sizeof f)) { gps.course10 = (uint16_t)scale(f, 1); gps.have_course = 1; }	// (stopped: the course it had)
			gps.had_fix = 1; gps.age_s = 0; age_ms = 0;
		} else { gps.speed_kmh10 = 0; gps.alt_ok = 0; }
		cycle();
	} else if (!memcmp(type, "GGA", 3)) {
		field(line, 6, f, sizeof f); gps.quality = (uint8_t)num(f, 0);
		field(line, 7, f, sizeof f); gps.used = (uint8_t)num(f, 0);
		if (field(line, 8, f, sizeof f)) gps.hdop10 = (uint16_t)scale(f, 1);
		if (gps.quality && gps.mode != 2 && field(line, 9, f, sizeof f)) { gps.alt_dm = scale(f, 1); gps.alt_ok = 1; }
		else if (!gps.quality || gps.mode == 2) gps.alt_ok = 0;	// a 2D fix has no altitude of its own
	} else if (!memcmp(type, "GSA", 3)) {
		int nf = nfields(line), sysid = 0;
		field(line, 2, f, sizeof f); gps.mode = (uint8_t)num(f, 0);
		if (gps.mode < 1 || gps.mode > 3) gps.mode = 0;
		if (field(line, 15, f, sizeof f)) gps.pdop10 = (uint16_t)scale(f, 1);
		if (field(line, 16, f, sizeof f)) gps.hdop10 = (uint16_t)scale(f, 1);
		if (nf >= 18 && field(line, 18, f, sizeof f)) sysid = (int)num(f, 0);
		for (int k = 3; k <= 14; k++) {
			if (!field(line, k, f, sizeof f)) continue;
			int prn = (int)num(f, 0);
			if (prn > 0 && prn < 256 && nupend < 24) upend[nupend++] = (uint16_t)(sys_of(line[2], prn, sysid) << 8 | prn);
		}
	} else if (!memcmp(type, "GSV", 3)) {
		int nf = nfields(line);
		int blocks = (nf - 3) / 4;			// (NMEA 4.10 adds a signal ID after the satellites)
		for (int k = 0; k < blocks && k < 4; k++) {
			char prn[6], el[6], az[6], snr[6];
			if (!field(line, 4 + k * 4, prn, sizeof prn)) continue;
			field(line, 5 + k * 4, el, sizeof el);
			field(line, 6 + k * 4, az, sizeof az);
			field(line, 7 + k * 4, snr, sizeof snr);
			int n = (int)num(prn, 0);
			if (n > 0 && n < 256) sat_seen(sys_of(line[2], n, 0), n, (int)num(el, 0), (int)num(az, 0), (int)num(snr, 0));
		}
		mark_used();
	}
}

static int month_days(int year, int month)
{
	static const uint8_t d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	return month == 2 && year % 4 == 0 ? 29 : d[(month + 11) % 12];	// (2000 to 2099)
}
static void clock_second(void)
{
	if (++gps.second < 60) return;
	gps.second = 0;
	if (++gps.minute < 60) return;
	gps.minute = 0;
	if (++gps.hour < 24) return;
	gps.hour = 0;
	if (!gps.have_time) return;
	if (++gps.day <= month_days(2000 + gps.year, gps.month)) return;
	gps.day = 1;
	if (++gps.month <= 12) return;
	gps.month = 1; gps.year++;
}
int gps_set_time(int src, int year, int month, int day, int hour, int minute, int second)
{
	if (hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59) return 0;
	if (src == GPS_TIME_APRS && gps.time_src != GPS_TIME_NONE && gps.time_src != GPS_TIME_APRS) return 0;
	if (year) {
		if (year < 2024 || year > 2079 || month < 1 || month > 12 || day < 1 || day > month_days(year, month)) return 0;
		gps.year = (uint8_t)(year - 2000); gps.month = (uint8_t)month; gps.day = (uint8_t)day; gps.have_time = 1;
	}
	gps.hour = (uint8_t)hour; gps.minute = (uint8_t)minute; gps.second = (uint8_t)second;
	gps.tod_ok = 1; gps.time_src = (uint8_t)src; gps.time_age_s = 0; clk_ms = 0; clk_age_ms = 0;
	return 1;
}
void gps_tick(uint32_t ms)
{
	if (gps.tod_ok) {		// the clock, by itself
		clk_ms += ms; while (clk_ms >= 1000) { clk_ms -= 1000; clock_second(); }
		clk_age_ms += ms; while (clk_age_ms >= 1000) { clk_age_ms -= 1000; gps.time_age_s++; }
	}
	if (rmc_ms < 60000) rmc_ms += ms;
	if (quiet_ms < 60000) quiet_ms += ms;
	if (gps.fix && rmc_ms > 5000) { gps.fix = 0; gps.alt_ok = 0; gps.speed_kmh10 = 0; }	// nothing for 5 s: no longer a fix
	if (quiet_ms > 10000 && (gps.nsat || gps.used || gps.mode)) {	// the module is silent (or off)
		gps.nsat = gps.in_view = gps.used = gps.mode = gps.quality = 0; gps.hdop10 = gps.pdop10 = 0; nusedl = nupend = 0;
	}
	if (!gps.fix && gps.had_fix) { age_ms += ms; while (age_ms >= 1000) { age_ms -= 1000; gps.age_s++; } }
}

int gps_good(void) { return gps.fix && gps.mode != 1 && (!gps.hdop10 || gps.hdop10 <= 50); }

void gps_byte(char c)
{
	if (c == '$') { len = 0; }
	if (c == '\r' || c == '\n') {
		if (len > 6 && line[0] == '$') { line[len] = 0; parse(); }
		len = 0;
		return;
	}
	if (len < (int)sizeof line - 1) line[len++] = c;
}
