// SPDX-License-Identifier: GPL-3.0-or-later
#include "language.h"
#include "format.h"
#include "chans.h"
#include "contacts.h"
#include "dmr.h"
#include "geo.h"
#include "gps.h"
#include "iddb.h"
#include "mini.h"
#include "preferences.h"
#include "radio.h"
#include "settings.h"

static const ct_default_t tgs[] = {
	{ 91, "Worldwide" }, { 93, "N. America" }, { 3100, "USA" }, { 92, "Europe" }, { 95, "Asia-Pacific" },
	{ 8, "Regional" }, { 9, "Local" }, { 2, "Cluster" }, { 310, "TAC 310" }, { 311, "TAC 311" },
	{ 3181, "New England" }, { 9990, "Parrot" }, { 9998, "Echo" }, { 31000, "USA bridge" },
};
#define NTGS ((int)(sizeof tgs / sizeof tgs[0]))

void ui_seed_contacts(void) { contacts_seed(tgs, NTGS); }

char *put_u(char *p, uint32_t v, int digits, char pad)
{
	char t[12];
	int n = 0;
	do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 11);
	while (n < digits) t[n++] = pad;
	while (n) *p++ = t[--n];
	*p = 0;
	return p;
}

char *put_s(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }

char *put_freq(char *p, uint32_t hz, int decimals)
{
	p = put_u(p, hz / 1000000, 1, ' ');
	*p++ = '.';
	uint32_t frac = hz % 1000000;
	for (int i = 6; i > decimals; i--) frac /= 10;
	return put_u(p, frac, decimals, '0');
}

char *put_fix(char *p, int32_t v, int decimals)
{
	if (v < 0) { *p++ = '-'; v = -v; }
	uint32_t d = 1;
	for (int i = 0; i < decimals; i++) d *= 10;
	p = put_u(p, (uint32_t)v / d, 1, ' ');
	if (decimals) { *p++ = '.'; p = put_u(p, (uint32_t)v % d, decimals, '0'); }
	return p;
}

char *put_tone(char *p, uint16_t t)
{
	if (!t) return put_s(p, ui_tr(TXT_VAL_OFF));
	if (t & 0x8000) { *p++ = 'D'; *p++ = (char)('0' + ((t >> 6) & 7)); *p++ = (char)('0' + ((t >> 3) & 7)); *p++ = (char)('0' + (t & 7)); *p++ = t & 0x4000 ? 'I' : 'N'; *p = 0; return p; }
	p = put_u(p, t / 10, 1, ' '); *p++ = '.'; return put_u(p, t % 10, 1, ' ');
}

const char *ui_zone_name(int zone)
{
    if (zone == ZONE_MEM) return ui_tr(TXT_ZONE_MEMORIES);
    if (zone == ZONE_RPT) return ui_tr(TXT_ZONE_REPEATERS);
    return zone_name(zone);
}

const char *mode_name(int m) { static const char *n[] = { "FM", "DMR", "P25", "NXDN", "NXDN96", "dPMR", "YSF", "M17", "D-STAR", "SSB", "AM" }; return n[m >= 0 && m < 11 ? m : 0]; }

const char *const unit_dist[3] = { " km", " nm", " mi" };
int ui_units(void)		// 0 metric, 1 nautical, 2 imperial
{
	return saved.x[134] >= 1 && saved.x[134] <= 3 ? saved.x[134] - 1 : ui_setting(SET_HOURS)->v ? 0 : 2;	// (saved.x[134]: the units, [135]: the position's format)	// not chosen: by the clock, as before
}
char *put_dist10(char *p, uint32_t km10)	// a distance from km x 10: "12.3 km" / "6.6 nm" / "7.6 mi"
{
	int u = ui_units();
	uint32_t v = u == 1 ? km10 * 540 / 1000 : u == 2 ? km10 * 621 / 1000 : km10;
	p = put_u(p, v / 10, 1, ' '); *p++ = '.'; p = put_u(p, v % 10, 1, '0');
	return put_s(p, unit_dist[u]);
}

uint32_t miles10(int32_t la, int32_t lo)	// APRS+: on the great circle (geo.h), as the rest of the APRS LoRa+ project
{
	return (uint32_t)((uint64_t)geo_metres_e5(gps.lat_e5, gps.lon_e5, la, lo) * 10 / 1609);
}


int call_is(const char *st, const char *src) { int n = 0; while (st[n] && st[n] == src[n]) n++; return !st[n] && (!src[n] || src[n] == ' '); }	// EA7JRS: a list call and a YSF one (padded)
int iddb_has(uint32_t id) { char c[8], n[16]; return iddb_count() && iddb_find(id, c, n); }
char *put_caller(char *p, uint32_t id, int with_where)
{
	char call[8], name[16];
	contact_t ctc;
	if (contacts_find(id, &ctc) >= 0 && ctc.name[0]) {	// one of your contacts: your name for them, and the callsign
		p = put_s(p, ctc.name);
		if (iddb_find(id, call, name)) { p = put_s(p, " "); p = put_s(p, call); }
	}
	else if (iddb_find(id, call, name)) { p = put_s(p, call); if (name[0]) { p = put_s(p, " "); p = put_s(p, name); } }
	else { p = put_u(p, id, 1, ' '); const char *cn = dmr_country(id); if (cn) { p = put_s(p, "  "); p = put_s(p, cn); } }
	const dmr_pos_t *ps = with_where ? dmr_pos_of(id) : 0;
	if (ps && gps.fix) {
		uint32_t m = miles10(ps->lat_e5, ps->lon_e5);
		p = put_s(p, "  "); p = put_u(p, m / 10, 1, ' ');
		if (m < 100) { *p++ = '.'; p = put_u(p, m % 10, 1, '0'); }
		p = put_s(p, "mi ");
		int64_t dy = ps->lat_e5 - gps.lat_e5, dx = (int64_t)(ps->lon_e5 - gps.lon_e5) * 67 / 100;
		int64_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
		ui_text_id_t d = ax * 1000 < ay * 414 ? (dy >= 0 ? TXT_DIR_N : TXT_DIR_S) : ay * 1000 < ax * 414 ? (dx >= 0 ? TXT_DIR_E : TXT_DIR_W) :
				dy >= 0 ? (dx >= 0 ? TXT_DIR_NE : TXT_DIR_NW) : (dx >= 0 ? TXT_DIR_SE : TXT_DIR_SW);
		p = put_s(p, ui_tr(d));
	}
	*p = 0;
	return p;
}
const char *dmr_country(uint32_t id)
{
	if (id < 1000000 || id > 9999999) return 0;
	int p = (int)(id / 10000);
	static const struct { uint16_t lo, hi; ui_text_id_t n; } c[] = {
		{310,319,TXT_COUNTRY_USA},{302,302,TXT_COUNTRY_CANADA},{334,334,TXT_COUNTRY_MEXICO},{234,235,TXT_COUNTRY_UK},{262,265,TXT_COUNTRY_GERMANY},{208,208,TXT_COUNTRY_FRANCE},
		{214,214,TXT_COUNTRY_SPAIN},{222,222,TXT_COUNTRY_ITALY},{204,204,TXT_COUNTRY_NETHERLANDS},{206,206,TXT_COUNTRY_BELGIUM},{228,228,TXT_COUNTRY_SWITZERLAND},
		{232,232,TXT_COUNTRY_AUSTRIA},{240,240,TXT_COUNTRY_SWEDEN},{242,242,TXT_COUNTRY_NORWAY},{238,238,TXT_COUNTRY_DENMARK},{244,244,TXT_COUNTRY_FINLAND},
		{260,260,TXT_COUNTRY_POLAND},{268,268,TXT_COUNTRY_PORTUGAL},{272,272,TXT_COUNTRY_IRELAND},{505,505,TXT_COUNTRY_AUSTRALIA},{530,530,TXT_COUNTRY_NEW_ZEALAND},
		{440,441,TXT_COUNTRY_JAPAN},{450,450,TXT_COUNTRY_KOREA},{460,460,TXT_COUNTRY_CHINA},{466,466,TXT_COUNTRY_TAIWAN},{454,454,TXT_COUNTRY_HONG_KONG},
		{724,724,TXT_COUNTRY_BRAZIL},{722,722,TXT_COUNTRY_ARGENTINA},{730,730,TXT_COUNTRY_CHILE},{732,732,TXT_COUNTRY_COLOMBIA},{655,655,TXT_COUNTRY_S_AFRICA},
		{250,250,TXT_COUNTRY_RUSSIA},{255,255,TXT_COUNTRY_UKRAINE},{226,226,TXT_COUNTRY_ROMANIA},{216,216,TXT_COUNTRY_HUNGARY},{230,230,TXT_COUNTRY_CZECHIA},
		{202,202,TXT_COUNTRY_GREECE},{286,286,TXT_COUNTRY_TURKEY},{425,425,TXT_COUNTRY_ISRAEL},{404,406,TXT_COUNTRY_INDIA},{525,525,TXT_COUNTRY_SINGAPORE},
		{502,502,TXT_COUNTRY_MALAYSIA},{515,515,TXT_COUNTRY_PHILIPPINES},{520,520,TXT_COUNTRY_THAILAND},{510,510,TXT_COUNTRY_INDONESIA} };
	for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) if (p >= c[i].lo && p <= c[i].hi) return ui_tr(c[i].n);
	return 0;
}
const char *tg_name(uint32_t id)		// 1.3: your own name for it first (chans.h), then the built-in ones
{
	const char *own = chans_tg_name(TGN_DMR, id);
	if (own) return own;
	static contact_t ctn;
	if (contacts_find(id, &ctn) >= 0 && ctn.name[0]) return ctn.name;	// one of your contacts
	for (int i = 0; i < NTGS; i++) if (tgs[i].id == id) return tgs[i].name;
	return 0;
}
char *put_tg(char *p, int kind, uint32_t tg)	// "1234  Name" (the name if it has one)
{
	p = put_u(p, tg, 1, ' ');
	const char *nm = kind == TGN_DMR ? tg_name(tg) : chans_tg_name(kind, tg);
	if (nm) { p = put_s(p, "  "); p = put_s(p, nm); }
	return p;
}

char *put_speed(char *p, uint32_t kmh10)	// "12 km/h" / "6.5 kn" / "7 mph"
{
	int u = ui_units();
	if (u == 1) { uint32_t k = (kmh10 * 540 + 500) / 1000; p = put_u(p, k / 10, 1, ' '); *p++ = '.'; p = put_u(p, k % 10, 1, '0'); return put_s(p, " kn"); }
	p = put_u(p, (u == 2 ? kmh10 * 621 / 1000 + 5 : kmh10 + 5) / 10, 1, ' ');
	return put_s(p, u == 2 ? " mph" : " km/h");
}
char *put_coord(char *p, int32_t e5, int lon)	// "36.53000 N" or "36 31.800 N" (006 17.000 W)
{
	uint32_t a = (uint32_t)(e5 < 0 ? -e5 : e5);
	if (saved.x[135] == 1) {
		uint32_t m = a % 100000 * 60;			// minutes x 100000
		p = put_u(p, a / 100000, lon ? 3 : 2, '0'); *p++ = ' ';
		p = put_u(p, m / 100000, 2, '0'); *p++ = '.'; p = put_u(p, (m % 100000 + 50) / 100 > 999 ? 999 : (m % 100000 + 50) / 100, 3, '0');
	} else p = put_fix(p, (int32_t)a, 5);
	return put_s(p, lon ? (e5 < 0 ? " W" : " E") : (e5 < 0 ? " S" : " N"));
}
int wp_bearing(int32_t la, int32_t lo)		// degrees from north, 0-359 (great circle, geo.h)
{
	return geo_bearing_e5(gps.lat_e5, gps.lon_e5, la, lo);
}

const char *const taps[10] = { " 0", ".,?!-/1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };

uint32_t ui_parse_mhz(const char *b)	// "14652" -> 146.520 MHz; "*" is the decimal point; 3 digits of MHz otherwise
{
	uint32_t mhz = 0, frac = 0; int fd = 0, dot = -1, nd = 0;
	for (int i = 0; b[i]; i++) if (b[i] == '.') dot = i;
	for (int i = 0; b[i]; i++) {
		if (b[i] == '.') continue;
		int d = b[i] - '0';
		int in_mhz = dot >= 0 ? i < dot : nd < 3;
		if (in_mhz) mhz = mhz * 10 + (uint32_t)d; else if (fd < 6) { frac = frac * 10 + (uint32_t)d; fd++; }
		nd++;
	}
	while (fd < 6) { frac *= 10; fd++; }
	return mhz * 1000000u + frac;
}

char *put_hex3(char *p, int v) { static const char hx[] = "0123456789ABCDEF"; *p++ = hx[(v >> 8) & 15]; *p++ = hx[(v >> 4) & 15]; *p++ = hx[v & 15]; *p = 0; return p; }

char *put_who(char *p, uint32_t id)	// a contact's name, else the callsign from the ID database, else the ID
{
	contact_t c; char call[8], name[16];
	if (contacts_find(id, &c) >= 0 && c.name[0]) return put_s(p, c.name);
	if (iddb_count() && iddb_find(id, call, name)) return put_s(p, call);
	return put_u(p, id, 1, ' ');
}
