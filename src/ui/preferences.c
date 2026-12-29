// SPDX-License-Identifier: GPL-3.0-or-later
#include "preferences.h"
#include "aprs.h"
#include "bandplan.h"
#include "board.h"
#include "boot.h"
#include "cal.h"
#include "dmr.h"
#include "fmpre.h"
#include "format.h"
#include "geo.h"
#include "gps.h"
#include "icons.h"
#include "mini.h"
#include "pocsag.h"
#include "port.h"
#include "radio.h"
#include "region.h"
#include "rf.h"
#include "sats.h"
#include "settings.h"
#include "track.h"
#include "ui.h"
#include "language.h"
#include "voice.h"

// APRS+ themes (Copyright (C) 2026 Manuel - EA7JRS): auto, light,
// dark and night (tactical) in amber, red, green or night blue. Auto is the light one while the sun is up where we are
// (over -0.833 degrees, with the GPS position or the last one and the GPS time) and the dark one after sunset; with no
// position or time, light from 8 to 20 h local
int sun_up(void)
{
	int32_t la = gps.fix || gps.had_fix ? gps.lat_e5 : saved.last_lat, lo = gps.fix || gps.had_fix ? gps.lon_e5 : saved.last_lon;
	if (la == 0x7FFFFFFF || gps.year == 0 || gps.month == 0) return rv.hour >= 8 && rv.hour < 20;
	double jd = jd_of(2000 + gps.year, gps.month, gps.day, gps.hour, gps.minute, gps.second);
	return geo_sun_alt(jd, la / 1e5, lo / 1e5) > -0.833;
}
static int aprs_theme(int v) { return v == 10 ? (sun_up() ? 9 : 10) : v - 2; }	// gfx_theme 9 light, 10 dark, 11-14 night

#define V_RAW(text) { .literal = text, .text_id = 0 }
#define V_TEXT(key) { .literal = 0, .text_id = TXT_##key }

static const ui_value_t v_port[PORT_N] = { V_TEXT(VAL_PC_LINK), V_TEXT(VAL_HOTSPOT), V_RAW("KISS TNC"), V_RAW("CAT"), V_TEXT(VAL_NMEA_OUT), V_TEXT(VAL_NETWORK) };
static const ui_value_t v_sq[] = { V_RAW("0"), V_RAW("1"), V_RAW("2"), V_RAW("3"), V_RAW("4"), V_RAW("5"), V_RAW("6"), V_RAW("7"), V_RAW("8"), V_RAW("9") };
static const ui_value_t v_step[] = { V_RAW("2.5k"), V_RAW("5k"), V_RAW("6.25k"), V_RAW("12.5k"), V_RAW("25k") };
const uint32_t step_hz[] = { 2500, 5000, 6250, 12500, 25000 };
static const ui_value_t v_bw[] = { V_TEXT(VAL_NARROW), V_TEXT(VAL_WIDE) };
const uint16_t ctcss[] = { 0, 670, 693, 719, 744, 770, 797, 825, 854, 885, 915, 948, 974, 1000, 1035, 1072, 1109,
	1148, 1188, 1230, 1273, 1318, 1365, 1413, 1462, 1500, 1567, 1598, 1622, 1655, 1679, 1713, 1738, 1773, 1799, 1835,
	1862, 1899, 1928, 1966, 1995, 2035, 2065, 2107, 2181, 2257, 2291, 2336, 2418, 2503, 2541 };
static const ui_value_t v_ctcss[] = { V_TEXT(VAL_OFF), V_RAW("67.0"), V_RAW("69.3"), V_RAW("71.9"), V_RAW("74.4"), V_RAW("77.0"), V_RAW("79.7"), V_RAW("82.5"), V_RAW("85.4"), V_RAW("88.5"),
	V_RAW("91.5"), V_RAW("94.8"), V_RAW("97.4"), V_RAW("100.0"), V_RAW("103.5"), V_RAW("107.2"), V_RAW("110.9"), V_RAW("114.8"), V_RAW("118.8"), V_RAW("123.0"), V_RAW("127.3"), V_RAW("131.8"), V_RAW("136.5"),
	V_RAW("141.3"), V_RAW("146.2"), V_RAW("150.0"), V_RAW("156.7"), V_RAW("159.8"), V_RAW("162.2"), V_RAW("165.5"), V_RAW("167.9"), V_RAW("171.3"), V_RAW("173.8"), V_RAW("177.3"), V_RAW("179.9"),
	V_RAW("183.5"), V_RAW("186.2"), V_RAW("189.9"), V_RAW("192.8"), V_RAW("196.6"), V_RAW("199.5"), V_RAW("203.5"), V_RAW("206.5"), V_RAW("210.7"), V_RAW("218.1"), V_RAW("225.7"), V_RAW("229.1"),
	V_RAW("233.6"), V_RAW("241.8"), V_RAW("250.3"), V_RAW("254.1") };
static const ui_value_t v_pow[] = { V_TEXT(VAL_LOW), V_TEXT(VAL_MID), V_TEXT(VAL_HIGH) };
static const ui_value_t v_light[] = { V_RAW("10 s"), V_RAW("30 s"), V_RAW("1 min"), V_RAW("5 min"), V_TEXT(VAL_ALWAYS) };
static const ui_value_t v_beeplvl[] = { V_TEXT(VAL_MID), V_TEXT(VAL_LOW), V_TEXT(VAL_HIGH) };	// the beeps' level (GitHub bug 33; High: as before)
static const ui_value_t v_onoff[] = { V_TEXT(VAL_OFF), V_TEXT(VAL_ON) };
static const ui_value_t v_roger[] = { V_TEXT(VAL_OFF), V_TEXT(VAL_ON), V_TEXT(VAL_LONG), V_TEXT(VAL_ROGER_LOW), V_TEXT(VAL_MELODY) };	// 1.5 (Discord): longer, lower and three-note roger beeps
static const ui_value_t v_onrev[] = { V_TEXT(VAL_ON), V_TEXT(VAL_OFF) };
static const ui_value_t v_theme[] = { V_RAW("WaveX"), V_TEXT(VAL_NIGHT_RED), V_TEXT(VAL_BLACK_ORANGE), V_TEXT(VAL_THEME_LIGHT), V_TEXT(VAL_DEEP_SEA), V_TEXT(VAL_GRAPHITE), V_TEXT(VAL_CONTRAST), V_TEXT(VAL_PINK), V_TEXT(VAL_AUTO), V_TEXT(VAL_GREEN), V_TEXT(VAL_APRS_AUTO), V_TEXT(VAL_APRS_LIGHT), V_TEXT(VAL_APRS_DARK), V_TEXT(VAL_APRS_AMBER), V_TEXT(VAL_APRS_RED), V_TEXT(VAL_APRS_GREEN), V_TEXT(VAL_APRS_BLUE), V_TEXT(VAL_OUTDOOR) };	// 1.2: Green (Discord); APRS+: auto by the sun, light, dark, night in four colours
static const ui_value_t v_region[] = { V_TEXT(VAL_AUTO), V_RAW("IARU R1"), V_RAW("IARU R2"), V_RAW("IARU R3") };	// the band plan for what sends by itself (region.c)
static const ui_value_t v_apath[] = { V_RAW("WIDE1,2"), V_RAW("WIDE2-1"), V_RAW("WIDE2-2"), V_RAW("WIDE1-1"), V_TEXT(VAL_NONE) };	// 1.2: the APRS path (GitHub #15)
static const ui_value_t v_pgalert[] = { V_TEXT(VAL_LIGHT_SOUND), V_TEXT(VAL_LIGHT), V_TEXT(VAL_OFF) };	// 1.2: a new page (0 = the default, also for radios that saved before)
static const ui_value_t v_pgmode[] = { V_RAW("POCSAG + FLEX"), V_TEXT(VAL_POCSAG_ONLY), V_TEXT(VAL_FLEX_ONLY) };	// 1.3: which pager decoders run (0 = both, also for radios that saved before)
static const ui_value_t v_led[] = { V_TEXT(VAL_OFF), V_RAW("RX/TX"), V_TEXT(VAL_RXTX_BLINK), V_TEXT(VAL_ALL) };	// 1.7: "RX/TX" as in the next one	// (All: led.h, Copyright (C) 2026 Manuel - EA7JRS)	// 1.2: the top LED (GitHub #24)
static const ui_value_t v_alock[] = { V_TEXT(VAL_OFF), V_RAW("1 min"), V_RAW("2 min"), V_RAW("5 min"), V_RAW("10 min") };
static const ui_value_t v_pin[] = { V_TEXT(VAL_OFF), V_TEXT(VAL_ON) };
static const ui_value_t v_dlevel[] = { V_TEXT(VAL_OFF), V_TEXT(VAL_AUTO) };
static const ui_value_t v_scanres[] = { V_TEXT(VAL_CARRIER), V_RAW("5 s"), V_TEXT(VAL_STOP) };
static const ui_value_t v_btrim[] = { V_RAW("0"), V_RAW("+0.1 V"), V_RAW("+0.2 V"), V_RAW("+0.3 V"), V_RAW("-0.3 V"), V_RAW("-0.2 V"), V_RAW("-0.1 V") };
static const ui_value_t v_sk2[] = { V_TEXT(VAL_FM_RADIO), V_TEXT(VAL_FLASHLIGHT), V_TEXT(VAL_MONITOR), V_TEXT(VAL_SCAN), V_TEXT(VAL_CALL_APP), V_TEXT(VAL_S_METER), V_TEXT(VAL_ROAM_NOW) };
static const ui_value_t v_trim[] = { V_RAW("0"), V_RAW("+1 ppm"), V_RAW("+2 ppm"), V_RAW("+3 ppm"), V_RAW("+4 ppm"), V_RAW("+5 ppm"), V_RAW("-5 ppm"), V_RAW("-4 ppm"), V_RAW("-3 ppm"), V_RAW("-2 ppm"), V_RAW("-1 ppm") };
static const ui_value_t v_bright[] = { V_RAW("100%"), V_RAW("75%"), V_RAW("50%"), V_RAW("25%") };
static const ui_value_t v_dimmode[] = { V_TEXT(VAL_DIM), V_TEXT(VAL_DIM_SIGNAL), V_TEXT(VAL_DARK) };
static const ui_value_t v_callch[] = { V_RAW("441.000"), V_RAW("446.075"), V_RAW("446.500"), V_RAW("433.450") };
static const ui_value_t v_scanall[] = { V_TEXT(VAL_THIS_ZONE), V_TEXT(VAL_MY_ZONES), V_TEXT(VAL_ALL_ZONES) };	// 1.3: three (1 was "All zones": your zones)
static const ui_value_t v_sleep[] = { V_TEXT(VAL_OFF), V_RAW("15 min"), V_RAW("30 min"), V_RAW("1 h"), V_RAW("2 h") };	// 1.7: hours as Auto off writes them
static const ui_value_t v_track[] = { V_TEXT(VAL_OFF), V_TEXT(VAL_EVERY_10S), V_TEXT(VAL_EVERY_30S), V_TEXT(VAL_EVERY_1MIN), V_TEXT(VAL_EVERY_5MIN) };
static const ui_value_t v_satalarm[] = { V_TEXT(VAL_OFF), V_TEXT(VAL_BEFORE_5MIN), V_TEXT(VAL_BEFORE_10MIN) };
static const ui_value_t v_keyact[] = { V_TEXT(VAL_DEFAULT), V_TEXT(VAL_FM_RADIO), V_TEXT(VAL_FLASHLIGHT), V_TEXT(VAL_MONITOR), V_TEXT(VAL_SCAN), V_TEXT(VAL_CALL_APP), V_TEXT(VAL_S_METER), V_TEXT(VAL_VFO_CHANNEL), V_TEXT(VAL_NEXT_ZONE),
	V_TEXT(PREF_POWER), V_TEXT(VAL_KEY_LOCK), V_TEXT(VAL_DUAL_WATCH), V_TEXT(VAL_TEXT_APP), V_RAW("GPS"), V_TEXT(VAL_WEATHER), V_TEXT(VAL_FIND_CHANNEL), V_TEXT(SETTINGS_QUICK) };	// (16: PR #153)
// (thiccnugget, PR #204) SK1 hold and SK2 hold only: the same list, plus PTT B (kept last so Quick settings stays 16)
static const ui_value_t v_holdb[] = { V_TEXT(VAL_DEFAULT), V_TEXT(VAL_FM_RADIO), V_TEXT(VAL_FLASHLIGHT), V_TEXT(VAL_MONITOR), V_TEXT(VAL_SCAN), V_TEXT(VAL_CALL_APP), V_TEXT(VAL_S_METER), V_TEXT(VAL_VFO_CHANNEL), V_TEXT(VAL_NEXT_ZONE),
	V_TEXT(PREF_POWER), V_TEXT(VAL_KEY_LOCK), V_TEXT(VAL_DUAL_WATCH), V_TEXT(VAL_TEXT_APP), V_RAW("GPS"), V_TEXT(VAL_WEATHER), V_TEXT(VAL_FIND_CHANNEL), V_TEXT(SETTINGS_QUICK), V_RAW("PTT B") };
_Static_assert(sizeof v_keyact / sizeof v_keyact[0] == 17 && sizeof v_holdb / sizeof v_holdb[0] - 1 == ACT_PTTB, "PTT B is the extra SK hold");
const uint32_t callch_hz[] = { 441000000, 446075000, 446500000, 433450000 };
static const ui_value_t v_apo[] = { V_TEXT(VAL_OFF), V_RAW("30 min"), V_RAW("1 h"), V_RAW("2 h"), V_RAW("4 h") };
// Time zones by name, with daylight saving worked out from the date (US and European rules)
// 1.1.3: zones for the rest of the world (GitHub/Discord: no New Zealand), the first 11 as before (saved by number);
// offsets in minutes (India +5:30, Adelaide +9:30, Newfoundland -3:30); daylight saving 3 Australia, 4 New Zealand
static const ui_value_t v_tz[] = { V_TEXT(VAL_HAWAII), V_TEXT(VAL_ALASKA), V_TEXT(VAL_PACIFIC), V_TEXT(VAL_MOUNTAIN), V_TEXT(VAL_ARIZONA), V_TEXT(VAL_CENTRAL), V_TEXT(VAL_EASTERN), V_TEXT(VAL_ATLANTIC), V_RAW("UTC"), V_TEXT(VAL_LONDON), V_TEXT(VAL_PARIS),
	V_TEXT(VAL_ATHENS), V_TEXT(VAL_MOSCOW), V_TEXT(VAL_DUBAI), V_TEXT(VAL_INDIA), V_TEXT(VAL_BANGKOK), V_TEXT(VAL_CHINA), V_TEXT(VAL_PERTH), V_TEXT(VAL_TOKYO), V_TEXT(VAL_ADELAIDE), V_TEXT(VAL_SYDNEY), V_TEXT(VAL_BRISBANE), V_TEXT(VAL_AUCKLAND),
	V_TEXT(VAL_NEWFOUNDLAND), V_TEXT(VAL_BRAZIL), V_TEXT(VAL_AZORES), V_TEXT(VAL_JOHANNESBURG), V_TEXT(VAL_UTC_OFFSET) };	// 1.3: the last one: any offset, typed (GitHub #29)

const int16_t tz_min[] = { -600, -540, -480, -420, -420, -360, -300, -240, 0, 0, 60,
	120, 180, 240, 330, 420, 480, 480, 540, 570, 600, 600, 720, -210, -180, -60, 120, 0 };
const uint8_t tz_dst[] = { 0, 1, 1, 1, 0, 1, 1, 1, 0, 2, 2, 2, 0, 0, 0, 0, 0, 0, 0, 3, 3, 0, 4, 1, 0, 2, 0, 0 };	// 0 none, 1 US, 2 EU, 3 AU, 4 NZ
_Static_assert(sizeof v_tz / sizeof v_tz[0] == NTZ && sizeof tz_min / sizeof tz_min[0] == NTZ && sizeof tz_dst == NTZ, "a time zone without its offset");
int tz_custom(void) { int16_t m; memcpy(&m, &saved.x[137], 2); return m >= -840 && m <= 840 ? m : 0; }	// the typed offset, minutes (x[137..138])
int tz_off(int z) { return z == TZ_CUSTOM ? tz_custom() : tz_min[z]; }		// a zone's standard offset from UTC, minutes
char *put_utc_off(char *p, int m)		// "UTC+5:45", "UTC-3", "UTC"
{
	p = put_s(p, "UTC"); if (!m) return p;
	*p++ = m < 0 ? '-' : '+'; if (m < 0) m = -m;
	p = put_u(p, (uint32_t)m / 60, 1, ' ');
	if (m % 60) { *p++ = ':'; p = put_u(p, (uint32_t)m % 60, 2, '0'); }
	*p = 0; return p;
}
static const ui_value_t v_aprsf[] = { V_RAW("144.390"), V_RAW("144.800"), V_RAW("145.175"), V_RAW("144.575"), V_RAW("144.640"), V_RAW("144.930"), V_RAW("145.570"), V_RAW("145.525"), V_RAW("145.825"), V_RAW("144.660"), V_RAW("144.620"), V_TEXT(VAL_CUSTOM) };	// 1.1.3: N. America, Europe, Australia, NZ, Japan, Argentina, Brazil, Thailand; the satellites (ISS), with the path ARISS,WIDE2-1; Japan at 1200 baud; South Korea
static const uint32_t aprs_hz_of[] = { 144390000, 144800000, 145175000, 144575000, 144640000, 144930000, 145570000, 145525000, 145825000, 144660000, 144620000 };
// 1.5.1 (GitHub #111): Custom, a frequency typed from 144.000 to 148.000 MHz (Settings > APRS, #). Kept in x[102..103]:
// kHz above 144.000 plus one (1..4001), 0 none typed. (x[102..103] were never used: the PC tools leave x[64..103] alone)
uint32_t aprs_custom_khz(void) { uint32_t v = (uint32_t)saved.x[102] | (uint32_t)saved.x[103] << 8; return v >= 1 && v <= 4001 ? 144000 + v - 1 : 0; }
void aprs_custom_set(uint32_t khz) { uint32_t v = khz >= 144000 && khz <= 148000 ? khz - 144000 + 1 : 0; saved.x[102] = (uint8_t)v; saved.x[103] = (uint8_t)(v >> 8); }
static uint8_t aprsf_last;			// the last list value chosen, for a Custom left without a frequency
static const ui_value_t v_cbreg[] = { V_RAW("US AM"), V_RAW("CEPT FM"), V_RAW("PL AM"), V_RAW("PL FM"), V_RAW("UK FM") };	// 1.1.3: CB receive (US/CEPT in AM, CEPT in FM, Poland, UK 27/81)
static const ui_value_t v_kissf[] = { V_RAW("APRS"), V_TEXT(SETTINGS_CHANNEL) };	// EA7JRS (PR #107): where KISS works (Winlink: the channel tuned)
static const ui_value_t v_showhide[] = { V_TEXT(VAL_ON), V_TEXT(VAL_OFF) };	// (shown / hidden)
static const ui_value_t v_hours[] = { V_RAW("12 h"), V_RAW("24 h") };
// DCS: the 104 standard codes (octal), normal then inverted: "023N" ... "754I"
const uint16_t dcs_codes[104] = { 023, 025, 026, 031, 032, 036, 043, 047, 051, 053, 054, 065, 071, 072, 073, 074,
	0114, 0115, 0116, 0122, 0125, 0131, 0132, 0134, 0143, 0145, 0152, 0155, 0156, 0162, 0165, 0172, 0174, 0205, 0212,
	0223, 0225, 0226, 0243, 0244, 0245, 0246, 0251, 0252, 0255, 0261, 0263, 0265, 0266, 0271, 0274, 0306, 0311, 0315,
	0325, 0331, 0332, 0343, 0346, 0351, 0356, 0364, 0365, 0371, 0411, 0412, 0413, 0423, 0431, 0432, 0445, 0446, 0452,
	0454, 0455, 0462, 0464, 0465, 0466, 0503, 0506, 0516, 0523, 0526, 0532, 0546, 0565, 0606, 0612, 0624, 0627, 0631,
	0632, 0654, 0662, 0664, 0703, 0712, 0723, 0731, 0732, 0734, 0743, 0754 };
static char dcs_txt[209][6];
static const char *v_dcs[209];
static void dcs_names(void)
{
	for (int i = 0; i < 208; i++) {
		uint16_t c = dcs_codes[i % 104];
		char *t = dcs_txt[i + 1];
		t[0] = (char)('0' + (c >> 6)); t[1] = (char)('0' + ((c >> 3) & 7)); t[2] = (char)('0' + (c & 7));
		t[3] = i < 104 ? 'N' : 'I'; t[4] = 0;
		v_dcs[i + 1] = t;
	}
}
static const ui_value_t v_offs[] = { V_TEXT(VAL_OFF), V_RAW("+600k"), V_RAW("-600k"), V_RAW("+5M"), V_RAW("-5M"), V_RAW("+7.6M"), V_RAW("-7.6M"), V_RAW("+1.6M"), V_RAW("-1.6M"), V_RAW("+3M"), V_RAW("-3M"), V_RAW("+12M"), V_RAW("-12M"), V_TEXT(VAL_CUSTOM) };
const int32_t offs_hz[] = { 0, 600000, -600000, 5000000, -5000000, 7600000, -7600000, 1600000, -1600000, 3000000, -3000000, 12000000, -12000000, 0 };
int32_t custom_offs(void) { int32_t v; memcpy(&v, &saved.x[126], 4); return v == -1 ? 0 : v; }	// 1.1: a typed offset (x[126..129])
uint32_t custom_tg(void) { uint32_t v; memcpy(&v, &saved.x[130], 4); return v == 0xFFFFFFFFu ? 0 : v; }	// 1.1: a typed talk group (x[130..133])
static const ui_value_t v_tot[] = { V_TEXT(VAL_OFF), V_RAW("30 s"), V_RAW("1 min"), V_RAW("2 min"), V_RAW("3 min"), V_RAW("5 min") };
const uint16_t tot_s[] = { 0, 30, 60, 120, 180, 300 };
static const ui_value_t v_mic[] = { V_RAW("0"), V_RAW("1"), V_RAW("2"), V_RAW("3"), V_RAW("4"), V_RAW("5"), V_RAW("6"), V_RAW("7") };	// stock's mic levels
static const uint8_t mic_db[] = { 7, 8, 9, 10, 11, 18, 19, 20 };		// their gains (stock's table at 0x030AEB60)
// EA7JRS (#76): the digital modes' own mic gain (or FM's), and the decoded voice's fixed gain with the AGC off
static const ui_value_t v_micd[] = { V_TEXT(VAL_AS_FM), V_RAW("0"), V_RAW("1"), V_RAW("2"), V_RAW("3"), V_RAW("4"), V_RAW("5"), V_RAW("6"), V_RAW("7") };
static const ui_value_t v_drxg[] = { V_RAW("0 dB"), V_RAW("+3 dB"), V_RAW("+6 dB"), V_RAW("+9 dB"), V_RAW("+12 dB"), V_RAW("-6 dB"), V_RAW("-3 dB") };
static const ui_value_t v_hipow[] = { V_TEXT(VAL_FULL), V_RAW("5 W") };		// 1.5 (PR #86, EA7JRS): what High gives (Full as stock)
static const ui_value_t v_fmrx[] = { V_RAW("0 dB"), V_RAW("+3 dB"), V_RAW("+6 dB"), V_RAW("-6 dB"), V_RAW("-3 dB") };	// 1.5 (#76): FM receive gain
static const int8_t fmrx_db[] = { 0, 3, 6, -6, -3 };
static const ui_value_t v_roglvl[] = { V_TEXT(VAL_HIGH), V_TEXT(VAL_MID), V_TEXT(VAL_LOW) };	// 1.5 (Discord): how loud the roger tones go out
static const ui_value_t v_txtfmt[] = { V_TEXT(VAL_STANDARD), V_RAW("ETSI"), V_RAW("Motorola") };	// 1.5 (#75): the DMR text format sent (any is read)
static const int8_t drxg_db[] = { 0, 3, 6, 9, 12, -6, -3 };
static const ui_value_t v_vox[] = { V_TEXT(VAL_OFF), V_RAW("1"), V_RAW("2"), V_RAW("3"), V_RAW("4"), V_RAW("5") };
static const ui_value_t v_trunk[] = { V_TEXT(VAL_OFF), V_TEXT(VAL_ALL_CALLS), V_TEXT(VAL_MY_GROUP) };
// EA7JRS (#66): roaming keeping your talk group; its level and wait; the DTMF dialer's lead-in (the first is the default)
static const ui_value_t v_roam[] = { V_TEXT(VAL_OFF), V_TEXT(VAL_ON), V_TEXT(VAL_KEEP_TG) };
static const ui_value_t v_roamlvl[] = { V_RAW("-105 dBm"), V_RAW("-100 dBm"), V_RAW("-95 dBm"), V_RAW("-90 dBm"), V_RAW("-115 dBm"), V_RAW("-110 dBm") };
static const int8_t roamlvl_dbm[] = { -105, -100, -95, -90, -115, -110 };
static const ui_value_t v_roamt[] = { V_RAW("20 s"), V_RAW("30 s"), V_RAW("1 min"), V_RAW("2 min"), V_RAW("5 s"), V_RAW("10 s") };
static const uint16_t roamt_s[] = { 20, 30, 60, 120, 5, 10 };
static const ui_value_t v_dtmflead[] = { V_RAW("0.3 s"), V_RAW("0.5 s"), V_RAW("0.8 s"), V_RAW("1 s"), V_RAW("1.5 s"), V_RAW("2 s") };
const uint16_t dtmflead_ms[] = { 300, 500, 800, 1000, 1500, 2000 };
static const ui_value_t v_mdc[] = { V_TEXT(VAL_OFF), V_TEXT(VAL_START), V_TEXT(VAL_END), V_TEXT(VAL_BOTH) };
static const ui_value_t v_mode[] = { V_RAW("FM"), V_RAW("DMR"), V_RAW("NXDN"), V_RAW("P25"), V_RAW("NXDN96"), V_RAW("dPMR"), V_RAW("YSF"), V_RAW("M17"), V_RAW("D-STAR"), V_RAW("SSB (RX)"), V_RAW("AM (RX)") };	// 1.3: AM (receive, GitHub #35); 1.5: the receive-only ones say so (GitHub #75); 1.7: dPMR transmits
static const ui_value_t v_cc[] = { V_RAW("0"), V_RAW("1"), V_RAW("2"), V_RAW("3"), V_RAW("4"), V_RAW("5"), V_RAW("6"), V_RAW("7"), V_RAW("8"), V_RAW("9"), V_RAW("10"), V_RAW("11"), V_RAW("12"), V_RAW("13"), V_RAW("14"), V_RAW("15") };
static const ui_value_t v_ts[] = { V_RAW("TS 1"), V_RAW("TS 2") };
static const ui_value_t v_tg[] = { V_RAW("91"), V_RAW("93"), V_RAW("3100"), V_RAW("92"), V_RAW("95"), V_RAW("8"), V_RAW("9"), V_RAW("2"), V_RAW("310"), V_RAW("311"), V_RAW("9990"), V_RAW("9998"), V_TEXT(VAL_CUSTOM) };
const uint32_t tg_ids[] = { 91, 93, 3100, 92, 95, 8, 9, 2, 310, 311, 9990, 9998, 0 };
static setting_t settings[NSET] = {
	[SET_MODE] = { TXT_PREF_MODE, IC_RADIO, C_BLUE, 11, v_mode, 0 },
	[SET_SQ] = { TXT_PREF_SQ, IC_SCOPE, C_BLUE, 10, v_sq, 4 },	// 1.1.3: 4 to start (2 before)
	[SET_STEP] = { TXT_PREF_STEP, IC_DUAL, C_GREEN, 5, v_step, 3 },
	[SET_BW] = { TXT_PREF_BW, IC_SCOPE, C_TEAL, 2, v_bw, 1 },
	[SET_OFFS] = { TXT_PREF_OFFS, IC_REPEAT, C_ORANGE, 14, v_offs, 0 },
	// 1.2.1: a tone or code to listen for and one to send, each its own row, as on the UV-32 (one row did both)
	// Settings > FM has one row for each kind (SET_CTCSSM, SET_DCSM: On / Off); OK there opens that kind's own page
	[SET_TONE] = { TXT_PREF_TONE, IC_FM, C_PINK, 51, v_ctcss, 0 },
	[SET_DCS] = { TXT_PREF_DCS, IC_FM, C_PURPLE, 209, 0, 0 },
	[SET_RTONE] = { TXT_PREF_RTONE, IC_FM, C_PINK, 51, v_ctcss, 0 },
	[SET_RDCS] = { TXT_PREF_RDCS, IC_FM, C_PURPLE, 209, 0, 0 },
	[SET_CTCSSM] = { TXT_PREF_CTCSSM, IC_FM, C_PINK, 0, 0, 0 },
	[SET_DCSM] = { TXT_PREF_DCSM, IC_FM, C_PURPLE, 0, 0, 0 },
	[SET_CC] = { TXT_PREF_CC, IC_P25, C_BLUE, 16, v_cc, 1 },
	[SET_TS] = { TXT_PREF_TS, IC_DUAL, C_TEAL, 2, v_ts, 0 },
	[SET_TG] = { TXT_PREF_TG, IC_CONTACTS, C_GREEN, 13, v_tg, 0 },	// 1.7: two words, as everywhere else on the radio
	[SET_POWER] = { TXT_PREF_POWER, IC_REPEAT, C_RED, 3, v_pow, 0 },
	[SET_TOT] = { TXT_PREF_TOT, IC_RECENT, C_RED, 6, v_tot, 0 },
	[SET_ROGER] = { TXT_PREF_ROGER, IC_CHAT, C_GREEN, 5, v_roger, 0 },
	[SET_BUSY] = { TXT_PREF_BUSY, IC_RADIO, C_ORANGE, 2, v_onoff, 0 },
	[SET_MIC] = { TXT_PREF_MIC, IC_CONTACTS, C_BLUE, 8, v_mic, 3 },	// EA7JRS (#76): RX or TX in the name (the digital ones are in DMR & digital)
	[SET_MICD] = { TXT_PREF_MICD, IC_CONTACTS, C_BLUE, 9, v_micd, 0 },
	[SET_DRXG] = { TXT_PREF_DRXG, IC_P25, C_BLUE, 7, v_drxg, 0 },
	[SET_LIGHT] = { TXT_PREF_LIGHT, IC_WEATHER, C_PURPLE, 5, v_light, 1 },
	[SET_GPS] = { TXT_PREF_GPS, IC_GPS, C_BLUE, 2, v_onoff, 1 },
	[SET_TZ] = { TXT_PREF_TZ, IC_RECENT, C_ORANGE, NTZ, v_tz, 2 },
	[SET_HOURS] = { TXT_PREF_HOURS, IC_RECENT, C_TEAL, 2, v_hours, 0 },
	[SET_VOX] = { TXT_PREF_VOX, IC_CONTACTS, C_GREEN, 6, v_vox, 0 },
	[SET_DECODE] = { TXT_PREF_DECODE, IC_PAGER, C_PURPLE, 2, v_onoff, 0 },
	[SET_THEME] = { TXT_PREF_THEME, IC_SETTINGS, C_PURPLE, 18, v_theme, 0 },	// 1.5: Outdoor (GitHub #75)
	[SET_AUTOLOCK] = { TXT_PREF_AUTOLOCK, IC_TOOLS, C_ORANGE, 5, v_alock, 0 },
	[SET_PIN] = { TXT_PREF_PIN, IC_TOOLS, C_RED, 2, v_pin, 0 },
	[SET_DLEVEL] = { TXT_PREF_DLEVEL, IC_P25, C_BLUE, 2, v_dlevel, 0 },
	[SET_APO] = { TXT_PREF_APO, IC_RECENT, C_GRAY, 5, v_apo, 0 },
	[SET_LATCH] = { TXT_PREF_LATCH, IC_RADIO, C_RED, 2, v_onoff, 0 },
	[SET_SCANRES] = { TXT_PREF_SCANRES, IC_SCAN, C_RED, 3, v_scanres, 0 },
	[SET_SCANBOOT] = { TXT_PREF_SCANBOOT, IC_SCAN, C_ORANGE, 2, v_onoff, 0 },
	[SET_BTRIM] = { TXT_PREF_BTRIM, IC_TOOLS, C_GREEN, 7, v_btrim, 0 },
	[SET_ENDBEEP] = { TXT_PREF_ENDBEEP, IC_FM, C_GREEN, 2, v_onoff, 0 },
	[SET_BEEPLVL] = { TXT_PREF_BEEPLVL, IC_FM, C_PINK, 3, v_beeplvl, 0 },	// (GitHub bug 33)
	[SET_BRIGHT] = { TXT_PREF_BRIGHT, IC_WEATHER, C_ORANGE, 4, v_bright, 0 },
	[SET_DIM] = { TXT_PREF_DIM, IC_WEATHER, C_GRAY, 3, v_dimmode, 0 },
	[SET_SK2] = { TXT_PREF_SK2, IC_RADIO, C_BLUE, 7, v_sk2, 0 },
	[SET_SCANALL] = { TXT_PREF_SCANALL, IC_SCAN, C_RED, 3, v_scanall, 0 },
	[SET_PRIOW] = { TXT_PREF_PRIOW, IC_SCAN, C_ORANGE, 2, v_onoff, 0 },
	[SET_SAVER] = { TXT_PREF_SAVER, IC_TOOLS, C_GREEN, 2, v_onoff, 0 },
	[SET_SLEEP] = { TXT_PREF_SLEEP, IC_RECENT, C_PURPLE, 5, v_sleep, 0 },
	[SET_WDOG] = { TXT_PREF_WDOG, IC_TOOLS, C_RED, 2, v_onoff, 0 },
	[SET_WXALERT] = { TXT_PREF_WXALERT, IC_WEATHER, C_ORANGE, 2, v_onoff, 0 },
	[SET_TRACK] = { TXT_PREF_TRACK, IC_GPS, C_BLUE, 5, v_track, 0 },
	[SET_SATALARM] = { TXT_PREF_SATALARM, IC_SAT, C_ORANGE, 3, v_satalarm, 0 },
	[SET_TALIAS] = { TXT_PREF_TALIAS, IC_CONTACTS, C_GREEN, 2, v_onoff, 0 },
	[SET_SK1K] = { TXT_PREF_SK1K, IC_RADIO, C_BLUE, 17, v_keyact, 0 },
	[SET_SK1L] = { TXT_PREF_SK1L, IC_RADIO, C_TEAL, (uint8_t)(sizeof v_holdb / sizeof v_holdb[0]), v_holdb, 0 },
	[SET_SK2L] = { TXT_PREF_SK2L, IC_RADIO, C_TEAL, (uint8_t)(sizeof v_holdb / sizeof v_holdb[0]), v_holdb, 16 },	// (PR #153: Quick settings on a new radio)
	[SET_P1L] = { TXT_PREF_P1L, IC_RADIO, C_PURPLE, 17, v_keyact, 0 },
	[SET_P2L] = { TXT_PREF_P2L, IC_RADIO, C_PURPLE, 17, v_keyact, 0 },
	[SET_TRIM] = { TXT_PREF_TRIM, IC_SCOPE, C_TEAL, 11, v_trim, 0 },
	[SET_SHAREPOS] = { TXT_PREF_SHAREPOS, IC_GPS, C_GREEN, 2, v_onoff, 0 },
	[SET_WIDERX] = { TXT_PREF_WIDERX, IC_SCOPE, C_PURPLE, 2, v_onoff, 0 },
	[SET_AUTOOFS] = { TXT_PREF_AUTOOFS, IC_REPEAT, C_ORANGE, 2, v_onoff, 0 },
	[SET_CALLCH] = { TXT_PREF_CALLCH, IC_PHONE, C_GREEN, 4, v_callch, 0 },
	[SET_BOOTSND] = { TXT_PREF_BOOTSND, IC_FM, C_PINK, 2, v_onrev, 0 },	// (kept as 0 = On: a new setting reads 0)
	[SET_TEXTBG] = { TXT_PREF_TEXTBG, IC_CHAT, C_PURPLE, 2, v_onoff, 0 },
	[SET_MDC] = { TXT_PREF_MDC, IC_CHAT, C_ORANGE, 4, v_mdc, 0 },
	[SET_PERMIT] = { TXT_PREF_PERMIT, IC_FM, C_TEAL, 2, v_onoff, 0 },
	[SET_PORT] = { TXT_PREF_PORT, IC_RADIO, C_BLUE, PORT_N, v_port, 0 },
	[SET_TRUNK] = { TXT_PREF_TRUNK, IC_REPEAT, C_ORANGE, 3, v_trunk, 0 },
	[SET_ROAM] = { TXT_PREF_ROAM, IC_REPEAT, C_TEAL, 3, v_roam, 0 },	// EA7JRS (#66): Off / On / Keep TG
	[SET_ROAMLVL] = { TXT_PREF_ROAMLVL, IC_REPEAT, C_TEAL, 6, v_roamlvl, 0 },	// EA7JRS (#66): the repeater counts as gone under this
	[SET_ROAMT] = { TXT_PREF_ROAMT, IC_REPEAT, C_TEAL, 6, v_roamt, 0 },	// and after this long
	[SET_DTMFLEAD] = { TXT_PREF_DTMFLEAD, IC_FM, C_PINK, 6, v_dtmflead, 0 },	// the dialer's carrier before the first digit
	[SET_APRSF] = { TXT_PREF_APRSF, IC_APRS, C_GREEN, 12, v_aprsf, 0 },	// 1.5.1 (#111): the twelfth is Custom
	[SET_CBREG] = { TXT_PREF_CBREG, IC_RADIO, C_ORANGE, 5, v_cbreg, 0 },
	[SET_ZWX] = { TXT_PREF_ZWX, IC_ZONES, C_TEAL, 2, v_showhide, 0 },
	[SET_ZOLD] = { TXT_PREF_ZOLD, IC_ZONES, C_GRAY, 2, v_showhide, 0 },
	[SET_LED] = { TXT_PREF_LED, IC_WEATHER, C_GREEN, 4, v_led, 1 },
	[SET_APATH] = { TXT_PREF_APATH, IC_APRS, C_GREEN, 5, v_apath, 0 },
	[SET_REGION] = { TXT_PREF_REGION, IC_RADIO, C_TEAL, 4, v_region, 0 },	// (its byte, x[156], was the About row's, never written)
	[SET_PAGERMODE] = { TXT_PREF_PAGERMODE, IC_PAGER, C_PURPLE, 3, v_pgmode, 0 },
	[SET_PAGEALERT] = { TXT_PREF_PAGEALERT, IC_PAGER, C_PURPLE, 3, v_pgalert, 0 },
	[SET_HIPOW] = { TXT_PREF_HIPOW, IC_REPEAT, C_RED, 2, v_hipow, 0 },	// 1.5 (PR #86): the PA's top as stock, or 5 W as rated (x[164])
	[SET_FMRXG] = { TXT_PREF_FMRXG, IC_FM, C_PINK, 5, v_fmrx, 0 },	// 1.5 (#76): the FM receive audio (x[165])
	[SET_ROGLVL] = { TXT_PREF_ROGLVL, IC_CHAT, C_GREEN, 3, v_roglvl, 0 },	// 1.5: the roger tones' deviation (x[166])
	[SET_DREPLY] = { TXT_PREF_DREPLY, IC_P25, C_PURPLE, 2, v_onrev, 0 },	// 1.5 (#75): answer private-call requests, checks, alerts, texts (x[167])
	[SET_TXTFMT] = { TXT_PREF_TXTFMT, IC_CHAT, C_PURPLE, 3, v_txtfmt, 0 },	// 1.5 (#75): DMR standard (UTF-16LE), ETSI (BE, as 1.4) or Motorola TMS texts (x[168])
	[SET_ABOUT] = { TXT_PREF_ABOUT, IC_RADIO, C_GRAY, 0, 0, 0 },
	[SET_ZCARD] = { TXT_PREF_ZCARD, IC_ZONES, C_TEAL, 2, v_onrev, 0 },	// 1.8 (#212, PR #246): the zone over a large channel name on the home card (x[45] bit 6: off)
	[SET_KISSF] = { TXT_PREF_KISSF, IC_RADIO, C_BLUE, 2, v_kissf, 0 },	// EA7JRS (PR #107): KISS on the APRS frequency or on the channel tuned (x[45] bit 5)
};
// The IARU region for the band plan of what sends by itself: the one chosen, or (Auto) the one of the GPS position,
// of the last position known, or of the time zone chosen in Settings while there has been no position
static const uint8_t tz_region[] = { 2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 3, 3, 3, 3, 3, 3, 3, 3, 3, 2, 2, 1, 1, 0 };
_Static_assert(sizeof tz_region == NTZ, "a time zone without its region");
int ui_region(void)
{
	int v = settings[SET_REGION].v, z = settings[SET_TZ].v < NTZ ? settings[SET_TZ].v : 8;
	if (v >= 1 && v <= 3) return v;
	if (gps.fix) return region_of(gps.lat_e5, gps.lon_e5);
	if (saved.last_lat != 0x7FFFFFFF) return region_of(saved.last_lat, saved.last_lon);
	if (tz_region[z]) return tz_region[z];
	return tz_custom() <= -180 && tz_custom() >= -600 ? 2 : 1;	// a typed offset: the Americas, or the narrower plan
}
// 1.5 (Discord, Laurent): the region known for sure (Settings > Region set by hand, a GPS fix now or before), for the
// encryption check: a guess from the time zone keeps every region's amateur bands closed to it
void region_update(void) { int v = settings[SET_REGION].v; radio_set_region(ui_region()); radio_region_sure((v >= 1 && v <= 3) || gps.fix || saved.last_lat != 0x7FFFFFFF); }
_Static_assert(NSET <= 102, "no room for another Settings row: x[151..187] is full");
// 1.5.1: the FM presets (fmpre.h) right after the rows, the weather codes after them (weather.inc: x[178..187]). Rows 65 and
// up take x[151 + (row - 65)] and the last row (About) is never kept: a new row needs room found first
_Static_assert(FMP_N == 8, "the FM app says 8 presets (full, two columns of four)");
_Static_assert(SET_ABOUT == NSET - 4 && SET_BEEPLVL == NSET - 3 && SET_KISSF == NSET - 2 && SET_ZCARD == NSET - 1 && 86 + SET_ABOUT - 1 < FMP_AT, "no room for another Settings row: x[151..168] is full (x[169..177]: the FM presets); rows after About are kept in bits (slot)");
_Static_assert(FMP_AT + FMP_BYTES <= 178, "the FM presets run into the weather codes");
uint8_t zone_card = 1;
static uint8_t beep_row, kiss_row, zcard_row;	// 1.6: Beep level is kept in x[45] bits 1-2 (no byte left for a row), 1.7 KISS on in bit 5: their slots are these stand-ins (settings_apply, settings_restore)
uint8_t *slot(int i) { return i == SET_BEEPLVL ? &beep_row : i == SET_KISSF ? &kiss_row : i == SET_ZCARD ? &zcard_row : i < 19 ? &saved.v[i] : i < 28 ? &saved.x[32 + i] : i < 40 ? &saved.x[160 + i] : i < 65 ? &saved.x[165 + i] : &saved.x[86 + i]; }	// 1.3: rows 65 and up at x[151..187] (they ran into the waypoints at x[230..253])	// (x[200..204]: the PIN)	// where row i is kept (x[64..121] are taken)
// 1.5: the new features' few bytes, packed (saved.x has 41 left): x[41..50] and, from x[187] down, x[166..187]. The
// Settings rows take x[156..] going up (row 70 on), so a list kept from the top meets them last. A field is n bits from
// bit b of x[at] on (little-endian bit order)
uint32_t xbits(int at, int b, int n) { uint32_t v = 0; for (int i = 0; i < n; i++, b++) v |= (uint32_t)(saved.x[at + b / 8] >> (b % 8) & 1u) << i; return v; }
void xbits_set(int at, int b, int n, uint32_t v) { for (int i = 0; i < n; i++, b++) { uint8_t m = (uint8_t)(1u << (b % 8)); if (v >> i & 1u) saved.x[at + b / 8] |= m; else saved.x[at + b / 8] &= (uint8_t)~m; } }
// EA7JRS: CB radio's AM / FM (# in Tools > CB): saved.x[45] bits 3-4 (1.6: x[177] is an FM preset's), 0 as the CB band setting says, 1 AM, 2 FM
int cb_is_fm(void) { int m = CB_MOD, r = settings[SET_CBREG].v; return m ? m == 2 : r == 1 || r == 3 || r == 4; }
void cb_apply(void) { rf_cb_fm(cb_is_fm()); rf_cb_am_uk(CB_MOD == 1); }	// (AM chosen: up to 27.995 for the UK channels)
// 1.5 (GitHub #67): Freq trim in 0.1 ppm steps. The row's own byte keeps the whole ppm as before (0, +1..+5, -5..-1:
// 1.4.1 reads it the same way), and the tenths, -9..+9, sit in x[50] bits 0-4. P1 / P2 step 0.1 ppm, -5.0..+5.0
static const int8_t trim_pp[11] = { 0, 1, 2, 3, 4, 5, -5, -4, -3, -2, -1 };
int trim_tenths(void)
{
	int f = (int)xbits(50, 0, 5); if (f >= 16) f -= 32;
	if (f < -9 || f > 9) f = 0;
	int t = trim_pp[settings[SET_TRIM].v % 11] * 10 + f;
	return t < -50 ? -50 : t > 50 ? 50 : t;
}
void trim_set(int t)
{
	t = t < -50 ? -50 : t > 50 ? 50 : t;
	int c = t / 10, f = t - c * 10;			// whole ppm toward zero, the tenths the same sign
	settings[SET_TRIM].v = (uint8_t)(c >= 0 ? c : 11 + c);
	xbits_set(50, 0, 5, (uint32_t)(f & 31));
}
#ifdef WAVEX_VOX
#define VOX_LEVEL settings[SET_VOX].v
#else
#define VOX_LEVEL 0			// 1.5: VOX is out of this build (a level kept from 1.4.1 does nothing)
#endif
void analog_apply(void)
{
	radio_set_analog(settings[SET_DECODE].v, settings[SET_MDC].v, (uint16_t)(saved.x[0] << 8 | saved.x[1]),
			 VOX_LEVEL, settings[SET_PERMIT].v);
}
ui_preference_effect_t ui_preferences_apply(int i, int restoring)	// a row's value to the radio, and kept for the next power-on
{
	ui_preference_effect_t effect = UI_PREF_APPLIED;
	uint8_t v = settings[i].v;
	switch (i) {
	case SET_SQ: rv.sq = v; break;
	case SET_TZ: if (v == TZ_CUSTOM && !restoring) effect = UI_PREF_EDIT_TIMEZONE; region_update(); break;	// 1.3: type the offset
	case SET_APRSF:					// 1.1.3; 1.5.1 (#111): Custom, a typed frequency
		if (v == APRS_CUSTOM) { uint32_t k = aprs_custom_khz(); if (k) radio_set_aprs_hz(k * 1000); if (!restoring) effect = UI_PREF_EDIT_APRS; }	// (none yet: the one in use stays while it is typed)
		else {
			radio_set_aprs_hz(aprs_hz_of[v < 11 ? v : 0]); aprsf_last = (uint8_t)v;
			if (!restoring) { const char *n = bandplan_note(ui_region(), aprs_hz_of[v < 11 ? v : 0], BP_DATA, 0); if (n) ui_toast(ui_tr_radio_notice(n)); }	// EA7JRS (PR #100): the band plan, a note
		}
		break;
	case SET_APATH: aprs_set_path(v); break;	// 1.2
	case SET_REGION: region_update(); break;
	case SET_PAGERMODE: pager_mode = v; break;
	case SET_CBREG: if (!restoring) xbits_set(45, 3, 2, 0); cb_apply(); break;	// (EA7JRS: a new band: its own AM or FM again)
	case SET_ZOLD: radio_codeplug_hide(v); break;
	case SET_ZWX: radio_scan_zone0(!v); break;	// 1.3: a hidden WaveX zone is not scanned by "All zones"
	case SET_STEP: radio_set_step(step_hz[v]); break;
	case SET_BW: radio_set_wide(v); break;
	case SET_OFFS: radio_set_offset(v == OFFS_CUSTOM ? custom_offs() : offs_hz[v]); if (v == OFFS_CUSTOM && !restoring) effect = UI_PREF_EDIT_OFFSET; break;
	case SET_SCANRES: radio_scan_mode(v); break;
	case SET_SCANALL: radio_set_scan_all(v); break;
	case SET_PRIOW: radio_set_prio_watch(v); break;
	case SET_SAVER: radio_set_saver(v); break;
	case SET_WXALERT: radio_set_wxalert(v); break;
	case SET_TRACK: { static const uint16_t ev[] = { 0, 10, 30, 60, 300 }; track_set(ev[v % 5]); break; }
	case SET_TALIAS: dmr_set_alias(v ? saved.call : ""); break;
	case SET_SHAREPOS: radio_set_c4fm_gps(v); break;	// EA7JRS: our position in C4FM too, and (PR #113) in M17's LSF
	case SET_SLEEP: sleep11_set(v); if (v && !restoring) ui_toast(ui_tr(TXT_SET_MSG_SLEEP)); break;
	case SET_WDOG: if (!restoring) { if (v) wd_start(); else wd_stop(); } break;
	case SET_BRIGHT: case SET_DIM: { static const uint8_t lv[] = { 100, 75, 50, 25 }; backlight_set(lv[settings[SET_BRIGHT].v % 4], 6, settings[SET_DIM].v == 2); backlight(1); break; }
	case SET_TRIM: rf_trim_tenths(trim_tenths()); break;	// 1.5 (#67): in 0.1 ppm
	case SET_WIDERX: rf_wide_rx(v); if (!restoring && v) ui_toast(ui_tr(TXT_SET_MSG_WIDE_RX)); break;
	case SET_TONE: if (v || !settings[SET_DCS].v) radio_set_tone(ctcss[v]); break;
	case SET_DCS:
		if (v) radio_set_tone((uint16_t)(0x8000 | (v > 104 ? 0x4000 : 0) | dcs_codes[(v - 1) % 104]));
		else if (!settings[SET_TONE].v) radio_set_tone(0);
		break;
	case SET_RTONE: if (v || !settings[SET_RDCS].v) radio_set_rtone(ctcss[v]); break;
	case SET_RDCS:
		if (v) radio_set_rtone((uint16_t)(0x8000 | (v > 104 ? 0x4000 : 0) | dcs_codes[(v - 1) % 104]));
		else if (!settings[SET_RTONE].v) radio_set_rtone(0);
		break;
	case SET_MODE: case SET_CC: case SET_TS: case SET_TG:
		if (i == SET_TG && v == TG_CUSTOM && !restoring) effect = UI_PREF_EDIT_TG;
		if (!restoring || i == SET_TG)
			radio_set_dmr(settings[SET_MODE].v, settings[SET_CC].v, settings[SET_TS].v + 1, TG_OF(settings[SET_TG].v));
		// Mode is the VFO's: on a memory channel (which has its own mode) it moves to the VFO on that frequency
		if (!restoring && i == SET_MODE && !radio_is_vfo() && rf.hz) {
			vfo_clean();
			radio_vfo(rf.hz);
			ui_toast(ui_tr(TXT_SET_MSG_VFO));
		}
		break;
	case SET_POWER: radio_set_power(v); break;
	case SET_TOT: radio_set_tot(tot_s[v]); break;
	case SET_BEEPLVL: beep_level(v); if (!restoring) xbits_set(45, 1, 2, (uint32_t)v); break;
	case SET_ZCARD: zone_card = v == 0; if (!restoring) xbits_set(45, 6, 1, (uint32_t)v); break;
	case SET_KISSF: radio_set_kiss_here(v == 1); if (!restoring) { xbits_set(45, 5, 1, (uint32_t)v); if (v == 1) ui_toast(ui_tr(TXT_SET_MSG_KISS)); } break;	// EA7JRS (PR #107)	// (x[45] bit 0: DCS read upside down)
	case SET_ROGER: radio_set_roger(v); break;
	case SET_HIPOW: cal_set_high_full(v == 0); break;	// 1.5 (PR #86, EA7JRS): 0 Full (as stock), 1 5 W
	case SET_FMRXG: rf_fm_rx_db(fmrx_db[v % 5]); break;	// 1.5 (#76)
	case SET_ROGLVL: radio_set_roger_level(v); break;	// 1.5
	case SET_DREPLY: radio_dmr_replies(!v); break;		// 1.5 (#75): 0 = On
	case SET_TXTFMT: dmr_text_format(v % 3); break;		// 1.5 (#75)
	case SET_BUSY: radio_set_busylock(v); break;
	case SET_MIC: case SET_MICD: { int d = settings[SET_MICD].v % 9; radio_mic(mic_db[settings[SET_MIC].v % 8], d ? mic_db[d - 1] : 0xFF); break; }
	case SET_DRXG: voice_gain_db(drxg_db[v % 7]); break;
	case SET_GPS: gps_power(v); break;
	case SET_ROAM: case SET_ROAMLVL: case SET_ROAMT:	// EA7JRS (#66): it used to take effect only after Trunking was used
		radio_roam_set(settings[SET_ROAM].v, roamlvl_dbm[settings[SET_ROAMLVL].v % 6], roamt_s[settings[SET_ROAMT].v % 6] * 1000u);
		if (!restoring) settings_dirty();
		break;
	case SET_TRUNK:
		if (restoring) { settings[i].v = 0; break; }	// never on by itself at power-on: the channel decides
		{
			uint32_t tg = rv.mode == 2 ? radio_p25_tg() : (rv.mode == 3 || rv.mode == 4) ? (saved.nxdn_tg ? saved.nxdn_tg : 1) : rv.tg;
			radio_trunk_filter(v == 2 ? (uint16_t)tg : 0);
			if (!radio_trunk(v > 0)) { settings[i].v = 0; ui_toast(ui_tr(TXT_SET_MSG_TRUNK_NEED)); }
			else ui_toast(v ? ui_tr(TXT_SET_MSG_TRUNK_ON) : ui_tr(TXT_SET_MSG_TRUNK_OFF));
		}
		break;
	case SET_PORT: port_set_mode(v); if (!restoring) ui_toast(v == PORT_HOTSPOT ? ui_tr(TXT_SET_MSG_PORT_HOTSPOT) : v == PORT_KISS ? ui_tr(TXT_SET_MSG_PORT_KISS) : v == PORT_CAT ? ui_tr(TXT_SET_MSG_PORT_CAT) : v == PORT_NMEA ? ui_tr(TXT_SET_MSG_PORT_NMEA) : v == PORT_NET ? ui_tr(TXT_NET_ON) : ui_tr(TXT_SET_MSG_PORT_PC)); break;
	case SET_VOX: case SET_DECODE: case SET_MDC: case SET_PERMIT: analog_apply(); break;
	case SET_THEME: gfx_theme(v == 8 ? (rv.hour >= 7 && rv.hour < 19 ? 3 : 0) : v == 9 ? 8 : v == 17 ? 15 : v >= 10 ? aprs_theme(v) : v); if (!restoring) effect = UI_PREF_RETHEME; break;	// Auto: Light by day, WaveX at night	// the whole screen in the new colours
	case SET_DLEVEL: voice_agc(v); break;
	case SET_PIN: if (v && !restoring) return UI_PREF_CREATE_PIN; break;	// a new PIN first
	}
	if (settings[i].n) { *slot(i) = v; if (!restoring) settings_dirty(); }
	return effect;
}
void settings_restore(void)	// at power-on: the saved values (if any) to every row
{
	dcs_names();
	// 1.3: the rows from "APRS path" on were kept at x[230..], inside waypoint 1 (x[254] 3: moved). 1.2 had one row
	// there, the 1.2.1 test builds five. If nothing but those rows is in waypoint 1, it is emptied again.
	if (saved.x[254] < 3 && saved.v[0] != 0xFF) {
		static const uint8_t moved[5] = { SET_APATH, SET_RTONE, SET_RDCS, SET_CTCSSM, SET_DCSM };
		int n = saved.x[254] == 2 ? 5 : 1, only_rows = 1;
		for (int k = 0; k < 8; k++) {
			uint8_t v = saved.x[230 + k];
			if (k < n && v < settings[moved[k]].n) *slot(moved[k]) = v;
			else if (v) only_rows = 0;
		}
		if (only_rows) memset(&saved.x[230], 0, 8);
		settings_dirty();
	}
	if (saved.v[0] != 0xFF)
		for (int i = 0; i < NSET; i++) if (settings[i].n && *slot(i) < settings[i].n) settings[i].v = *slot(i);
	settings[SET_SLEEP].v = 0;			// the sleep timer starts off at every power-on
	// 1.1.3: squelch 4 is the start now (2 before, and the level counts from this radio's quiet reading since 1.1.3):
	// a radio still on the old start moves up once (x[254] 1: done)
	if (saved.v[0] != 0xFF && saved.x[254] < 1) { if (settings[SET_SQ].v == 2) settings[SET_SQ].v = 4; saved.x[254] = 1; *slot(SET_SQ) = settings[SET_SQ].v; settings_dirty(); }
	// 1.2.1: a radio that had one tone or code for both ways keeps listening for it (x[254] 2: done); a new radio starts
	// with nothing to move
	if (saved.x[254] < 2) {
		if (saved.v[0] != 0xFF) {
			settings[SET_RTONE].v = settings[SET_TONE].v; settings[SET_RDCS].v = settings[SET_DCS].v;
			*slot(SET_RTONE) = settings[SET_RTONE].v; *slot(SET_RDCS) = settings[SET_RDCS].v; settings_dirty();
		}
		saved.x[254] = 2;
	}
	if (saved.x[254] < 3) saved.x[254] = 3;
	// 1.5.1: the FM presets moved to x[169..177]: what 1.5 left there (its presets 4-10, unreachable once the first
	// ones were written over) is cleared, and so are the Custom APRS frequency's bytes (x[254] 4: done)
	if (saved.x[254] < 4) { memset(&saved.x[FMP_AT], 0, FMP_BYTES); saved.x[102] = saved.x[103] = 0; saved.x[254] = 4; settings_dirty(); }
	// 1.6: Beep level in x[45] bits 1-2 (bit 0: DCS read upside down): whatever an older version left there is cleared
	// once, so it starts on Mid (x[254] 5: done)
	if (saved.x[254] < 5) { saved.x[45] &= 1u; saved.x[254] = 5; settings_dirty(); }
	settings[SET_BEEPLVL].v = (uint8_t)(xbits(45, 1, 2) % 3);
	settings[SET_ZCARD].v = (uint8_t)xbits(45, 6, 1);
	settings[SET_KISSF].v = (uint8_t)xbits(45, 5, 1);	// (1.7, PR #107: cleared with the rest of x[45] by step 5: APRS to start)
#ifndef WAVEX_VOX
	// 1.5: VOX is out of this build: a level kept from 1.4.1 is cleared, so a later build with VOX starts it Off (a
	// feature that transmits by itself starts Off)
	if (settings[SET_VOX].v) { settings[SET_VOX].v = 0; *slot(SET_VOX) = 0; settings_dirty(); }
#endif
	for (int i = 0; i < NSET; i++) if (i != SET_GPS) ui_preferences_apply(i, 1);
}
int ui_wake_on_signal(void) { return settings[SET_DIM].v == 1; }
int ui_led_mode(void) { return settings[SET_LED].v; }
uint32_t ui_backlight_ms(void) { static const uint32_t ms[] = { 10000, 30000, 60000, 300000, 0 }; return ms[settings[SET_LIGHT].v]; }
int ui_watchdog_on(void) { return settings[SET_WDOG].v; }
uint32_t ui_apo_ms(void) { static const uint32_t a[] = { 0, 1800000, 3600000, 7200000, 14400000 }; return a[settings[SET_APO].v % 5]; }
int ui_batt_trim_mv(void) { static const int16_t t[] = { 0, 100, 200, 300, -300, -200, -100 }; return t[settings[SET_BTRIM].v % 7]; }
int ui_boot_sound(void) { return settings[SET_BOOTSND].v == 0; }
int ui_gps_on(void) { return settings[SET_GPS].v; }


setting_t *ui_setting(int i) { return &settings[i]; }
const char *ui_setting_value(int row, unsigned value)
{
    if ((unsigned)row >= NSET) return "";

    const setting_t *s = ui_setting(row);
    if (value >= s->n) return "";

    if (row == SET_DCS || row == SET_RDCS) {
        if (value == 0) return ui_tr(TXT_VAL_OFF);
        return v_dcs[value] ? v_dcs[value] : "";
    }

    if (!s->values) return "";

    const ui_value_t *option = &s->values[value];

    return option->literal
        ? option->literal
        : ui_tr(option->text_id);
}
uint8_t ui_aprs_last_preset(void) { return aprsf_last; }
