// SPDX-License-Identifier: GPL-3.0-or-later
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
	if (!t) return put_s(p, "Off");
	if (t & 0x8000) { *p++ = 'D'; *p++ = (char)('0' + ((t >> 6) & 7)); *p++ = (char)('0' + ((t >> 3) & 7)); *p++ = (char)('0' + (t & 7)); *p++ = t & 0x4000 ? 'I' : 'N'; *p = 0; return p; }
	p = put_u(p, t / 10, 1, ' '); *p++ = '.'; return put_u(p, t % 10, 1, ' ');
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
// A talker alias is mostly the callsign, then the name ("N0CALL Joe", "PD2EMC - Einstein", "DL1ABC/P,Hans"). Its first
// word is taken as a callsign when it looks like one: 3 to 7 letters and digits, a digit among the first four and a
// letter after it (N0CALL, 2E0ABC, 3DA0XX; not MOBILE2, BOB123, TG91), with a /P or a PA/ prefix allowed round it.
// The callsign goes to call (upper case), *name to the rest without the separators. 0: not a callsign (free text).
static int call_core(const char *s, int n)
{
	if (n < 3 || n > 7) return 0;
	int dig = -1, after = 0;
	for (int i = 0; i < n; i++) {
		char c = s[i]; int d = c >= '0' && c <= '9', l = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
		if (!d && !l) return 0;
		if (d && dig < 0) dig = i;
		if (l && dig >= 0) after = 1;
	}
	return dig >= 0 && dig <= 3 && after;
}
int alias_call(const char *alias, char *call, int size, const char **name)
{
	const char *s = alias; while (*s == ' ') s++;
	int n = 0; while (s[n] && s[n] != ' ' && s[n] != ',' && s[n] != ';' && s[n] != ':' && s[n] != '-') n++;
	if (n >= size) return 0;
	int at = 0, core = 0;			// the longest part between slashes is the callsign itself, the others 1-4 letters / digits
	for (int i = 0, j = 0; i <= n; i++) if (i == n || s[i] == '/') { if (i - j > core) { core = i - j; at = j; } j = i + 1; }
	if (!call_core(s + at, core)) return 0;
	for (int i = 0, j = 0; i <= n; i++) if (i == n || s[i] == '/') {
		if (j != at) { if (i - j < 1 || i - j > 4) return 0; for (int k = j; k < i; k++) if (!((s[k] >= '0' && s[k] <= '9') || (s[k] >= 'A' && s[k] <= 'Z') || (s[k] >= 'a' && s[k] <= 'z'))) return 0; }
		j = i + 1;
	}
	for (int i = 0; i < n; i++) call[i] = s[i] >= 'a' && s[i] <= 'z' ? (char)(s[i] - 32) : s[i];
	call[n] = 0;
	const char *r = s + n;
	if (r[0] == '-' && r[1] >= '0' && r[1] <= '9' && (!r[2] || r[2] == ' ' || (r[2] >= '0' && r[2] <= '9' && (!r[3] || r[3] == ' ')))) r += r[2] && r[2] != ' ' ? 3 : 2;	// an APRS-style SSID (-9): not the name
	while (*r == ' ' || *r == ',' || *r == ';' || *r == ':' || *r == '-' || *r == '|') r++;
	if (name) *name = r;
	return 1;
}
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
		const char *d = ax * 1000 < ay * 414 ? (dy >= 0 ? "N" : "S") : ay * 1000 < ax * 414 ? (dx >= 0 ? "E" : "W") :
				dy >= 0 ? (dx >= 0 ? "NE" : "NW") : (dx >= 0 ? "SE" : "SW");
		p = put_s(p, d);
	}
	*p = 0;
	return p;
}
// The country of a 7-digit DMR ID, from its first three digits: the ITU-T E.212 mobile country code, as RadioID
// gives them out (with BrandMeister's extra codes for big countries: Germany 262-265, USA 310-319). Every country,
// with its ISO 3166 code (for flags later); the names short enough for the card. Sorted by code.
typedef struct { uint16_t lo, hi; char cc[3]; const char *n; } dmr_cty_t;
static const dmr_cty_t *dmr_cty(uint32_t id)
{
	if (id < 1000000 || id > 9999999) return 0;
	int p = (int)(id / 10000);
	static const dmr_cty_t c[] = {
		{102,102,"CA","Canada"},{110,115,"US","USA"},
		{202,202,"GR","Greece"},{204,204,"NL","Netherlands"},{206,206,"BE","Belgium"},{208,208,"FR","France"},
		{212,212,"MC","Monaco"},{213,213,"AD","Andorra"},{214,215,"ES","Spain"},{216,216,"HU","Hungary"},
		{218,218,"BA","Bosnia & Herz."},{219,219,"HR","Croatia"},{220,220,"RS","Serbia"},{221,221,"XK","Kosovo"},
		{222,224,"IT","Italy"},{225,225,"VA","Vatican"},{226,226,"RO","Romania"},{228,228,"CH","Switzerland"},
		{230,230,"CZ","Czechia"},{231,231,"SK","Slovakia"},{232,232,"AT","Austria"},{234,237,"GB","UK"},
		{238,238,"DK","Denmark"},{240,241,"SE","Sweden"},{242,242,"NO","Norway"},{244,244,"FI","Finland"},
		{246,246,"LT","Lithuania"},{247,247,"LV","Latvia"},{248,248,"EE","Estonia"},{250,250,"RU","Russia"},
		{255,255,"UA","Ukraine"},{257,257,"BY","Belarus"},{259,259,"MD","Moldova"},{260,260,"PL","Poland"},
		{262,265,"DE","Germany"},{266,266,"GI","Gibraltar"},{268,268,"PT","Portugal"},{270,270,"LU","Luxembourg"},
		{272,272,"IE","Ireland"},{274,274,"IS","Iceland"},{276,276,"AL","Albania"},{278,278,"MT","Malta"},
		{280,280,"CY","Cyprus"},{282,282,"GE","Georgia"},{283,283,"AM","Armenia"},{284,284,"BG","Bulgaria"},
		{286,286,"TR","Turkey"},{288,288,"FO","Faroe Islands"},{290,290,"GL","Greenland"},{292,292,"SM","San Marino"},
		{293,293,"SI","Slovenia"},{294,294,"MK","N. Macedonia"},{295,295,"LI","Liechtenstein"},{297,297,"ME","Montenegro"},
		{302,302,"CA","Canada"},{308,308,"PM","St Pierre"},{310,329,"US","USA"},{330,330,"PR","Puerto Rico"},
		{332,332,"VI","US Virgin Is."},{334,334,"MX","Mexico"},{338,338,"JM","Jamaica"},{340,340,"GP","Fr. Antilles"},
		{342,342,"BB","Barbados"},{344,344,"AG","Antigua"},{346,346,"KY","Cayman Islands"},{348,348,"VG","Br. Virgin Is."},
		{350,350,"BM","Bermuda"},{352,352,"GD","Grenada"},{354,354,"MS","Montserrat"},{356,356,"KN","St Kitts"},
		{358,358,"LC","Saint Lucia"},{360,360,"VC","Saint Vincent"},{362,362,"CW","Curacao"},{363,363,"AW","Aruba"},
		{364,364,"BS","Bahamas"},{365,365,"AI","Anguilla"},{366,366,"DM","Dominica"},{368,368,"CU","Cuba"},
		{370,370,"DO","Dominican Rep."},{372,372,"HT","Haiti"},{374,374,"TT","Trinidad"},{376,376,"VI","US Virgin Is."},
		{400,400,"AZ","Azerbaijan"},{401,401,"KZ","Kazakhstan"},{402,402,"BT","Bhutan"},{404,406,"IN","India"},
		{410,410,"PK","Pakistan"},{412,412,"AF","Afghanistan"},{413,413,"LK","Sri Lanka"},{414,414,"MM","Myanmar"},
		{415,415,"LB","Lebanon"},{416,416,"JO","Jordan"},{417,417,"SY","Syria"},{418,418,"IQ","Iraq"},
		{419,419,"KW","Kuwait"},{420,420,"SA","Saudi Arabia"},{421,421,"YE","Yemen"},{422,422,"OM","Oman"},
		{424,424,"AE","UAE"},{425,425,"IL","Israel"},{426,426,"BH","Bahrain"},{427,427,"QA","Qatar"},
		{428,428,"MN","Mongolia"},{429,429,"NP","Nepal"},{430,431,"AE","UAE"},{432,432,"IR","Iran"},{434,434,"UZ","Uzbekistan"},
		{436,436,"TJ","Tajikistan"},{437,437,"KG","Kyrgyzstan"},{438,438,"TM","Turkmenistan"},{440,441,"JP","Japan"},
		{450,450,"KR","Korea"},{452,452,"VN","Vietnam"},{454,454,"HK","Hong Kong"},{455,455,"MO","Macao"},
		{456,456,"KH","Cambodia"},{457,457,"LA","Laos"},{460,461,"CN","China"},{466,466,"TW","Taiwan"},
		{470,470,"BD","Bangladesh"},{472,472,"MV","Maldives"},{502,502,"MY","Malaysia"},{505,505,"AU","Australia"},
		{510,510,"ID","Indonesia"},{514,514,"TL","Timor-Leste"},{515,515,"PH","Philippines"},{520,520,"TH","Thailand"},
		{525,525,"SG","Singapore"},{528,528,"BN","Brunei"},{530,530,"NZ","New Zealand"},{535,535,"GU","Guam"},{537,537,"PG","Papua NG"},
		{539,539,"TO","Tonga"},{540,540,"SB","Solomon Is."},{541,541,"VU","Vanuatu"},{542,542,"FJ","Fiji"},
		{544,544,"AS","American Samoa"},{545,545,"KI","Kiribati"},{546,546,"NC","New Caledonia"},{547,547,"PF","Fr. Polynesia"},{548,548,"CK","Cook Islands"},
		{549,549,"WS","Samoa"},{550,550,"FM","Micronesia"},{552,552,"PW","Palau"},{602,602,"EG","Egypt"},{603,603,"DZ","Algeria"},{604,604,"MA","Morocco"},
		{605,605,"TN","Tunisia"},{606,606,"LY","Libya"},{607,607,"GM","Gambia"},{608,608,"SN","Senegal"},
		{609,609,"MR","Mauritania"},{610,610,"ML","Mali"},{611,611,"GN","Guinea"},{612,612,"CI","Ivory Coast"},
		{613,613,"BF","Burkina Faso"},{614,614,"NE","Niger"},{615,615,"TG","Togo"},{616,616,"BJ","Benin"},
		{617,617,"MU","Mauritius"},{618,618,"LR","Liberia"},{619,619,"SL","Sierra Leone"},{620,620,"GH","Ghana"},
		{621,621,"NG","Nigeria"},{622,622,"TD","Chad"},{623,623,"CF","Central Africa"},{624,624,"CM","Cameroon"},{625,625,"CV","Cape Verde"},{627,627,"GQ","Eq. Guinea"},
		{630,630,"CD","DR Congo"},{633,633,"SC","Seychelles"},{634,634,"SD","Sudan"},{636,636,"ET","Ethiopia"},{638,638,"DJ","Djibouti"},{639,639,"KE","Kenya"},
		{640,640,"TZ","Tanzania"},{641,641,"UG","Uganda"},{643,643,"MZ","Mozambique"},{645,645,"ZM","Zambia"},
		{646,646,"MG","Madagascar"},{647,647,"RE","Reunion"},{648,648,"ZW","Zimbabwe"},{649,649,"NA","Namibia"},
		{650,650,"MW","Malawi"},{651,651,"LS","Lesotho"},{652,652,"BW","Botswana"},{653,653,"SZ","Eswatini"},
		{655,655,"ZA","S. Africa"},{658,658,"SH","Ascension"},{702,702,"BZ","Belize"},{704,704,"GT","Guatemala"},{706,706,"SV","El Salvador"},
		{708,708,"HN","Honduras"},{710,710,"NI","Nicaragua"},{712,712,"CR","Costa Rica"},{714,714,"PA","Panama"},
		{716,716,"PE","Peru"},{722,722,"AR","Argentina"},{724,724,"BR","Brazil"},{730,730,"CL","Chile"},
		{732,732,"CO","Colombia"},{734,734,"VE","Venezuela"},{736,736,"BO","Bolivia"},{738,738,"GY","Guyana"},
		{740,740,"EC","Ecuador"},{744,744,"PY","Paraguay"},{746,746,"SR","Suriname"},{748,748,"UY","Uruguay"},
		{750,750,"FK","Falklands"} };
	for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) if (p >= c[i].lo && p <= c[i].hi) return &c[i];
	return 0;
}
const char *dmr_country(uint32_t id) { const dmr_cty_t *c = dmr_cty(id); return c ? c->n : 0; }
const char *dmr_country_code(uint32_t id) { const dmr_cty_t *c = dmr_cty(id); return c ? c->cc : 0; }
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
