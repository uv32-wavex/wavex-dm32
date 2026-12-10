// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 screens. Coordinates are inside the visible area (220 x 310): the case's bezel hides the panel's edges.
#include "mini.h"
#include "ui.h"
#include "track.h"
#include "chans.h"
#include "gfx.h"
#include "gps.h"
#include "fmath.h"
#include "fonts.h"
#include "icons.h"
#include "radio.h"
#include "rf.h"
#include "flash.h"
#include "settings.h"
#include "p25.h"
#include "board.h"
#include "p25tx.h"
#include "nxdn.h"
#include "ysf.h"
#include "analog.h"
#include "wxtext.h"
#include "c7000.h"
#include "voice.h"
#include "aprs.h"
#include "pocsag.h"
#include "sstv.h"
#include "sats.h"
#include "codec.h"
#include "dmr.h"
#include "iddb.h"
#include "gps.h"
#include "fsk4.h"
#include "crypt.h"
#include "port.h"
#include "net.h"
#include "hotspot.h"
#include "t3.h"
#include "m17.h"
#include "dpmr.h"
#include "dstar.h"
#include "cal.h"

#include "version.h"
#define VERSION WAVEX_VERSION

radio_view_t rv;

enum { S_HOME, S_APPS, S_SETTINGS, S_ABOUT, S_APP, S_PIN };
enum { A_P25, A_SCOPE, A_SCAN, A_CONTACTS, A_ZONES, A_CHANNELS, A_RECENT, A_APRS, A_SAT, A_WEATHER, A_REPEAT,
       A_FM, A_PAGER, A_DUAL, A_CLOCK, A_TOOLS, A_TEXT, A_GPS, A_KEYTEST, A_RADIOCHK, A_SIGNALS, A_HUNT, A_GAME, A_RSSI, A_TONE, A_MORSE, A_CALL, A_REF, A_LIGHT, A_CB, A_CLONE, A_SMETER, A_WAYPT, A_DTMF, A_WIRESX, A_NET,
       A_CHEDIT, A_FIND, A_VOR, A_FCOUNT, A_TRACKAPP, A_WXALERT, A_NUMENT, A_SSTV, A_NONE };
static int set_grp = -1, set_grp_i;
static int screen, app_i, set_i, set_top, app_id = A_NONE, tool_i, page_last = -1;
static uint32_t toast_ms, sw_ms, sw_run, idle_key_ms;
static int theme_redraw;
static int pin_new, pin_n; static char pin_try[5], pin_first[5];
static void pin_draw(void);
static void ui_key2(int k);
static void detect_start(void);
static uint32_t tm_ms, tm_set, tm_run, tm_mode, tm_alarm;	// the countdown timer (Clock, #)
static int entry_big;		// * while typing (Wide receive): four MHz digits, 1000.000 and up
static char entry[8];		// frequency typed on home: up to 7 digits (MHz then kHz), "" when not typing
static char chn_entry[6];	// 1.1.3: a channel number typed on home in channel mode (GitHub #16), "" when not typing
static int fm_on;		// broadcast FM playing
static uint32_t fm_khz = 97300;
static char fm_dig[5]; static int fm_n;	// a frequency being typed: 973 = 97.3, 1011 = 101.1

// ---- small text helpers (no printf on the radio) ----
static char *put_u(char *p, uint32_t v, int digits, char pad)
{
	char t[12];
	int n = 0;
	do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 11);
	while (n < digits) t[n++] = pad;
	while (n) *p++ = t[--n];
	*p = 0;
	return p;
}
static char *put_s(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *put_freq(char *p, uint32_t hz, int decimals)	// 146520000 -> "146.5200"
{
	p = put_u(p, hz / 1000000, 1, ' ');
	*p++ = '.';
	uint32_t frac = hz % 1000000;
	for (int i = 6; i > decimals; i--) frac /= 10;
	return put_u(p, frac, decimals, '0');
}
static char *put_fix(char *p, int32_t v, int decimals)	// 4071280, 5 -> "40.71280"
{
	if (v < 0) { *p++ = '-'; v = -v; }
	uint32_t d = 1;
	for (int i = 0; i < decimals; i++) d *= 10;
	p = put_u(p, (uint32_t)v / d, 1, ' ');
	if (decimals) { *p++ = '.'; p = put_u(p, (uint32_t)v % d, decimals, '0'); }
	return p;
}
static const char *mode_name(int m) { static const char *n[] = { "FM", "DMR", "P25", "NXDN", "NXDN96", "dPMR", "YSF", "M17", "D-STAR", "SSB" }; return n[m >= 0 && m < 10 ? m : 0]; }
static color_t mode_color(int m) { static const color_t c[] = { C_GREEN, C_BLUE, C_PURPLE, C_ORANGE, C_ORANGE, C_TEAL, C_PINK, C_RED, C_CYAN, C_YELLOW }; return c[m >= 0 && m < 10 ? m : 0]; }

static uint8_t lt_day, lt_month, lt_year, lt_dst, time_known;
static char last_name[17];
static uint32_t last_hz;
static uint8_t last_scan, last_dual, last_tx;
static uint32_t last_src, last_tg;	// local date from the GPS (see local_time)

// ---- settings (declared early: other screens read them) ----
typedef struct { const char *name; uint8_t icon; color_t color; uint8_t n; const char *const *values; uint8_t v; } setting_t;
static const char *const v_sq[] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9" };
static const char *const v_step[] = { "2.5k", "5k", "6.25k", "12.5k", "25k" };
static const uint32_t step_hz[] = { 2500, 5000, 6250, 12500, 25000 };
static const char *const v_bw[] = { "Narrow", "Wide" };
static const uint16_t ctcss[] = { 0, 670, 693, 719, 744, 770, 797, 825, 854, 885, 915, 948, 974, 1000, 1035, 1072, 1109,
	1148, 1188, 1230, 1273, 1318, 1365, 1413, 1462, 1500, 1567, 1598, 1622, 1655, 1679, 1713, 1738, 1773, 1799, 1835,
	1862, 1899, 1928, 1966, 1995, 2035, 2065, 2107, 2181, 2257, 2291, 2336, 2418, 2503, 2541 };
static const char *const v_ctcss[] = { "Off", "67.0", "69.3", "71.9", "74.4", "77.0", "79.7", "82.5", "85.4", "88.5",
	"91.5", "94.8", "97.4", "100.0", "103.5", "107.2", "110.9", "114.8", "118.8", "123.0", "127.3", "131.8", "136.5",
	"141.3", "146.2", "150.0", "156.7", "159.8", "162.2", "165.5", "167.9", "171.3", "173.8", "177.3", "179.9",
	"183.5", "186.2", "189.9", "192.8", "196.6", "199.5", "203.5", "206.5", "210.7", "218.1", "225.7", "229.1",
	"233.6", "241.8", "250.3", "254.1" };
static const char *const v_pow[] = { "Low", "Mid", "High" };
static const char *const v_light[] = { "10 s", "30 s", "1 min", "5 min", "Always" };
static const char *const v_onoff[] = { "Off", "On" };
static const char *const v_onrev[] = { "On", "Off" };
static const char *const v_theme[] = { "WaveX", "Night red", "Black/orange", "Light", "Deep sea", "Graphite", "Contrast", "Pink", "Auto", "Green" };	// 1.2: Green (Discord)
static const char *const v_apath[] = { "WIDE1,2", "WIDE2-1", "WIDE2-2", "WIDE1-1", "None" };	// 1.2: the APRS path (GitHub #15)
static const char *const v_led[] = { "Off", "RX / TX", "RX/TX + blink" };	// 1.2: the top LED (GitHub #24)
static const char *const v_alock[] = { "Off", "1 min", "2 min", "5 min", "10 min" };
static const char *const v_pin[] = { "Off", "On" };
static const char *const v_dlevel[] = { "Off", "Auto" };
static const char *const v_scanres[] = { "Carrier", "5 s", "Stop" };
static const char *const v_btrim[] = { "0", "+0.1 V", "+0.2 V", "+0.3 V", "-0.3 V", "-0.2 V", "-0.1 V" };
static const char *const v_sk2[] = { "FM radio", "Flashlight", "Monitor", "Scan", "Call app", "S-meter" };
static const char *const v_trim[] = { "0", "+1 ppm", "+2 ppm", "+3 ppm", "+4 ppm", "+5 ppm", "-5 ppm", "-4 ppm", "-3 ppm", "-2 ppm", "-1 ppm" };
static const char *const v_bright[] = { "100%", "75%", "50%", "25%" };
static const char *const v_dimmode[] = { "Dim", "Dim + signal", "Dark" };
static const char *const v_callch[] = { "441.000", "446.075", "446.500", "433.450" };
static const char *const v_scanall[] = { "This zone", "All zones" };
static const char *const v_sleep[] = { "Off", "15 min", "30 min", "1 hour", "2 hours" };
static const char *const v_track[] = { "Off", "Every 10 s", "Every 30 s", "Every 1 min", "Every 5 min" };
static const char *const v_satalarm[] = { "Off", "5 min before", "10 min before" };
static const char *const v_keyact[] = { "Default", "FM radio", "Flashlight", "Monitor", "Scan", "Call app", "S-meter", "VFO / channel", "Next zone",
	"TX power", "Key lock", "Dual watch", "Text app", "GPS", "Weather", "Find channel" };
static const uint32_t callch_hz[] = { 441000000, 446075000, 446500000, 433450000 };
static const char *const v_apo[] = { "Off", "30 min", "1 h", "2 h", "4 h" };
// Time zones by name, with daylight saving worked out from the date (US and European rules)
// 1.1.3: zones for the rest of the world (GitHub/Discord: no New Zealand), the first 11 as before (saved by number);
// offsets in minutes (India +5:30, Adelaide +9:30, Newfoundland -3:30); daylight saving 3 Australia, 4 New Zealand
static const char *const v_tz[] = { "Hawaii", "Alaska", "Pacific", "Mountain", "Arizona", "Central", "Eastern", "Atlantic", "UTC", "London", "Paris",
	"Athens", "Moscow", "Dubai", "India", "Bangkok", "China", "Perth", "Tokyo", "Adelaide", "Sydney", "Brisbane", "Auckland",
	"Newfoundland", "Brazil", "Azores", "Johannesburg" };
#define NTZ ((int)(sizeof v_tz / sizeof v_tz[0]))
static const int16_t tz_min[] = { -600, -540, -480, -420, -420, -360, -300, -240, 0, 0, 60,
	120, 180, 240, 330, 420, 480, 480, 540, 570, 600, 600, 720, -210, -180, -60, 120 };
static const uint8_t tz_dst[] = { 0, 1, 1, 1, 0, 1, 1, 1, 0, 2, 2, 2, 0, 0, 0, 0, 0, 0, 0, 3, 3, 0, 4, 1, 0, 2, 0 };	// 0 none, 1 US, 2 EU, 3 AU, 4 NZ
static const char *const v_aprsf[] = { "144.390", "144.800", "145.175", "144.575", "144.640", "144.930", "145.570", "145.525" };	// 1.1.3: N. America, Europe, Australia, NZ, Japan, Argentina, Brazil, Thailand
static const uint32_t aprs_hz_of[] = { 144390000, 144800000, 145175000, 144575000, 144640000, 144930000, 145570000, 145525000 };
static const char *const v_cbreg[] = { "US AM", "CEPT FM", "PL AM", "PL FM", "UK FM" };	// 1.1.3: CB receive (US/CEPT in AM, CEPT in FM, Poland, UK 27/81)
static const char *const v_showhide[] = { "On", "Off" };	// (shown / hidden)
static const char *const v_hours[] = { "12 h", "24 h" };
// DCS: the 104 standard codes (octal), normal then inverted: "023N" ... "754I"
static const uint16_t dcs_codes[104] = { 023, 025, 026, 031, 032, 036, 043, 047, 051, 053, 054, 065, 071, 072, 073, 074,
	0114, 0115, 0116, 0122, 0125, 0131, 0132, 0134, 0143, 0145, 0152, 0155, 0156, 0162, 0165, 0172, 0174, 0205, 0212,
	0223, 0225, 0226, 0243, 0244, 0245, 0246, 0251, 0252, 0255, 0261, 0263, 0265, 0266, 0271, 0274, 0306, 0311, 0315,
	0325, 0331, 0332, 0343, 0346, 0351, 0356, 0364, 0365, 0371, 0411, 0412, 0413, 0423, 0431, 0432, 0445, 0446, 0452,
	0454, 0455, 0462, 0464, 0465, 0466, 0503, 0506, 0516, 0523, 0526, 0532, 0546, 0565, 0606, 0612, 0624, 0627, 0631,
	0632, 0654, 0662, 0664, 0703, 0712, 0723, 0731, 0732, 0734, 0743, 0754 };
static char dcs_txt[209][6];
static const char *v_dcs[209];
static void dcs_names(void)
{
	v_dcs[0] = "Off";
	for (int i = 0; i < 208; i++) {
		uint16_t c = dcs_codes[i % 104];
		char *t = dcs_txt[i + 1];
		t[0] = (char)('0' + (c >> 6)); t[1] = (char)('0' + ((c >> 3) & 7)); t[2] = (char)('0' + (c & 7));
		t[3] = i < 104 ? 'N' : 'I'; t[4] = 0;
		v_dcs[i + 1] = t;
	}
}
static const char *const v_offs[] = { "Off", "+600k", "-600k", "+5M", "-5M", "+7.6M", "-7.6M", "+1.6M", "-1.6M", "+3M", "-3M", "+12M", "-12M", "Custom" };
static const int32_t offs_hz[] = { 0, 600000, -600000, 5000000, -5000000, 7600000, -7600000, 1600000, -1600000, 3000000, -3000000, 12000000, -12000000, 0 };
#define OFFS_CUSTOM 13
static int32_t custom_offs(void) { int32_t v; memcpy(&v, &saved.x[126], 4); return v == -1 ? 0 : v; }	// 1.1: a typed offset (x[126..129])
static uint32_t custom_tg(void) { uint32_t v; memcpy(&v, &saved.x[130], 4); return v == 0xFFFFFFFFu ? 0 : v; }	// 1.1: a typed talk group (x[130..133])
static int nument_want;		// 1.1: open the number entry (1 offset, 2 talk group) on the next tick
static const char *const v_tot[] = { "Off", "30 s", "1 min", "2 min", "3 min", "5 min" };
static const uint16_t tot_s[] = { 0, 30, 60, 120, 180, 300 };
static const char *const v_mic[] = { "0", "1", "2", "3", "4", "5", "6", "7" };	// stock's mic levels
static const uint8_t mic_db[] = { 7, 8, 9, 10, 11, 18, 19, 20 };		// their gains (stock's table at 0x030AEB60)
static const char *const v_vox[] = { "Off", "1", "2", "3", "4", "5" };
static const char *const v_trunk[] = { "Off", "All calls", "My group" };
static const char *const v_mdc[] = { "Off", "Start", "End", "Both" };
static const char *const v_mode[] = { "FM", "DMR", "NXDN", "P25", "NXDN96", "dPMR", "YSF", "M17", "D-STAR", "SSB" };
static const char *const v_cc[] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15" };
static const char *const v_ts[] = { "TS 1", "TS 2" };
static const char *const v_tg[] = { "91", "93", "3100", "92", "95", "8", "9", "2", "310", "311", "9990", "9998", "Custom" };
static const uint32_t tg_ids[] = { 91, 93, 3100, 92, 95, 8, 9, 2, 310, 311, 9990, 9998, 0 };
#define TG_CUSTOM 12
#define TG_OF(v) ((v) == TG_CUSTOM ? custom_tg() : tg_ids[(v)])
enum { SET_MODE, SET_SQ, SET_STEP, SET_BW, SET_OFFS, SET_TONE, SET_DCS, SET_CC, SET_TS, SET_TG, SET_POWER, SET_TOT, SET_ROGER, SET_BUSY, SET_MIC,
       SET_LIGHT, SET_GPS, SET_TZ, SET_HOURS, SET_VOX, SET_DECODE, SET_MDC, SET_PERMIT, SET_PORT, SET_TRUNK, SET_ROAM, SET_TEXTBG, SET_BOOTSND, SET_THEME, SET_AUTOLOCK, SET_PIN, SET_DLEVEL, SET_APO, SET_LATCH, SET_CALLCH, SET_SCANRES, SET_SCANBOOT, SET_BTRIM, SET_AUTOOFS, SET_WIDERX, SET_SHAREPOS, SET_SK2, SET_TRIM, SET_BRIGHT, SET_DIM, SET_ENDBEEP,
       SET_SCANALL, SET_PRIOW, SET_SAVER, SET_SLEEP, SET_WXALERT, SET_TRACK, SET_SATALARM, SET_TALIAS, SET_SK1K, SET_SK1L, SET_SK2L, SET_P1L, SET_P2L, SET_WDOG,
       SET_APRSF, SET_CBREG, SET_ZWX, SET_ZOLD, SET_LED, SET_APATH, SET_ABOUT, NSET };	// 1.1.3: the four before About (saved at x[225..228])
static setting_t settings[NSET] = {
	[SET_MODE] = { "Mode", IC_RADIO, C_BLUE, 10, v_mode, 0 },
	[SET_SQ] = { "Squelch", IC_SCOPE, C_BLUE, 10, v_sq, 4 },	// 1.1.3: 4 to start (2 before)
	[SET_STEP] = { "Step", IC_DUAL, C_GREEN, 5, v_step, 3 },
	[SET_BW] = { "Width", IC_SCOPE, C_TEAL, 2, v_bw, 1 },
	[SET_OFFS] = { "Offset", IC_REPEAT, C_ORANGE, 14, v_offs, 0 },
	[SET_TONE] = { "CTCSS", IC_FM, C_PINK, 51, v_ctcss, 0 },
	[SET_DCS] = { "DCS", IC_FM, C_PURPLE, 209, 0, 0 },
	[SET_CC] = { "Color code", IC_P25, C_BLUE, 16, v_cc, 1 },
	[SET_TS] = { "Timeslot", IC_DUAL, C_TEAL, 2, v_ts, 0 },
	[SET_TG] = { "Talkgroup", IC_CONTACTS, C_GREEN, 13, v_tg, 0 },
	[SET_POWER] = { "TX power", IC_REPEAT, C_RED, 3, v_pow, 0 },
	[SET_TOT] = { "TX limit", IC_RECENT, C_RED, 6, v_tot, 0 },
	[SET_ROGER] = { "Roger", IC_CHAT, C_GREEN, 2, v_onoff, 0 },
	[SET_BUSY] = { "Busy lock", IC_RADIO, C_ORANGE, 2, v_onoff, 0 },
	[SET_MIC] = { "Mic", IC_CONTACTS, C_BLUE, 8, v_mic, 3 },
	[SET_LIGHT] = { "Backlight", IC_WEATHER, C_PURPLE, 5, v_light, 1 },
	[SET_GPS] = { "GPS", IC_GPS, C_BLUE, 2, v_onoff, 1 },
	[SET_TZ] = { "Time zone", IC_RECENT, C_ORANGE, NTZ, v_tz, 2 },
	[SET_HOURS] = { "Clock", IC_RECENT, C_TEAL, 2, v_hours, 0 },
	[SET_VOX] = { "VOX", IC_CONTACTS, C_GREEN, 6, v_vox, 0 },
	[SET_DECODE] = { "Decoders", IC_PAGER, C_PURPLE, 2, v_onoff, 0 },
	[SET_THEME] = { "Theme", IC_SETTINGS, C_PURPLE, 10, v_theme, 0 },
	[SET_AUTOLOCK] = { "Auto lock", IC_TOOLS, C_ORANGE, 5, v_alock, 0 },
	[SET_PIN] = { "Power-on PIN", IC_TOOLS, C_RED, 2, v_pin, 0 },
	[SET_DLEVEL] = { "Digital level", IC_P25, C_BLUE, 2, v_dlevel, 0 },
	[SET_APO] = { "Auto off", IC_RECENT, C_GRAY, 5, v_apo, 0 },
	[SET_LATCH] = { "PTT latch", IC_RADIO, C_RED, 2, v_onoff, 0 },
	[SET_SCANRES] = { "Resume", IC_SCAN, C_RED, 3, v_scanres, 0 },
	[SET_SCANBOOT] = { "Scan at start", IC_SCAN, C_ORANGE, 2, v_onoff, 0 },
	[SET_BTRIM] = { "Battery trim", IC_TOOLS, C_GREEN, 7, v_btrim, 0 },
	[SET_ENDBEEP] = { "End beep", IC_FM, C_GREEN, 2, v_onoff, 0 },
	[SET_BRIGHT] = { "Brightness", IC_WEATHER, C_ORANGE, 4, v_bright, 0 },
	[SET_DIM] = { "When idle", IC_WEATHER, C_GRAY, 3, v_dimmode, 0 },
	[SET_SK2] = { "SK2 key", IC_RADIO, C_BLUE, 6, v_sk2, 0 },
	[SET_SCANALL] = { "Scan", IC_SCAN, C_RED, 2, v_scanall, 0 },
	[SET_PRIOW] = { "Priority ch.", IC_SCAN, C_ORANGE, 2, v_onoff, 0 },
	[SET_SAVER] = { "Battery saver", IC_TOOLS, C_GREEN, 2, v_onoff, 0 },
	[SET_SLEEP] = { "Sleep timer", IC_RECENT, C_PURPLE, 5, v_sleep, 0 },
	[SET_WDOG] = { "Watchdog", IC_TOOLS, C_RED, 2, v_onoff, 0 },
	[SET_WXALERT] = { "Weather alert", IC_WEATHER, C_ORANGE, 2, v_onoff, 0 },
	[SET_TRACK] = { "GPS track", IC_GPS, C_BLUE, 5, v_track, 0 },
	[SET_SATALARM] = { "Pass alarm", IC_SAT, C_ORANGE, 3, v_satalarm, 0 },
	[SET_TALIAS] = { "Send alias", IC_CONTACTS, C_GREEN, 2, v_onoff, 0 },
	[SET_SK1K] = { "SK1 key", IC_RADIO, C_BLUE, 16, v_keyact, 0 },
	[SET_SK1L] = { "SK1 hold", IC_RADIO, C_TEAL, 16, v_keyact, 0 },
	[SET_SK2L] = { "SK2 hold", IC_RADIO, C_TEAL, 16, v_keyact, 0 },
	[SET_P1L] = { "P1 hold", IC_RADIO, C_PURPLE, 16, v_keyact, 0 },
	[SET_P2L] = { "P2 hold", IC_RADIO, C_PURPLE, 16, v_keyact, 0 },
	[SET_TRIM] = { "Freq trim", IC_SCOPE, C_TEAL, 11, v_trim, 0 },
	[SET_SHAREPOS] = { "Share GPS", IC_GPS, C_GREEN, 2, v_onoff, 0 },
	[SET_WIDERX] = { "Wide receive", IC_SCOPE, C_PURPLE, 2, v_onoff, 0 },
	[SET_AUTOOFS] = { "Auto offset", IC_REPEAT, C_ORANGE, 2, v_onoff, 0 },
	[SET_CALLCH] = { "Call freq", IC_PHONE, C_GREEN, 4, v_callch, 0 },
	[SET_BOOTSND] = { "Start-up sound", IC_FM, C_PINK, 2, v_onrev, 0 },	// (kept as 0 = On: a new setting reads 0)
	[SET_TEXTBG] = { "Text alerts", IC_CHAT, C_PURPLE, 2, v_onoff, 0 },
	[SET_MDC] = { "MDC ID", IC_CHAT, C_ORANGE, 4, v_mdc, 0 },
	[SET_PERMIT] = { "Talk tone", IC_FM, C_TEAL, 2, v_onoff, 0 },
	[SET_PORT] = { "Cable", IC_RADIO, C_BLUE, PORT_N, port_names, 0 },
	[SET_TRUNK] = { "Trunking", IC_REPEAT, C_ORANGE, 3, v_trunk, 0 },
	[SET_ROAM] = { "Roaming", IC_REPEAT, C_TEAL, 2, v_onoff, 0 },
	[SET_APRSF] = { "APRS", IC_APRS, C_GREEN, 8, v_aprsf, 0 },
	[SET_CBREG] = { "CB band", IC_RADIO, C_ORANGE, 5, v_cbreg, 0 },
	[SET_ZWX] = { "WaveX zone", IC_ZONES, C_TEAL, 2, v_showhide, 0 },
	[SET_ZOLD] = { "Old zones", IC_ZONES, C_GRAY, 2, v_showhide, 0 },
	[SET_LED] = { "LED", IC_WEATHER, C_GREEN, 3, v_led, 1 },
	[SET_APATH] = { "APRS path", IC_APRS, C_GREEN, 5, v_apath, 0 },
	[SET_ABOUT] = { "About", IC_RADIO, C_GRAY, 0, 0, 0 },
};
static void toast(const char *s);
static int restoring;
static uint8_t *slot(int i) { return i < 19 ? &saved.v[i] : i < 28 ? &saved.x[32 + i] : i < 40 ? &saved.x[160 + i] : &saved.x[165 + i]; }	// (x[200..204]: the PIN)	// where row i is kept (x[64..121] are taken)
static void analog_apply(void)
{
	radio_set_analog(settings[SET_DECODE].v, settings[SET_MDC].v, (uint16_t)(saved.x[0] << 8 | saved.x[1]),
			 settings[SET_VOX].v, settings[SET_PERMIT].v);
}
static void sleep11_set(int v);
static void settings_apply(int i)	// a row's value to the radio, and kept for the next power-on
{
	uint8_t v = settings[i].v;
	switch (i) {
	case SET_SQ: rv.sq = v; break;
	case SET_APRSF: radio_set_aprs_hz(aprs_hz_of[v < 8 ? v : 0]); break;	// 1.1.3
	case SET_APATH: aprs_set_path(v); break;	// 1.2
	case SET_CBREG: rf_cb_fm(v == 1 || v == 3); break;
	case SET_ZOLD: radio_codeplug_hide(v); break;
	case SET_STEP: radio_set_step(step_hz[v]); break;
	case SET_BW: radio_set_wide(v); break;
	case SET_OFFS: radio_set_offset(v == OFFS_CUSTOM ? custom_offs() : offs_hz[v]); if (v == OFFS_CUSTOM && !restoring) nument_want = 1; break;
	case SET_SCANRES: radio_scan_mode(v); break;
	case SET_SCANALL: radio_set_scan_all(v); break;
	case SET_PRIOW: radio_set_prio_watch(v); break;
	case SET_SAVER: radio_set_saver(v); break;
	case SET_WXALERT: radio_set_wxalert(v); break;
	case SET_TRACK: { static const uint16_t ev[] = { 0, 10, 30, 60, 300 }; track_set(ev[v % 5]); break; }
	case SET_TALIAS: dmr_set_alias(v ? saved.call : ""); break;
	case SET_SLEEP: sleep11_set(v); break;
	case SET_WDOG: if (!restoring) { if (v) wd_start(); else wd_stop(); } break;
	case SET_BRIGHT: case SET_DIM: { static const uint8_t lv[] = { 100, 75, 50, 25 }; backlight_set(lv[settings[SET_BRIGHT].v % 4], 6, settings[SET_DIM].v == 2); backlight(1); break; }
	case SET_TRIM: { static const int8_t pp[] = { 0, 1, 2, 3, 4, 5, -5, -4, -3, -2, -1 }; rf_trim_ppm(pp[v % 11]); break; }
	case SET_WIDERX: rf_wide_rx(v); if (!restoring && v) toast("Up to 1300 MHz, receive only"); break;
	case SET_TONE: if (v || !settings[SET_DCS].v) radio_set_tone(ctcss[v]); break;
	case SET_DCS:
		if (v) radio_set_tone((uint16_t)(0x8000 | (v > 104 ? 0x4000 : 0) | dcs_codes[(v - 1) % 104]));
		else if (!settings[SET_TONE].v) radio_set_tone(0);
		break;
	case SET_MODE: case SET_CC: case SET_TS: case SET_TG:
		if (i == SET_TG && v == TG_CUSTOM && !restoring) nument_want = 2;
		if (!restoring || i == SET_TG)
			radio_set_dmr(settings[SET_MODE].v, settings[SET_CC].v, settings[SET_TS].v + 1, TG_OF(settings[SET_TG].v));
		// Mode is the VFO's: on a memory channel (which has its own mode) it moves to the VFO on that frequency
		if (!restoring && i == SET_MODE && !radio_is_vfo() && rf.hz) {
			radio_vfo(rf.hz);
			toast("VFO on this frequency");
		}
		break;
	case SET_POWER: radio_set_power(v); break;
	case SET_TOT: radio_set_tot(tot_s[v]); break;
	case SET_ROGER: radio_set_roger(v); break;
	case SET_BUSY: radio_set_busylock(v); break;
	case SET_MIC: c7_mic_gain(mic_db[v]); break;
	case SET_GPS: gps_power(v); break;
	case SET_ROAM: saved.x[113] = v; settings_dirty(); break;
	case SET_TRUNK:
		if (restoring) { settings[i].v = 0; break; }	// never on by itself at power-on: the channel decides
		{
			uint32_t tg = rv.mode == 2 ? radio_p25_tg() : (rv.mode == 3 || rv.mode == 4) ? (saved.nxdn_tg ? saved.nxdn_tg : 1) : rv.tg;
			radio_trunk_filter(v == 2 ? (uint16_t)tg : 0);
			if (!radio_trunk(v > 0)) { settings[i].v = 0; toast("Trunking: tune a DMR, NXDN or P25 control channel"); }
			else toast(v ? "Trunking: following calls from this control channel" : "Trunking off");
		}
		break;
	case SET_PORT: port_set_mode(v); if (!restoring) toast(v == PORT_HOTSPOT ? "Hotspot: start MMDVMHost / Pi-Star on the cable" : v == PORT_KISS ? "KISS TNC: APRS heard goes to the PC" : v == PORT_CAT ? "CAT on: hamlib model 2014" : v == PORT_NMEA ? "GPS sentences out of the cable" : "PC link: the WaveX PC page can connect"); break;
	case SET_VOX: case SET_DECODE: case SET_MDC: case SET_PERMIT: analog_apply(); break;
	case SET_THEME: gfx_theme(v == 8 ? (rv.hour >= 7 && rv.hour < 19 ? 3 : 0) : v == 9 ? 8 : v); if (!restoring) theme_redraw = 1; break;	// Auto: Light by day, WaveX at night	// the whole screen in the new colours
	case SET_DLEVEL: voice_agc(v); break;
	case SET_PIN: if (v && !restoring) { pin_new = 1; pin_n = 0; screen = S_PIN; pin_draw(); return; } break;	// a new PIN first
	}
	if (settings[i].n) { *slot(i) = v; if (!restoring) settings_dirty(); }
}
static void settings_restore(void)	// at power-on: the saved values (if any) to every row
{
	dcs_names();
	settings[SET_DCS].values = v_dcs;
	if (saved.v[0] != 0xFF)
		for (int i = 0; i < NSET; i++) if (settings[i].n && *slot(i) < settings[i].n) settings[i].v = *slot(i);
	settings[SET_SLEEP].v = 0;			// the sleep timer starts off at every power-on
	// 1.1.3: squelch 4 is the start now (2 before, and the level counts from this radio's quiet reading since 1.1.3):
	// a radio still on the old start moves up once (x[254] 1: done)
	if (saved.v[0] != 0xFF && saved.x[254] < 1) { if (settings[SET_SQ].v == 2) settings[SET_SQ].v = 4; saved.x[254] = 1; *slot(SET_SQ) = settings[SET_SQ].v; settings_dirty(); }
	restoring = 1;
	for (int i = 0; i < NSET; i++) if (i != SET_GPS) settings_apply(i);
	restoring = 0;
}
int ui_wake_on_signal(void) { return settings[SET_DIM].v == 1; }
int ui_led_mode(void) { return settings[SET_LED].v; }	// 1.2: 0 off, 1 receive green / transmit red, 2 and a blink every 5 s while the screen is dim
uint32_t ui_backlight_ms(void) { static const uint32_t ms[] = { 10000, 30000, 60000, 300000, 0 }; return ms[settings[SET_LIGHT].v]; }
int ui_watchdog_on(void) { return settings[SET_WDOG].v; }
uint32_t ui_apo_ms(void) { static const uint32_t a[] = { 0, 1800000, 3600000, 7200000, 14400000 }; return a[settings[SET_APO].v % 5]; }
int ui_batt_trim_mv(void) { static const int16_t t[] = { 0, 100, 200, 300, -300, -200, -100 }; return t[settings[SET_BTRIM].v % 7]; }
int ui_boot_sound(void) { return settings[SET_BOOTSND].v == 0; }
int ui_gps_on(void) { return settings[SET_GPS].v; }

// ---- status bar: time left; GPS, signal bars and battery right ----
static void time_text(char *t)
{
	static const char none[] = "--:--";	// no time from the GPS yet: don't show a made-up one
	if (!time_known) { strcpy(t, none); return; }
	int h = rv.hour;
	if (!settings[SET_HOURS].v) h = h % 12 ? h % 12 : 12;
	char *p = put_u(t, (uint32_t)h, 1, ' ');
	*p++ = ':';
	put_u(p, rv.minute, 2, '0');
}

static int key_lock, raw_key, lock_fired;	// hold Back on the home screen for 1.5 s: the keys lock (PTT still works)
static void status_bar(void)
{
	char t[8];
	time_text(t);
	gfx_fill(0, 0, SAFE_W, 22, C_BG);
	gfx_text(&f_med, 10, 0, t, C_TEXT, C_BG);
	if (key_lock) gfx_text(&f_tiny, 74, 4, "LOCKED", C_ORANGE, C_BG);
	if (ui_gps_on())	// a small pin: green with a fix
		gfx_icon(134, 3, icons_small[IC_GPS], ICON_SMALL, gps.fix ? C_GREEN : C_DIM, C_BG);
	for (int i = 0; i < 4; i++)
		gfx_round(156 + i * 6, 15 - i * 3, 4, 4 + i * 3, 1, rv.level > i * 3 ? C_TEXT : C_SEP, C_BG);
	int bx = 184, by = 5;
	gfx_round(bx, by, 26, 13, 4, C_DIM, C_BG);
	gfx_round(bx + 1, by + 1, 24, 11, 3, C_BG, C_DIM);
	gfx_fill(bx + 26, by + 4, 2, 5, C_DIM);
	if (!rv.battery_mv) return;		// no reading yet: an empty outline
	int w = rv.battery * 20 / 100;
	gfx_round(bx + 3, by + 3, w < 3 ? 3 : w, 7, 2, rv.battery > 20 ? C_TEXT : C_RED, C_BG);
}

static void toast_c(const char *s, color_t c)	// a toast in a colour (the mode button: the mode's own)
{
	int w = gfx_text_w(&f_med, s) + 28;
	if (screen == S_HOME) {			// home: the message takes the place of the GPS card for a moment
		gfx_round(4, 274, 212, 32, 12, c, C_BG);
		gfx_text_c(gfx_text_w(&f_med, s) > 196 ? &f_small : &f_med, SAFE_W / 2, gfx_text_w(&f_med, s) > 196 ? 280 : 278, s, c == C_GROUP ? C_TEXT : C_WHITE, c);
		toast_ms = 1500;
		return;
	}
	// elsewhere: over the hint line at the bottom, below the lists and cards
	const font_t *f = w > SAFE_W - 8 ? &f_small : &f_med;
	if (f == &f_small) w = gfx_text_w(f, s) + 24;
	if (w > SAFE_W) w = SAFE_W;
	gfx_round(SAFE_W / 2 - w / 2, 277, w, 30, 15, c, C_BG);
	gfx_text_c(f, SAFE_W / 2, f == &f_med ? 280 : 283, s, c == C_GROUP ? C_TEXT : C_WHITE, c);
	toast_ms = 1500;
}
static void toast(const char *s) { toast_c(s, C_GROUP); }
void ui_toast(const char *s) { toast(s); }

// ---- pills: home_pills (1.1.3: the row fits itself to the card) ----

// ---- home ----
#define CARD_X	4
#define CARD_W	212
#define HOME_Y	28
#define NAME_Y	(HOME_Y + 8)
#define FREQ_Y	(HOME_Y + 30)
#define CHIP_Y	(HOME_Y + 86)
#define METER_Y	(HOME_Y + 124)
#define INFO_Y	(HOME_Y + 142)
#define CARD_H	166
#define B_Y	(HOME_Y + CARD_H + 8)
#define G_Y	(B_Y + 72)

static void home_name(void)
{
	gfx_fill(14, NAME_Y, 180, 22, C_CARD);
	char t[24];
	if (rv.dual == 2) { char *p = put_s(t, "B: "); put_s(p, rv.b_name); }
	else if (fm_on) put_s(t, "FM RADIO ON");
	else put_s(t, rv.tx ? (rv.vox ? "VOX TX" : "TX") : rv.ch ? rv.name : "VFO");	// 1.2: VOX says it keyed (Discord)
	gfx_text(&f_med, 14, NAME_Y, t, rv.tx ? C_RED : rv.dual == 2 ? C_ORANGE : fm_on ? C_PINK : C_TEXT, C_CARD);
	gfx_round(194, NAME_Y + 5, 12, 12, 6, rv.tx ? C_RED : rv.rx ? C_GREEN : C_CARD, C_CARD);
}

static void home_freq(void)
{
	char t[16];
	if (chn_entry[0]) {		// 1.1.3: typing a channel number: "CH" small, the digits big (the frequency font is digits only)
		gfx_fill(10, FREQ_Y, 206, 46, C_CARD);
		gfx_text(&f_small, 12, FREQ_Y + 19, "CH", C_DIM, C_CARD);
		int x = gfx_text(&f_freq, 44, FREQ_Y, chn_entry, C_CYAN, C_CARD);
		gfx_text(&f_tiny, x + 8, FREQ_Y + 24, "OK: go  *: MHz", C_DIM, C_CARD);
		return;
	} else if (entry[0]) {		// typing: "146.5--" with dashes for the digits still to come
		char *p = t;
		int n = (int)strlen(entry);
		for (int i = 0; i < 7; i++) { if (i == (entry_big ? 4 : 3)) *p++ = '.'; *p++ = i < n ? entry[i] : '-'; }
		*p = 0;
	} else put_freq(t, rv.tx ? rv.tx_hz : rv.dual == 2 ? rv.b_hz : rv.hz, 4);
	gfx_fill(10, FREQ_Y, 206, 46, C_CARD);
	int x = gfx_text(&f_freq, 12, FREQ_Y, t, rv.tx ? C_RED : entry[0] ? C_CYAN : C_TEXT, C_CARD);
	if (x + 5 + gfx_text_w(&f_small, "MHz") <= 214) gfx_text(&f_small, x + 5, FREQ_Y + 19, "MHz", C_DIM, C_CARD);	// (typing: the dashes are wide)
}

static int side_b_now(void) { return saved.x[150] == 1; }	// 1.1.2: side B in use (A/B, see ab_swap)
// 1.1.3: the row fits the card whatever it shows (B, SCAN, MON, NXDN96, D-STAR...): the roomiest layout that fits,
// then less padding, the mode in the small font, every pill in it, tighter still, and last short names (NX96, DSTAR,
// SQ4). In test1 NXDN96 and D-STAR ran off the card's edge
static const char *mode_brief(const char *s) { return !strcmp(s, "NXDN96") ? "NX96" : !strcmp(s, "D-STAR") ? "DSTAR" : s; }
static int pill_w(const font_t *f, const char *s, int pad) { int w = gfx_text_w(f, s) + 2 * pad; return w < 28 ? 28 : w; }
static int pill_at(int x, const char *s, color_t c, const font_t *f, int pad)
{
	int w = pill_w(f, s, pad);
	gfx_round(x, CHIP_Y, w, 28, 14, c, C_CARD);
	gfx_text(f, x + (w - gfx_text_w(f, s)) / 2, CHIP_Y + (f == &f_pill ? 4 : 5), s, C_WHITE, c);
	return x + w;
}
static void home_pills(void)
{
	char ch[8], sq[8], sq2[8], *p;
	gfx_fill(10, CHIP_Y, 204, 28, C_CARD);
	// 1.1.3: the side in use always shows, in a red pill of its own ("A" from the start, not "CH" until * was used)
	if (rv.scan) put_s(ch, "SCAN");
	else if (rv.ch) put_u(ch, rv.ch, 3, '0'); else put_s(ch, "VFO");
	if (radio_monitoring()) { put_s(sq, "MON"); put_s(sq2, "MON"); }
	else { p = put_s(sq, "SQ "); put_u(p, (uint32_t)radio_sq_now(), 1, '0'); p = put_s(sq2, "SQ"); put_u(p, (uint32_t)radio_sq_now(), 1, '0'); }	// the channel's own squelch
	const char *lab[4] = { side_b_now() ? "B" : "A", ch, sq, rv.am ? "AM" : mode_name(rv.mode) };
	const color_t col[4] = { C_RED, rv.scan ? C_RED : C_BLUE, C_ORANGE, rv.am ? C_YELLOW : mode_color(rv.mode) };
	static const struct { uint8_t small, mode_small, pad, gap, brief; } lay[] = {
		{ 0, 0, 8, 5, 0 }, { 0, 0, 6, 4, 0 }, { 0, 1, 6, 4, 0 }, { 1, 1, 5, 4, 0 }, { 1, 1, 4, 3, 0 }, { 1, 1, 4, 3, 1 } };
	enum { NLAY = sizeof lay / sizeof lay[0], RIGHT = 210 };
	int k = 0;
	const char *t[4];
	for (; k < NLAY; k++) {
		t[0] = lab[0]; t[1] = lab[1]; t[2] = lay[k].brief ? sq2 : lab[2]; t[3] = lay[k].brief ? mode_brief(lab[3]) : lab[3];
		int x = 12;
		for (int i = 0; i < 4; i++) x += pill_w(lay[k].small || (i == 3 && lay[k].mode_small) ? &f_small : &f_pill, t[i], lay[k].pad) + (i < 3 ? lay[k].gap : 0);
		if (x <= RIGHT) break;
	}
	if (k == NLAY) k = NLAY - 1;
	int x = 12;
	for (int i = 0; i < 4; i++) x = pill_at(x, t[i], col[i], lay[k].small || (i == 3 && lay[k].mode_small) ? &f_small : &f_pill, lay[k].pad) + lay[k].gap;
	const font_t *fd = lay[k].small ? &f_small : &f_pill;
	if (rv.dual && x + pill_w(fd, "DW", lay[k].pad) <= RIGHT) pill_at(x, "DW", C_TEAL, fd, lay[k].pad);
}

static void home_meter(void)
{
	int lv = rv.tx ? 4 + 4 * settings[SET_POWER].v : rv.level;	// transmitting: the power level in red
	for (int i = 0; i < 12; i++) {
		color_t c = i >= lv ? C_SEP : rv.tx ? C_RED : i < 8 ? C_GREEN : i < 11 ? C_ORANGE : C_RED;
		gfx_round(12 + i * 16, METER_Y, 13, 12, 3, c, C_CARD);
	}
}

static void home_info(void)
{
	char t[24], *p;
	gfx_fill(10, INFO_Y, 204, 18, C_CARD);
	int s = rv.level > 9 ? 9 : rv.level;
	if (rv.tx) { p = put_s(t, "TX "); p = put_s(p, v_pow[settings[SET_POWER].v]); p = put_s(p, "  "); p = put_u(p, radio_tx_seconds(), 1, ' '); put_s(p, " s"); }
	else {
		p = put_s(t, "S"); p = put_u(p, (uint32_t)s, 1, '0');
		if (rv.level > 9) { p = put_s(p, "+"); put_u(p, (uint32_t)(rv.level - 9) * 10, 2, '0'); }
	}
	gfx_text(&f_small, 14, INFO_Y, t, C_DIM, C_CARD);
	p = t;
	if (rv.mode == 1) { p = put_s(p, "TS"); p = put_u(p, rv.ts, 1, '0'); p = put_s(p, " CC"); put_u(p, rv.cc, 1, '0'); }
	else if (rv.mode == 2) { static const char hx[] = "0123456789ABCDEF"; p = put_s(p, "NAC ");
		*p++ = hx[(rv.nac >> 8) & 15]; *p++ = hx[(rv.nac >> 4) & 15]; *p++ = hx[rv.nac & 15]; *p = 0; }
	else if (rv.am) put_s(p, rv.hz < 30000000 ? "AM  CB, RX only" : "AM air band");
	else if (rv.mode == 3) put_s(p, "NXDN 4800");
	else if (rv.mode == 4) put_s(p, "NXDN 9600");
	else if (rv.mode == 5) put_s(p, "dPMR 4800");
	else if (rv.mode == 6) { p = put_s(p, "YSF  DG-ID "); put_u(p, ysf.dgid, 1, ' '); }
	else if (rv.mode == 7) put_s(p, "M17 4800");
	else if (rv.mode == 8) put_s(p, "D-STAR DV");
	else if (rv.mode == 9) put_s(p, "SSB  RX only");
	else {
		p = put_s(p, rv.wide ? "FM W" : "FM N");
		if (!rv.tx_hz) p = put_s(p, "  RX only"); else if (rv.tx_hz != rv.hz) p = put_s(p, rv.tx_hz > rv.hz ? " +" : " -");
		uint16_t tn = rv.tone;
		if (tn & 0x8000) { p = put_s(p, "  D"); *p++ = (char)('0' + ((tn >> 6) & 7)); *p++ = (char)('0' + ((tn >> 3) & 7)); *p++ = (char)('0' + (tn & 7)); *p++ = tn & 0x4000 ? 'I' : 'N'; *p = 0; }
		else if (tn) { p = put_s(p, "  T"); p = put_fix(p, tn, 1); }
	}
	gfx_text_r(&f_small, 206, INFO_Y, t, C_DIM, C_CARD);
}

// Well-known talkgroups (Brandmeister and common local numbers)
static const struct { uint32_t id; const char *name; } tgs[] = {
	{ 91, "Worldwide" }, { 93, "N. America" }, { 3100, "USA" }, { 92, "Europe" }, { 95, "Asia-Pacific" },
	{ 8, "Regional" }, { 9, "Local" }, { 2, "Cluster" }, { 310, "TAC 310" }, { 311, "TAC 311" },
	{ 3181, "New England" }, { 9990, "Parrot" }, { 9998, "Echo" }, { 31000, "USA bridge" },
};
#define NTGS ((int)(sizeof tgs / sizeof tgs[0]))
// The country of a DMR ID, from its first three digits (7-digit IDs; the radio ID plan follows the phone country
// codes): shown with the caller when there is no name. A short list of the ones heard most
// A DMR caller as text: callsign and name from the ID database when loaded, else the ID and country; then how far
// and which way, when their position has been heard (GPS Info / LRRP) and ours is known
static uint32_t miles10(int32_t la, int32_t lo);
static const char *dmr_country(uint32_t id);
static int iddb_has(uint32_t id) { char c[8], n[16]; return iddb_count() && iddb_find(id, c, n); }
static char *put_caller(char *p, uint32_t id, int with_where)
{
	char call[8], name[16];
	if (iddb_find(id, call, name)) { p = put_s(p, call); if (name[0]) { p = put_s(p, " "); p = put_s(p, name); } }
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
static const char *dmr_country(uint32_t id)
{
	if (id < 1000000 || id > 9999999) return 0;
	int p = (int)(id / 10000);
	static const struct { uint16_t lo, hi; const char *n; } c[] = {
		{310,319,"USA"},{302,302,"Canada"},{334,334,"Mexico"},{234,235,"UK"},{262,265,"Germany"},{208,208,"France"},
		{214,214,"Spain"},{222,222,"Italy"},{204,204,"Netherlands"},{206,206,"Belgium"},{228,228,"Switzerland"},
		{232,232,"Austria"},{240,240,"Sweden"},{242,242,"Norway"},{238,238,"Denmark"},{244,244,"Finland"},
		{260,260,"Poland"},{268,268,"Portugal"},{272,272,"Ireland"},{505,505,"Australia"},{530,530,"New Zealand"},
		{440,441,"Japan"},{450,450,"Korea"},{460,460,"China"},{466,466,"Taiwan"},{454,454,"Hong Kong"},
		{724,724,"Brazil"},{722,722,"Argentina"},{730,730,"Chile"},{732,732,"Colombia"},{655,655,"S. Africa"},
		{250,250,"Russia"},{255,255,"Ukraine"},{226,226,"Romania"},{216,216,"Hungary"},{230,230,"Czechia"},
		{202,202,"Greece"},{286,286,"Turkey"},{425,425,"Israel"},{404,406,"India"},{525,525,"Singapore"},
		{502,502,"Malaysia"},{515,515,"Philippines"},{520,520,"Thailand"},{510,510,"Indonesia"} };
	for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) if (p >= c[i].lo && p <= c[i].hi) return c[i].n;
	return 0;
}
static const char *tg_name(uint32_t id) { for (int i = 0; i < NTGS; i++) if (tgs[i].id == id) return tgs[i].name; return 0; }

// text that must stay inside a card: a smaller font first (medium -> small), then cut with ".." at the right edge
static int text_fit(const font_t *f, int x, int y, const char *s, color_t fg, color_t bg, int right)
{
	char t[64];
	if (f == &f_med && x + gfx_text_w(f, s) > right) { f = &f_small; y += 3; }
	int n = (int)strlen(s); if (n > 60) n = 60;
	memcpy(t, s, (size_t)n); t[n] = 0;
	if (x + gfx_text_w(f, t) > right) {
		while (n > 0 && x + gfx_text_w(f, t) + gfx_text_w(f, "..") > right) t[--n] = 0;
		while (n > 0 && t[n - 1] == ' ') t[--n] = 0;
		t[n] = '.'; t[n + 1] = '.'; t[n + 2] = 0;
	}
	return gfx_text(f, x, y, t, fg, bg);
}

static void home_side_b(void)
{
	char t[32], *p;
	gfx_round(CARD_X, B_Y, CARD_W, 66, 14, C_CARD, C_BG);
	if (rv.mode == 2) {				// P25: the call from the link control (the vocoder is built in)
		static const char hx[] = "0123456789ABCDEF";
		p = put_s(t, rv.rx ? "P25 CALL   NAC " : "P25   NAC ");
		for (int i = 8; i >= 0; i -= 4) *p++ = hx[(p25.nac >> i) & 15];
		*p = 0;
		text_fit(&f_small, 14, B_Y + 6, t, rv.rx ? C_GREEN : C_DIM, C_CARD, 206);
		if (!p25.lc_ok) put_s(t, rv.rx ? "Voice" : "Listening");
		else if (p25.group) { p = put_s(t, "TG "); put_u(p, p25.tg, 1, ' '); }
		else { p = put_s(t, "Private "); put_u(p, p25.dst, 1, ' '); }
		text_fit(&f_med, 14, B_Y + 24, t, rv.rx ? C_CYAN : C_TEXT, C_CARD, 206);
		if (p25.es_ok && p25.alg != 0x80) { p = put_s(t, "Encrypted, algorithm "); *p++ = hx[p25.alg >> 4]; *p++ = hx[p25.alg & 15]; *p = 0; }
		else if (p25.lc_ok && p25.src) { p = put_s(t, "From "); put_u(p, p25.src, 1, ' '); }
		else put_s(t, "P25 app: calls and details");
		text_fit(&f_small, 14, B_Y + 46, t, p25.es_ok && p25.alg != 0x80 ? C_ORANGE : rv.rx ? C_TEXT : C_DIM, C_CARD, 206);
	} else if (rv.mode == 6) {			// YSF: callsigns from the header / DN data channel
		text_fit(&f_small, 14, B_Y + 6, rv.rx ? (ysf.dt == 3 ? "YSF CALL  VW" : "YSF CALL  DN") : "YSF", rv.rx ? C_GREEN : C_DIM, C_CARD, 206);
		text_fit(&f_med, 14, B_Y + 24, ysf.src[0] ? ysf.src : rv.rx ? "Voice" : "Listening", rv.rx ? C_CYAN : C_TEXT, C_CARD, 206);
		if (ysf.dst[0]) { p = put_s(t, "To "); put_s(p, ysf.dst); } else if (!codec_ready()) put_s(t, "DN needs the voice codec"); else put_s(t, "DN and VW voice");
		text_fit(&f_small, 14, B_Y + 46, t, rv.rx ? C_TEXT : C_DIM, C_CARD, 206);
	} else if (rv.mode == 7) {			// M17: callsigns from the LSF (by the LICH)
		p = put_s(t, rv.rx ? "M17 CALL   CAN " : "M17   CAN "); put_u(p, m17.can, 1, ' ');
		text_fit(&f_small, 14, B_Y + 6, t, rv.rx ? C_GREEN : C_DIM, C_CARD, 206);
		text_fit(&f_med, 14, B_Y + 24, m17.src[0] ? m17.src : rv.rx ? "Voice" : "Listening", rv.rx ? C_CYAN : C_TEXT, C_CARD, 206);
		if (m17.dst[0]) { p = put_s(t, "To "); put_s(p, m17.dst); } else { p = put_s(t, "Codec 2, my call "); put_s(p, saved.call[0] ? saved.call : "not set"); }
		text_fit(&f_small, 14, B_Y + 46, t, rv.rx ? C_TEXT : C_DIM, C_CARD, 206);
	} else if (rv.mode == 8) {			// D-STAR: MY / UR from the slow data, the text message
		text_fit(&f_small, 14, B_Y + 6, rv.rx ? "D-STAR CALL" : "D-STAR", rv.rx ? C_GREEN : C_DIM, C_CARD, 206);
		text_fit(&f_med, 14, B_Y + 24, dstar.my[0] ? dstar.my : rv.rx ? "Voice" : "Listening", rv.rx ? C_CYAN : C_TEXT, C_CARD, 206);
		if (dstar.text[0]) put_s(t, dstar.text); else if (dstar.ur[0]) { p = put_s(t, "UR "); put_s(p, dstar.ur); } else { p = put_s(t, "My call "); put_s(p, saved.call[0] ? saved.call : "not set"); }
		text_fit(&f_small, 14, B_Y + 46, t, rv.rx ? C_TEXT : C_DIM, C_CARD, 206);
	} else if (rv.mode == 5) {			// dPMR (receive only): the caller's ID from the header
		text_fit(&f_small, 14, B_Y + 6, rv.rx ? "dPMR CALL" : "dPMR", rv.rx ? C_GREEN : C_DIM, C_CARD, 206);
		if (dpmr.id) { p = put_s(t, "From "); put_u(p, dpmr.id, 1, ' '); } else put_s(t, rv.rx ? "Voice" : "Listening");
		text_fit(&f_med, 14, B_Y + 24, t, rv.rx ? C_CYAN : C_TEXT, C_CARD, 206);
		text_fit(&f_small, 14, B_Y + 46, codec_ready() ? "Receive only" : "No voice codec installed", C_DIM, C_CARD, 206);
	} else if (rv.mode == 3 || rv.mode == 4) {	// NXDN: the caller from the VCALL
		p = put_s(t, rv.rx ? "NXDN CALL   RAN " : "NXDN   RAN "); put_u(p, nxdn.ran, 1, ' ');
		text_fit(&f_small, 14, B_Y + 6, t, rv.rx ? C_GREEN : C_DIM, C_CARD, 206);
		if (nxdn.ids) { p = put_s(t, nxdn.group ? "TG " : "To "); put_u(p, nxdn.dst, 1, ' '); }
		else put_s(t, rv.rx ? "Voice" : "Listening");
		text_fit(&f_med, 14, B_Y + 24, t, rv.rx ? C_CYAN : C_TEXT, C_CARD, 206);
		if (nxdn.ids) { p = put_s(t, "From "); put_u(p, nxdn.src, 1, ' '); }
		else if (!codec_ready()) put_s(t, "No voice codec installed");
		else { p = put_s(t, "My NXDN ID "); put_u(p, saved.nxdn_id ? saved.nxdn_id : 1, 1, ' '); }
		text_fit(&f_small, 14, B_Y + 46, t, rv.rx ? C_TEXT : C_DIM, C_CARD, 206);
	} else if (rv.mode == 1) {
		if (t3.state != T3_OFF && !rv.rx) {
			char tt[40], *q = put_s(tt, t3.state == T3_FOLLOW ? "TIER III  CALL" : t3.state == T3_CAMPED ? "TIER III  CONTROL" : "TIER III  SEARCHING");
			if (t3.unmapped_n) { q = put_s(q, "  ch "); put_u(q, t3.unmapped, 1, ' '); q = put_s(q + strlen(q), "?"); }
			text_fit(&f_small, 14, B_Y + 6, tt, C_ORANGE, C_CARD, 206);
		} else
		{ int cs = rv.rx ? crypt_rx_state() : 0;
		  gfx_text(&f_small, 14, B_Y + 6, cs == 2 ? "ENCRYPTED  (no key)" : cs == 1 ? "IN CALL  (decrypting)" : rv.rx ? "IN CALL" : crypt_tx_on() ? "TALKGROUP  (TX encrypted)" : "TALKGROUP",
			   cs == 2 ? C_RED : rv.rx ? C_GREEN : C_DIM, C_CARD); }
		p = put_s(t, rv.group || !rv.rx ? "TG " : "Private "); p = put_u(p, rv.tg, 1, ' ');
		const char *nm = tg_name(rv.tg);
		if (nm) { p = put_s(p, "  "); put_s(p, nm); }
		text_fit(&f_med, 14, B_Y + 24, t, C_CYAN, C_CARD, 206);
		if (rv.rx && dmr_call.emergency) { p = put_s(t, "EMERGENCY  "); put_u(p, rv.src, 1, ' '); }
		else if (rv.rx && dmr_call.alias[0] && !iddb_has(rv.src)) { p = put_s(t, dmr_call.alias); const dmr_pos_t *ps = dmr_pos_of(rv.src); if (ps) { char w[32]; char *q = put_caller(w, rv.src, 1); (void)q; char *d = w; while (*d && !(d[0] == ' ' && d[1] == ' ' && d[2] >= '0' && d[2] <= '9')) d++; if (*d) put_s(p, d); } }
		else if (rv.rx && rv.src) { p = put_s(t, "From "); put_caller(p, rv.src, 1); }
		else if (!codec_ready()) put_s(t, "No voice codec installed");
		else { p = put_s(t, "My ID "); if (radio_dmr_id()) put_u(p, radio_dmr_id(), 1, ' '); else put_s(p, "not set"); }
		text_fit(&f_small, 14, B_Y + 46, t, rv.rx && dmr_call.emergency ? C_RED : rv.rx ? C_TEXT : C_DIM, C_CARD, 206);
	} else {
		{ const char *sd = side_b_now() ? "SIDE A" : "SIDE B";
		  char lb[32], *q = put_s(lb, sd); if (rv.dual) put_s(q, "  (dual watch on)"); else put_s(q, "  (* swaps)");
		  text_fit(&f_small, 14, B_Y + 6, lb, rv.dual ? C_TEAL : C_DIM, C_CARD, 206); }
		p = put_freq(t, rv.b_hz, 3); p = put_s(p, "  "); put_s(p, rv.b_name);
		text_fit(&f_med, 14, B_Y + 24, t, C_TEXT, C_CARD, 206);
		text_fit(&f_small, 14, B_Y + 46, mode_name(rv.b_mode), C_DIM, C_CARD, 206);
	}
}

static void home_gps(void)		// the small card at the bottom: GPS and battery
{
	char t[32], b[24], *p = b;
	gfx_round(CARD_X, G_Y, CARD_W, 32, 12, C_CARD, C_BG);
	gfx_icon(14, G_Y + 6, icons_small[IC_GPS], ICON_SMALL, gps.fix ? C_GREEN : C_DIM, C_CARD);
	// the battery on the right first; the GPS words get the room that is left (shorter words if they don't fit)
	if (rv.battery_mv) { p = put_fix(p, rv.battery_mv / 10, 2); p = put_s(p, " V  "); p = put_u(p, rv.battery, 1, ' '); put_s(p, "%"); }
	else put_s(p, "--");
	int room = 206 - gfx_text_w(&f_small, b) - 10 - 40;
	gfx_text_r(&f_small, 206, G_Y + 7, b, !rv.battery_mv || rv.battery > 20 ? C_DIM : C_RED, C_CARD);
	p = t;
	if (!ui_gps_on()) put_s(p, "GPS off");
	else if (gps.fix) { p = put_u(p, gps.used, 1, ' '); put_s(p, " sats, fix"); if (gfx_text_w(&f_small, t) > room) { p = put_u(t, gps.used, 1, ' '); put_s(p, " sats"); } }
	else if (gps.sentences) { p = put_s(t, "No fix, "); p = put_u(p, gps.in_view, 1, ' '); put_s(p, " sats"); if (gfx_text_w(&f_small, t) > room) put_s(t, "No fix"); }
	else { put_s(p, "GPS starting"); if (gfx_text_w(&f_small, t) > room) put_s(t, "GPS..."); }
	gfx_text(&f_small, 40, G_Y + 7, t, gps.fix ? C_TEXT : C_DIM, C_CARD);
}

static void home_draw(void)
{
	gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG);
	status_bar();
	gfx_round2(CARD_X, HOME_Y, CARD_W, CARD_H, 16, C_CARD, C_BG, C_BG);
	home_name(); home_freq(); home_pills(); home_meter(); home_info();
	home_side_b();
	home_gps();
}

// ---- apps: pages of 3 x 3 tiles and a dock of four ----
typedef struct { const char *name; uint8_t icon; color_t color; uint8_t id; } app_t;
static const app_t apps[] = {
	{ "P25", IC_P25, C_PURPLE, A_P25 }, { "SCOPE", IC_SCOPE, C_GREEN, A_SCOPE }, { "SCAN", IC_SCAN, C_RED, A_SCAN },
	{ "CONTACTS", IC_CONTACTS, C_BLUE, A_CONTACTS }, { "ZONES", IC_ZONES, C_TEAL, A_ZONES },
	{ "CHANNELS", IC_CHANNELS, C_GREEN, A_CHANNELS }, { "RECENT", IC_RECENT, C_ORANGE, A_RECENT },
	{ "APRS", IC_APRS, C_GREEN, A_APRS }, { "SAT", IC_SAT, C_ORANGE, A_SAT },
	{ "WEATHER", IC_WEATHER, C_CYAN, A_WEATHER }, { "REPEAT", IC_REPEAT, C_TEAL, A_REPEAT }, { "FM", IC_FM, C_PINK, A_FM },
	{ "PAGER", IC_PAGER, C_PURPLE, A_PAGER }, { "DUAL", IC_DUAL, C_ORANGE, A_DUAL }, { "CLOCK", IC_RECENT, C_BLUE, A_CLOCK },
	{ "SIGNALS", IC_PAGER, C_ORANGE, A_SIGNALS }, { "HUNT", IC_SCAN, C_RED, A_HUNT }, { "GAMES", IC_GAME, C_GREEN, A_GAME }, { "TOOLS", IC_TOOLS, C_GRAY, A_TOOLS }, { "GPS", IC_GPS, C_BLUE, A_GPS }, { "CB", IC_RADIO, C_ORANGE, A_CB },
	{ "SSTV", IC_IMAGE, C_TEAL, A_SSTV },	// last, so the website's hide mask keeps its bits
};
static const app_t dock[] = {
	{ "CALL", IC_PHONE, C_GREEN, A_CALL }, { "TEXT", IC_CHAT, C_PURPLE, A_TEXT }, { "RADIO", IC_RADIO, C_BLUE, A_NONE },
	{ "SETUP", IC_SETTINGS, C_GRAY, A_NONE },
};
#define NAPPS ((int)(sizeof apps / sizeof apps[0]))
// The website's builder can leave apps off the app screen: it finds "WXAPPS" in the image and sets the mask after it
// (bit i hides apps[i]). Hidden apps still work from their keys; they are only left off the grid.
static const volatile struct { char magic[8]; uint32_t hide; } appmask = { "WXAPPS", 0 };
static uint8_t vis[NAPPS]; static int nvis = -1;
static void vis_init(void) { nvis = 0; for (int i = 0; i < NAPPS; i++) if (!(appmask.hide >> i & 1)) vis[nvis++] = (uint8_t)i; if (!nvis) { for (int i = 0; i < NAPPS; i++) vis[i] = (uint8_t)i; nvis = NAPPS; } }
#define NV (nvis < 0 ? (vis_init(), nvis) : nvis)
#define APP(i) apps[vis[i]]
#define PAGE 9
#define NPAGES ((NV + PAGE - 1) / PAGE)

static void tile(int i)
{
	int sel = i == app_i;
	if (i >= NV) {
		int k = i - NV, cx = 34 + k * 50, y = 266;
		gfx_round(cx - 20, y - 2, 40, 40, 11, sel ? C_TEXT : C_GROUP, C_GROUP);
		gfx_round(cx - 18, y, 36, 36, 9, dock[k].color, sel ? C_TEXT : C_GROUP);
		gfx_icon(cx - 10, y + 8, icons_small[dock[k].icon], ICON_SMALL, C_WHITE, dock[k].color);
		return;
	}
	int page = i / PAGE, k = i - page * PAGE;
	int cx = 37 + (k % 3) * 73, y = 27 + (k / 3) * 73;	// rows 73 apart: the page dots get their own line
	color_t under = C_BG;
	gfx_round(cx - 29, y - 3, 58, 58, 16, sel ? C_TEXT : under, under);
	gfx_round(cx - 26, y, 52, 52, 13, APP(i).color, sel ? C_TEXT : under);
	gfx_icon(cx - 15, y + 11, icons[APP(i).icon], ICON_SIZE, C_WHITE, APP(i).color);
	gfx_fill(cx - 36, y + 56, 72, 15, under);
	gfx_text_c(&f_tiny, cx, y + 57, APP(i).name, sel ? C_TEXT : C_DIM, under);
}

static void apps_draw(void)
{
	int page = app_i < NV ? app_i / PAGE : (page_last < 0 ? 0 : page_last);
	gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG);
	status_bar();
	for (int i = page * PAGE; i < NV && i < page * PAGE + PAGE; i++) tile(i);
	for (int p = 0; p < NPAGES; p++)
		gfx_round(SAFE_W / 2 - NPAGES * 6 + p * 12 + 3, 250, 6, 6, 3, p == page ? C_TEXT : C_SEP, C_BG);
	gfx_round(8, 262, 204, 44, 16, C_GROUP, C_BG);
	for (int k = 0; k < 4; k++) tile(NV + k);
}

static void open_app(int id);
static void settings_draw(void);
static void call_open(void);

// The web demo's "try this" buttons: open an app by its place in the list (dock: NAPPS + 0..3), -1 home
#ifdef WASM
void ui_demo_setting(int i, int v)	// the website's Studio preview: a Settings row, applied as on the radio
{
	if (i < 0 || i >= NSET) return;
	settings[i].v = (uint8_t)v; settings_apply(i); theme_redraw = 0; ui_redraw();
}
#endif
void ui_demo_tz(int v) { settings[SET_TZ].v = (uint8_t)v; *slot(SET_TZ) = (uint8_t)v; }	// the web demo: New York time
void ui_demo_open(int i)
{
	if (i >= 200 && i < 200 + A_NONE) { open_app(i - 200); return; }	// any app by its number (tests)
	if (i >= 100) {			// a tool: 100 graph, 101 tone scan, 102 Morse, 103 S-meter, 104 waypoints, 105 DTMF, 106 WIRES-X, 107 network, 108 reference, 109 radio check
		static const uint8_t t[] = { A_RSSI, A_TONE, A_MORSE, A_SMETER, A_WAYPT, A_DTMF, A_WIRESX, A_NET, A_REF, A_RADIOCHK };
		if (i - 100 < (int)sizeof t) open_app(t[i - 100]);
		return;
	}
	if (i < 0 || i == NAPPS + 2) { screen = S_HOME; home_draw(); return; }
	if (i >= NAPPS + 4) return;
	app_i = i;
	if (i == NAPPS + 3) { screen = S_SETTINGS; set_grp = -1; set_i = set_top = 0; settings_draw(); }
	else open_app(i < NAPPS ? apps[i].id : dock[i - NAPPS].id);
}
static void apps_key(int k)
{
	int old = app_i, page = app_i < NV ? app_i / PAGE : (page_last < 0 ? 0 : page_last);
	if (k == K_BACK) { screen = S_HOME; home_draw(); return; }
	if (k == K_OK) {
		if (app_i == NV + 3) { screen = S_SETTINGS; set_grp = -1; set_i = set_top = 0; settings_draw(); }
		else if (app_i == NV + 2) { screen = S_HOME; home_draw(); }	// RADIO: back home
		else open_app(app_i < NV ? APP(app_i).id : dock[app_i - NV].id);
		return;
	}
	if (k >= K_1 && k <= K_9) {
		int i = page * PAGE + (k - K_1);
		if (i < NV) { app_i = i; open_app(APP(i).id); return; }
	} else if (k == K_0) app_i = page + 1 >= NPAGES ? 0 : (page + 1) * PAGE;
	// UV-32 moves: P1 / P2 left and right through the tiles and the dock; Up / Down a row (the top row's Up and the
	// dock's Down turn the page)
	else if (k == K_P2) app_i = (app_i + 1) % (NV + 4);
	else if (k == K_P1) app_i = (app_i + NV + 3) % (NV + 4);
	else if (k == K_DOWN && app_i < NV) {
		int pg = app_i / PAGE, col = (app_i - pg * PAGE) % 3;
		app_i = app_i + 3 < NV && (app_i + 3) / PAGE == pg ? app_i + 3 : NV + (col > 3 ? 3 : col);
	} else if (k == K_DOWN) app_i = page + 1 >= NPAGES ? 0 : (page + 1) * PAGE;
	else if (k == K_UP && app_i >= NV) {
		int pg = page, c = app_i - NV > 2 ? 2 : app_i - NV, t = pg * PAGE + 6 + c;
		while (t >= NV && t >= pg * PAGE + 3) t -= 3;
		if (t < NV) app_i = t;
	} else if (k == K_UP) {
		int pg = app_i / PAGE;
		if (app_i - pg * PAGE >= 3) app_i -= 3;
		else app_i = pg ? (pg - 1) * PAGE : ((NV - 1) / PAGE) * PAGE;
	}
	int npage = app_i < NV ? app_i / PAGE : page;
	if (app_i < NV) page_last = npage;
	if (npage != page && app_i < NV) { apps_draw(); return; }
	if (old != app_i) { tile(old); tile(app_i); }
}

// ---- an app's page: the status bar, a title, a body ----
static void app_title(const char *t)
{
	gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG);
	status_bar();
	gfx_text_c(&f_big, SAFE_W / 2, 19, t, C_TEXT, C_BG);
}

// ---- P25: a live monitor of the receiver (conventional, Phase 1) ----
#define P25_LOG 3
static struct { uint16_t tg; uint32_t src; uint8_t group, enc, h, m; } p25_log[P25_LOG];
static int p25_nlog;
static void p25_track(void)		// once a second: a new call (or a new talker) goes to the top of the log
{
	static uint8_t was;
	static uint32_t seen_lc;
	if (!p25.active) { was = 0; return; }
	if (p25.lc_ok == seen_lc && was) return;
	int is_new = !was || p25_nlog == 0 || p25_log[0].tg != p25.tg || p25_log[0].src != p25.src;
	was = 1;
	if (p25.lc_ok == seen_lc && p25_nlog) return;	// no link control yet for this call: wait for it
	seen_lc = p25.lc_ok;
	if (!is_new) return;
	for (int i = P25_LOG - 1; i > 0; i--) p25_log[i] = p25_log[i - 1];
	p25_log[0].tg = p25.group ? p25.tg : 0; p25_log[0].src = p25.src; p25_log[0].group = p25.group;
	p25_log[0].enc = p25.es_ok && p25.alg != 0x80; p25_log[0].h = time_known ? rv.hour : 99; p25_log[0].m = rv.minute;
	if (p25_nlog < P25_LOG) p25_nlog++;
}
static uint32_t p25_tg_edit; static int p25_editing;	// typing a talk group: * starts, OK sets
static void p25_save_tx(void)
{
	saved.v[20] = (uint8_t)(radio_p25_nac() >> 8); saved.v[21] = (uint8_t)radio_p25_nac();
	saved.v[22] = (uint8_t)(radio_p25_tg() >> 8); saved.v[23] = (uint8_t)radio_p25_tg();
	if (saved.v[0] == 0xFF) for (int i = 0; i < NSET; i++) if (settings[i].n) *slot(i) = settings[i].v;	// (first save: the rows too)
	settings_dirty();
}
static void p25_draw(int full)
{
	char t[96], *p;	// 1.1.2: room for the diagnostic line (40 overflowed while sending and crashed the radio)
	static const char hx[] = "0123456789ABCDEF";
	int on = rv.mode == 2;
	if (full) {
		app_title("P25");
		gfx_text_c(&f_tiny, SAFE_W / 2, 278, on ? "*TG  #NAC  0 trunk  1 filter  2/3 sys" : "OK: listen to P25 here", C_DIM, C_BG);
		if (on) gfx_text_c(&f_tiny, SAFE_W / 2, 293, "Trunk call: 4 skip this TG  5 hold it", C_DIM, C_BG);
	}
	// what PTT sends
	gfx_fill(0, 260, SAFE_W, 16, C_BG);
	p = put_s(t, radio_p25_tx() ? "SENDING  NAC " : "TX  NAC ");
	for (int i = 8; i >= 0; i -= 4) *p++ = hx[(radio_p25_nac() >> i) & 15];
	p = put_s(p, "  TG ");
	if (p25_editing) { p = put_u(p, p25_tg_edit, 1, ' '); *p++ = '_'; *p = 0; }
	else p = put_u(p, radio_p25_tg(), 1, ' ');
	p = put_s(p, "  ID ");
	if (saved.dmr_id) put_u(p, saved.dmr_id, 1, ' '); else put_s(p, "not set");
	gfx_text_c(&f_tiny, SAFE_W / 2, 262, t, radio_p25_tx() ? C_RED : p25_editing ? C_ORANGE : C_TEXT, C_BG);
	gfx_round(CARD_X, 46, CARD_W, 92, 14, C_CARD, C_BG);
	p = put_freq(t, rv.hz, 4); put_s(p, " MHz");
	gfx_text(&f_med, 14, 52, t, C_TEXT, C_CARD);
	uint32_t thz; uint16_t ttg;
	int tvoice = radio_trunk_voice(&thz, &ttg);
	if (!on) { p = put_s(t, "Off: the radio is on "); put_s(p, mode_name(rv.mode)); }
	else if (radio_trunking()) {
		if (tvoice) { p = put_s(t, rv.rx ? "TRUNK CALL  " : "TRUNK  "); p = put_freq(p, thz, 4); }
		else if (radio_trunk_cc_lost()) put_s(t, "Control ch. lost: trying");
		else if (p25t.seen) { p = put_s(t, "Control ch.  sys "); for (int i = 8; i >= 0; i -= 4) *p++ = hx[(p25t.sysid >> i) & 15];
			p = put_s(p, " site "); put_u(p, p25t.site, 1, ' '); }
		else put_s(t, "Trunk: finding control ch.");
	}
	else if (rv.rx) put_s(t, "IN CALL");
	else put_s(t, "Listening");
	gfx_fill(14, 76, 200, 18, C_CARD);
	gfx_text(&f_small, 14, 76, t, !on ? C_DIM : rv.rx ? C_GREEN : radio_trunking() ? C_PURPLE : C_TEXT, C_CARD);
	if (on) {
		p = put_s(t, "NAC "); for (int i = 8; i >= 0; i -= 4) *p++ = hx[(p25.nac >> i) & 15];
		p = put_s(p, "   ");
		if (p25.lc_ok) { if (p25.group) { p = put_s(p, "TG "); p = put_u(p, p25.tg, 1, ' '); } else { p = put_s(p, "to "); p = put_u(p, p25.dst, 1, ' '); } }
		*p = 0;
		gfx_text(&f_small, 14, 96, t, C_CYAN, C_CARD);
		if (p25.es_ok && p25.alg != 0x80) { p = put_s(t, "Encrypted (alg "); *p++ = hx[p25.alg >> 4]; *p++ = hx[p25.alg & 15]; put_s(p, ")"); }
		else if (p25.lc_ok && p25.src) { p = put_s(t, "From "); put_u(p, p25.src, 1, ' '); }
		else put_s(t, p25.ldus ? "Clear voice" : "No P25 heard yet");
		gfx_text(&f_small, 14, 116, t, p25.es_ok && p25.alg != 0x80 ? C_ORANGE : C_TEXT, C_CARD);
	}
	// the log
	gfx_round(CARD_X, 144, CARD_W, 86, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 148, "RECENT CALLS", C_DIM, C_CARD);
	if (!p25_nlog) gfx_text(&f_small, 14, 168, "None yet", C_DIM, C_CARD);
	for (int i = 0; i < p25_nlog; i++) {
		p = t;
		if (p25_log[i].h < 24) { p = put_u(p, p25_log[i].h, 2, '0'); *p++ = ':'; p = put_u(p, p25_log[i].m, 2, '0'); *p++ = ' '; }
		if (p25_log[i].group) { p = put_s(p, "TG "); p = put_u(p, p25_log[i].tg, 1, ' '); } else p = put_s(p, "Private");
		if (p25_log[i].src) { p = put_s(p, "  "); p = put_u(p, p25_log[i].src, 1, ' '); }
		if (p25_log[i].enc) p = put_s(p, "  enc");
		*p = 0;
		gfx_text(&f_small, 14, 166 + i * 20, t, i ? C_DIM : C_TEXT, C_CARD);
	}
	// the receiver's numbers
	gfx_fill(0, 236, SAFE_W, 20, C_BG);
	if (on) {
		if (radio_trunking()) {
			if (p25t.oob && (p25t.grants <= p25t.oob + p25t.phase2 + p25t.enc)) { p = put_s(t, "Calls on "); p = put_freq(p, p25t.oob_hz, 3); put_s(p, ": out of range"); }
			else if (p25t.phase2 && (p25t.grants <= p25t.oob + p25t.phase2 + p25t.enc)) { p = put_s(t, "Phase 2: can't follow TG "); put_u(p, p25t.phase2_tg, 1, ' '); }
			else {
				p = put_s(t, "Blocks "); p = put_u(p, p25t.tsbks, 1, ' '); p = put_s(p, "  calls "); p = put_u(p, p25t.grants, 1, ' ');
				if (p25t.enc) { p = put_s(p, "  enc "); p = put_u(p, p25t.enc, 1, ' '); }
				if (radio_trunk_lockouts()) { p = put_s(p, "  skip "); p = put_u(p, (uint32_t)radio_trunk_lockouts(), 1, ' '); }
				if (radio_trunk_system()) { p = put_s(p, "  sys "); p = put_u(p, (uint32_t)radio_trunk_system(), 1, ' '); }
				p = put_s(p, radio_trunk_filter_tg() ? "  TG only" : "");
			}
		} else {
		p = put_s(t, "Frames "); p = put_u(p, p25.ldus, 1, ' '); p = put_s(p, "  errors "); p = put_u(p, p25.bad, 1, ' ');
		p = put_s(p, "  LC "); p = put_u(p, p25.lc_ok, 1, ' '); p = put_s(p, "  DSP "); p = put_u(p, dsp_load, 1, ' '); put_s(p, "%");
		}
		gfx_text_c(&f_tiny, SAFE_W / 2, 240, t, radio_trunking() && p25t.phase2 ? C_ORANGE : C_DIM, C_BG);
	}
}
// ---- signals: what the FM decoders heard (Settings > Decoders) ----
static void signals_draw(int full)
{
	char t[48], *p;
	if (full) {
		app_title("Signals");
		gfx_text_c(&f_tiny, SAFE_W / 2, 280, settings[SET_DECODE].v ? "*: clear   decoding on FM" : "Turn on Settings > Decoders", C_DIM, C_BG);
	}
	gfx_round(CARD_X, 52, CARD_W, 64, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 56, "DTMF", C_DIM, C_CARD);
	gfx_text(&f_med, 14, 72, an_heard.dtmf[0] ? an_heard.dtmf : "-", C_TEXT, C_CARD);
	gfx_round(CARD_X, 122, CARD_W, 64, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 126, "MDC-1200", C_DIM, C_CARD);
	if (an_heard.mdc_count) {
		static const char hx[] = "0123456789ABCDEF";
		p = put_s(t, "ID ");
		for (int i = 12; i >= 0; i -= 4) *p++ = hx[(an_heard.mdc_unit >> i) & 15];
		p = put_s(p, an_heard.mdc_op == 0x01 ? (an_heard.mdc_arg & 0x80 ? "  PTT start" : "  PTT end") : "  other");
		*p = 0;
	} else put_s(t, "-");
	gfx_text(&f_med, 14, 142, t, C_CYAN, C_CARD);
	gfx_round(CARD_X, 192, CARD_W, 80, 14, C_CARD, C_BG);
	p = put_s(t, "MORSE");
	if (an_heard.cw_wpm) { p = put_s(p, "  "); p = put_u(p, an_heard.cw_wpm, 1, ' '); put_s(p, " WPM"); }
	gfx_text(&f_tiny, 14, 196, t, C_DIM, C_CARD);
	const char *cw = an_heard.cw;
	int len = (int)strlen(cw);
	char l1[20] = { 0 }, l2[20] = { 0 };		// the last 36 characters on two lines
	const char *s = len > 36 ? cw + len - 36 : cw;
	int sl = (int)strlen(s);
	memcpy(l1, s, (size_t)(sl > 18 ? 18 : sl));
	if (sl > 18) memcpy(l2, s + 18, (size_t)(sl - 18));
	gfx_text(&f_small, 14, 214, l1[0] ? l1 : "-", C_TEXT, C_CARD);
	gfx_text(&f_small, 14, 238, l2, C_TEXT, C_CARD);
}

// ---- hunt: find a nearby transmitter (a sweep of VHF and UHF, then a fine one round the strongest), or fox-hunt
// on the current frequency (the signal big, with its peak) ----
static int hunt_mode;			// 0 find, 1 fox
static int hunt_win, hunt_fine, hunt_seen;
static uint32_t hunt_best_hz, hunt_found_hz;
static int16_t hunt_best, hunt_found = -200, fox_peak = -200;
#define HUNT_STEP 100000u		// coarse: 41 points 100 kHz apart = 4.1 MHz a window, the whole of 136-174 + 400-480 in about 12 s
#define HUNT_WIN (41u * HUNT_STEP)
#define HUNT_VHF ((38000000u + HUNT_WIN - 1) / HUNT_WIN)	// windows over 136-174
#define HUNT_WINS (HUNT_VHF + (80000000u + HUNT_WIN - 1) / HUNT_WIN)	// and 400-480 MHz
static uint32_t hunt_center(int w)
{
	if (w < (int)HUNT_VHF) return 136000000u + HUNT_WIN / 2 + (uint32_t)w * HUNT_WIN;
	return 400000000u + HUNT_WIN / 2 + (uint32_t)(w - (int)HUNT_VHF) * HUNT_WIN;
}
static void hunt_start(void) { hunt_win = 0; hunt_fine = 0; hunt_best = -200; scope_start(hunt_center(0), HUNT_STEP); hunt_seen = scope_pass(); }
static void hunt_draw(int full)
{
	char t[40], *p;
	if (full) {
		app_title("Hunt");
		gfx_text_c(&f_tiny, SAFE_W / 2, 280, hunt_mode ? "#: find mode   *: reset peak" : "OK: listen there   #: fox mode", C_DIM, C_BG);
	}
	if (full || !hunt_mode) gfx_round(CARD_X, 52, CARD_W, 210, 14, C_CARD, C_BG);
	if (hunt_mode) {			// fox: the signal on this frequency (redrawn in place 5 times a second)
		int d = rf.dbm;
		if (d > fox_peak) fox_peak = (int16_t)d;
		p = put_freq(t, rv.hz, 4); put_s(p, " MHz");
		if (full) gfx_text_c(&f_small, SAFE_W / 2, 60, t, C_DIM, C_CARD);
		p = put_s(t, d < 0 ? "-" : ""); put_u(p, (uint32_t)(d < 0 ? -d : d), 1, ' ');
		gfx_fill(14, 88, 192, 46, C_CARD);
		int nw = gfx_text_w(&f_freq, t), uw = gfx_text_w(&f_small, " dBm"), x0 = SAFE_W / 2 - (nw + uw) / 2;
		gfx_text(&f_freq, x0, 90, t, d > -80 ? C_GREEN : d > -105 ? C_ORANGE : C_TEXT, C_CARD);
		gfx_text(&f_small, x0 + nw, 110, " dBm", C_DIM, C_CARD);
		int w = (d + 130) * 190 / 90; if (w < 0) w = 0; if (w > 190) w = 190;
		int pw = (fox_peak + 130) * 190 / 90; if (pw < 0) pw = 0; if (pw > 190) pw = 190;
		gfx_fill(14, 154, 192, 34, C_CARD);
		gfx_fill(15, 160, 190, 22, C_GROUP);
		gfx_fill(15, 160, w, 22, d > -80 ? C_GREEN : d > -105 ? C_ORANGE : C_TEAL);
		if (pw > 0) gfx_fill(15 + pw - 2, 156, 3, 30, C_RED);
		p = put_s(t, "Peak "); p = put_s(p, fox_peak < 0 ? "-" : ""); p = put_u(p, (uint32_t)(fox_peak < 0 ? -fox_peak : fox_peak), 1, ' '); put_s(p, " dBm");
		gfx_fill(14, 198, 192, 22, C_CARD);
		gfx_text_c(&f_small, SAFE_W / 2, 200, t, C_TEXT, C_CARD);
		return;
	}
	gfx_text(&f_tiny, 14, 58, hunt_fine ? "FINE SWEEP" : "SWEEPING VHF + UHF", C_DIM, C_CARD);
	int done = hunt_fine ? (int)HUNT_WINS : hunt_win;
	gfx_fill(15, 76, 190, 6, C_GROUP);
	gfx_fill(15, 76, done * 190 / (int)HUNT_WINS, 6, C_CYAN);
	if (hunt_found > -200) {
		p = put_freq(t, hunt_found_hz, 4); put_s(p, " MHz");
		gfx_text_c(&f_med, SAFE_W / 2, 110, t, C_TEXT, C_CARD);
		p = put_s(t, hunt_found < 0 ? "-" : ""); p = put_u(p, (uint32_t)(hunt_found < 0 ? -hunt_found : hunt_found), 1, ' '); put_s(p, " dBm, strongest heard");
		gfx_text_c(&f_small, SAFE_W / 2, 146, t, hunt_found > -90 ? C_GREEN : C_DIM, C_CARD);
	} else if (hunt_best > -100) {		// something well over the noise already
		p = put_s(t, "Strongest so far "); put_freq(p, hunt_best_hz, 3);
		gfx_text_c(&f_small, SAFE_W / 2, 120, t, C_ORANGE, C_CARD);
	} else gfx_text_c(&f_small, SAFE_W / 2, 120, "Waiting for a nearby radio", C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 190, "Key up a radio close by: it shows", C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 206, "here as the strongest signal", C_DIM, C_CARD);
}
static void hunt_tick(void)		// a sweep finished: the next window, then the fine sweep round the best
{
	if (scope_pass() == hunt_seen) return;
	hunt_seen = scope_pass();
	int best = 0, sum = 0;
	for (int i = 0; i < SCOPE_N; i++) { sum += scope_dbm[i]; if (scope_dbm[i] > scope_dbm[best]) best = i; }
	int avg = sum / SCOPE_N, peak = scope_dbm[best];
	uint32_t hz = scope_center() + (uint32_t)((best - SCOPE_N / 2) * (int)scope_step());
	if (hunt_fine) {			// the fine sweep's peak is the answer; then round again
		hunt_found = (int16_t)peak; hunt_found_hz = hz;
		hunt_start();
	} else {
		// the strongest reading of the whole sweep wins: a radio close by overloads the front end, so it also shows
		// (weaker) all over the band, and the first window that "stands out" was often the wrong one
		(void)avg;
		if (peak > hunt_best) { hunt_best = (int16_t)peak; hunt_best_hz = hz; }
		if (++hunt_win < (int)HUNT_WINS) scope_start(hunt_center(hunt_win), HUNT_STEP);
		else if (hunt_best > -120) { hunt_fine = 1; scope_start(hunt_best_hz, 5000); }	// +-100 kHz round it
		else hunt_start();		// nothing above the noise: round again
		hunt_seen = scope_pass();
	}
	if (screen == S_APP && app_id == A_HUNT) hunt_draw(0);
}

#include "boot.h"
#include "games.inc"

// ---- Text: DMR texts in DMR, WaveX texts (UV-32 / AR-5RM) otherwise; multi-tap typing ----
static char tx_comp[51]; static int tx_clen, tx_tapkey = -1, tx_tapi; static uint32_t tx_tap_ms;
static const char *const taps[10] = { " 0", ".,?!-/1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };
static int text_wrap(const char *s, char out[3][52])	// word wrap into up to 3 lines of a bubble (184 pixels)
{
	int n = 0, len = (int)strlen(s), i = 0;
	while (i < len && n < 3) {
		while (s[i] == ' ') i++;
		int end = i, brk = -1;
		char ln[52];
		while (end < len && end - i < 50) {
			memcpy(ln, s + i, (size_t)(end - i + 1)); ln[end - i + 1] = 0;
			if (gfx_text_w(&f_tiny, ln) > 184) break;
			if (s[end] == ' ') brk = end;
			end++;
		}
		if (end < len && brk > i && n < 2) end = brk;	// break at the last space that fits
		memcpy(out[n], s + i, (size_t)(end - i)); out[n][end - i] = 0;
		n++; i = end;
	}
	return n ? n : (out[0][0] = 0, 1);
}
// An empty screen, iPhone style: the app's tile in a card with a line or two about what will show here
static void empty_card_at(int y, int icon, color_t col, const char *l1, const char *l2, const char *l3)
{
	gfx_round(CARD_X, y, CARD_W, l3 ? 166 : 150, 14, C_CARD, C_BG);
	gfx_round(SAFE_W / 2 - 27, y + 18, 54, 54, 14, col, C_CARD);
	gfx_icon(SAFE_W / 2 - 15, y + 30, icons[icon], ICON_SIZE, C_WHITE, col);
	gfx_text_c(&f_small, SAFE_W / 2, y + 86, l1, C_TEXT, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, y + 112, l2, C_DIM, C_CARD);
	if (l3) gfx_text_c(&f_tiny, SAFE_W / 2, y + 128, l3, C_DIM, C_CARD);
}
static void text_draw(int full)
{
	char t[48], *p;
	int dmr = rv.mode == 1;
	if (full) {
		{ char tt[24], *tp = put_freq(tt, rv.hz, 3); put_s(tp, dmr ? " DMR" : " MHz"); app_title(tt); }	// the frequency texts go out on, not just "Text"
		gfx_text_c(&f_tiny, SAFE_W / 2, 294, dmr ? "OK: send to the talk group   *: delete" : "OK send   * # delete   P1 P2 quick texts", C_DIM, C_BG);
	}
	gfx_fill(0, 50, SAFE_W, 200, C_BG);
	if (!dmr && wxt.syncs) {		// what the receiver made of what it heard (for checking with another radio)
		p = put_s(t, "Heard "); p = put_u(p, wxt.syncs, 1, ' '); p = put_s(p, "   good "); p = put_u(p, wxt.good, 1, ' ');
		p = put_s(p, "   bad "); put_u(p, wxt.bad, 1, ' ');
		gfx_text_c(&f_tiny, SAFE_W / 2, 50, t, C_DIM, C_BG);
	}
	int y = 246;
	int n = dmr ? dmr_nmsg : wxt.n;
	if (!n) {
		empty_card_at(60, IC_CHAT, C_GREEN, "No texts yet", dmr ? "Texts to and from this talk group" : "Texts with WaveX UV-32 and",
			      dmr ? "show up here" : "AR-5RM radios on this frequency");
	}
	for (int i = n - 1; i >= 0 && y > 60; i--) {
		const char *s; int mine, st = 0;
		if (dmr) { s = dmr_msgs[i].text; mine = dmr_msgs[i].mine; }
		else { s = wxt.log[i].t; mine = wxt.log[i].st != WX_GOT; st = wxt.log[i].st; }
		char ln[3][52];
		int lines = text_wrap(s, ln), w = 0;
		for (int l = 0; l < lines; l++) { int lw = gfx_text_w(&f_tiny, ln[l]); if (lw > w) w = lw; }
		w += 16;
		int h = lines * 16 + 8;
		if (mine && !dmr) {
			const char *cap = st == WX_OK ? "Delivered" : st == WX_FAIL ? "Not delivered" : "Sending...";
			gfx_text_r(&f_tiny, 214, y - 12, cap, st == WX_FAIL ? C_RED : C_DIM, C_BG);
			y -= 14;
		} else if (!mine) {
			p = put_s(t, "From ");
			if (dmr) put_u(p, dmr_msgs[i].src, 1, ' '); else put_u(p, wxt.log[i].from, 1, ' ');
			gfx_text(&f_tiny, 10, y - 12, t, C_DIM, C_BG);
			y -= 14;
		}
		y -= h;
		if (y < 68) break;
		int x = mine ? 214 - w : 6;
		gfx_round(x, y, w, h, 10, mine ? C_BLUE : C_GROUP, C_BG);
		for (int l = 0; l < lines; l++) gfx_text(&f_tiny, x + 8, y + 4 + l * 16, ln[l], mine ? C_WHITE : C_TEXT, mine ? C_BLUE : C_GROUP);
		y -= 6;
	}
	gfx_round(CARD_X, 256, CARD_W, 32, 12, C_CARD, C_BG);
	if (tx_clen) {			// the end of what is typed, as much as fits
		const char *s = tx_comp;
		while (*s && gfx_text_w(&f_small, s) > 190) s++;
		gfx_text(&f_small, 14, 262, s, C_TEXT, C_CARD);
		gfx_fill(14 + gfx_text_w(&f_small, s) + 1, 263, 2, 17, C_BLUE);	// the cursor
	}
	else gfx_text(&f_small, 14, 262, dmr ? "Type a DMR text" : "Type a text", C_DIM, C_CARD);
}
static void text_key(int k)
{
	if (k >= K_0 && k <= K_9) {
		int d = k - K_0;
		const char *set = taps[d];
		int n = (int)strlen(set);
		if (d == tx_tapkey && tx_tap_ms < 1000 && tx_clen) { tx_tapi = (tx_tapi + 1) % n; tx_comp[tx_clen - 1] = set[tx_tapi]; }
		else if (tx_clen < 50) { tx_tapi = 0; tx_comp[tx_clen++] = set[0]; tx_comp[tx_clen] = 0; }
		tx_tapkey = d; tx_tap_ms = 0;
		text_draw(0);
		return;
	}
	tx_tapkey = -1;
	if (k == K_P1 || k == K_P2) {		// quick texts, one after another
		static const char *const quick[] = { "OK", "YES", "NO", "ON MY WAY", "CALL ME", "WHERE ARE YOU?", "BE RIGHT BACK", "ALL GOOD", "73" };
		static int qi = -1; int nq = (int)(sizeof quick / sizeof quick[0]);
		qi = k == K_P2 ? (qi + 1) % nq : (qi + nq - 1) % nq;
		strcpy(tx_comp, quick[qi]); tx_clen = (int)strlen(tx_comp);
		text_draw(0); return;
	}
	if ((k == K_STAR || k == K_HASH) && tx_clen) { tx_comp[--tx_clen] = 0; text_draw(0); return; }	// both delete (the polarity finds itself)
	if (k == K_OK && tx_clen) {
		// keypad letters are upper case; the other radios show them as typed
		if (radio_text_send(tx_comp)) { tx_clen = 0; tx_comp[0] = 0; text_draw(0); }
		else toast(radio_tx_why()[0] ? radio_tx_why() : "Still sending the last one");
		return;
	}
}

static void p25_set(int on)		// Settings > Mode to P25 (or back to FM): the VFO on this frequency
{
	settings[SET_MODE].v = (uint8_t)(on ? 3 : 0);
	settings_apply(SET_MODE);
	if (!radio_is_vfo() && rf.hz) radio_vfo(rf.hz);
}

// ---- GPS: a sky view of the satellites and the position ----
static void gps_draw_part(int full)
{
	char t[32], *p;
	if (full) app_title("GPS");
	// sky: rings for 0, 30 and 60 degrees of elevation, north up
	int cx = 62, cy = 106, r = 52;
	gfx_round(cx - r, cy - r, 2 * r, 2 * r, r, C_CARD, C_BG);
	gfx_round(cx - r * 2 / 3, cy - r * 2 / 3, r * 4 / 3, r * 4 / 3, r * 2 / 3, C_GROUP, C_CARD);
	gfx_round(cx - r / 3, cy - r / 3, r * 2 / 3, r * 2 / 3, r / 3, C_SEP, C_GROUP);
	gfx_text_c(&f_tiny, cx, cy - r + 1, "N", C_DIM, C_CARD);
	static const int16_t sn[16] = { 0, 383, 707, 924, 1000, 924, 707, 383, 0, -383, -707, -924, -1000, -924, -707, -383 };
	for (int i = 0; i < gps.nsat; i++) {
		const gps_sat_t *s = &gps.sat[i];
		int rr = (90 - (s->elev > 90 ? 90 : s->elev)) * r / 90;
		int a = ((s->az + 11) / 22) & 15;			// 16 directions
		int x = cx + rr * sn[a] / 1000, y = cy - rr * sn[(a + 4) & 15] / 1000;
		color_t c = s->snr >= 30 ? C_GREEN : s->snr >= 15 ? C_ORANGE : s->snr ? C_RED : C_DIM;
		color_t under = rr > r * 2 / 3 ? C_CARD : rr > r / 3 ? C_GROUP : C_SEP;
		gfx_round(x - 4, y - 4, 8, 8, 4, c, under);
	}
	// facts on the right
	int x = 128, y = 52;
	gfx_fill(x, y, SAFE_W - x, 88, C_BG);
	gfx_text(&f_small, x, y, gps.fix ? "Fix" : ui_gps_on() ? "Searching" : "GPS off", gps.fix ? C_GREEN : C_ORANGE, C_BG);
	p = put_u(t, gps.used, 1, ' '); p = put_s(p, " used");
	gfx_text(&f_small, x, y + 22, t, C_TEXT, C_BG);
	p = put_u(t, gps.in_view, 1, ' '); put_s(p, " in view");
	gfx_text(&f_small, x, y + 44, t, C_TEXT, C_BG);
	if (gps.have_time) {
		p = put_u(t, gps.hour, 2, '0'); *p++ = ':'; p = put_u(p, gps.minute, 2, '0'); *p++ = ':';
		p = put_u(p, gps.second, 2, '0'); put_s(p, "Z");
		gfx_text(&f_small, x, y + 66, t, C_DIM, C_BG);
	}
	// position card
	if (full) gfx_round(CARD_X, 162, CARD_W, 120, 14, C_CARD, C_BG);
	const char *lab[5] = { "Latitude", "Longitude", "Grid", "Altitude", "Speed" };
	for (int i = 0; i < 5; i++) {
		int yy = 168 + i * 22;
		gfx_text(&f_small, 16, yy, lab[i], C_DIM, C_CARD);
		gfx_fill(96, yy, 110, 20, C_CARD);
		p = t;
		if (!gps.fix) put_s(p, "--");
		else if (i == 0) { p = put_fix(p, gps.lat_e5 < 0 ? -gps.lat_e5 : gps.lat_e5, 5); put_s(p, gps.lat_e5 < 0 ? " S" : " N"); }
		else if (i == 1) { p = put_fix(p, gps.lon_e5 < 0 ? -gps.lon_e5 : gps.lon_e5, 5); put_s(p, gps.lon_e5 < 0 ? " W" : " E"); }
		else if (i == 2) {		// Maidenhead locator, 6 characters (CN87uw)
			uint32_t lo = (uint32_t)(gps.lon_e5 + 18000000), la = (uint32_t)(gps.lat_e5 + 9000000);	// 1e-5 degrees
			t[0] = (char)('A' + lo / 2000000); t[1] = (char)('A' + la / 1000000);
			t[2] = (char)('0' + lo % 2000000 / 200000); t[3] = (char)('0' + la % 1000000 / 100000);
			t[4] = (char)('a' + lo % 200000 * 24 / 200000); t[5] = (char)('a' + la % 100000 * 24 / 100000); t[6] = 0;
		}
		else if (i == 3) { p = put_fix(p, gps.alt_dm * 328 / 1000, 0); put_s(p, " ft"); }
		else { p = put_fix(p, gps.speed_kmh10 * 621 / 10000, 0); put_s(p, " mph"); }
		gfx_text_r(&f_small, 204, yy, t, C_TEXT, C_CARD);
	}
	gfx_fill(0, 286, SAFE_W, 18, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 288, gps.sentences ? "Green: strong  Orange: weak" : "No data from the GPS yet", C_DIM, C_BG);
}
static void gps_draw(void) { gps_draw_part(1); }

// ---- clock: the time, the date and a stopwatch ----
static void clock_part(int full)
{
	char t[24], *p;
	if (full) app_title("Clock");
	time_text(t);
	gfx_fill(0, 70, SAFE_W, 44, C_BG);
	gfx_text_c(&f_freq, SAFE_W / 2, 70, t, C_TEXT, C_BG);
	if (gps.have_time) {
		static const char *mon[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
		static const char *const std[] = { "HST", "AKST", "PST", "MST", "MST", "CST", "EST", "AST", "UTC", "GMT", "CET",
			"EET", "MSK", "GST", "IST", "ICT", "CST", "AWST", "JST", "ACST", "AEST", "AEST", "NZST", "NST", "BRT", "AZOT", "SAST" };
		static const char *const sum[] = { "HST", "AKDT", "PDT", "MDT", "MST", "CDT", "EDT", "ADT", "UTC", "BST", "CEST",
			"EEST", "MSK", "GST", "IST", "ICT", "CST", "AWST", "JST", "ACDT", "AEDT", "AEST", "NZDT", "NDT", "BRT", "AZOST", "SAST" };
		int z = settings[SET_TZ].v < NTZ ? settings[SET_TZ].v : 8;
		p = put_u(t, lt_day, 1, ' '); *p++ = ' '; p = put_s(p, mon[(lt_month + 11) % 12]); p = put_s(p, " 20"); p = put_u(p, lt_year, 2, '0');
		p = put_s(p, "  "); put_s(p, lt_dst ? sum[z] : std[z]);
		gfx_text_c(&f_small, SAFE_W / 2, 118, t, C_DIM, C_BG);
	} else gfx_text_c(&f_small, SAFE_W / 2, 118, "Set from GPS when it has a fix", C_DIM, C_BG);
	if (full) {
		gfx_round(CARD_X, 150, CARD_W, 96, 14, C_CARD, C_BG);
		gfx_text(&f_small, 16, 158, tm_mode ? "TIMER" : "STOPWATCH", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 262, tm_mode ? "0-9 minutes  OK start/stop  # stopwatch" : "OK: start/stop  *: reset  #: timer", C_DIM, C_BG);
	}
	gfx_fill(16, 180, 190, 46, C_CARD);
	if (tm_mode) {
		uint32_t s = (tm_run || tm_ms) ? (tm_ms + 999) / 1000 : tm_set * 60;
		p = put_u(t, s / 60, 2, '0'); *p++ = ':'; put_u(p, s % 60, 2, '0');
		gfx_text(&f_freq, 16, 180, t, tm_alarm ? C_RED : tm_run ? C_GREEN : C_TEXT, C_CARD);
		return;
	}
	uint32_t s = sw_ms / 1000;
	p = put_u(t, s / 60, 2, '0'); *p++ = ':'; p = put_u(p, s % 60, 2, '0'); *p++ = '.'; put_u(p, (sw_ms % 1000) / 100, 1, '0');
	gfx_text(&f_freq, 16, 180, t, sw_run ? C_GREEN : C_TEXT, C_CARD);
}
static void clock_draw(void) { clock_part(1); }

// ---- tools: key test, battery, about ----

static const char *const key_names[K_COUNT] = { "", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "*", "#",
	"OK", "Back", "Up", "Down", "P1", "P2", "SK1", "SK2", "PTT" };
static uint32_t keys_seen;
static int key_now;
static void keytest_draw(void)
{
	app_title("Key test");
	for (int k = 1; k < K_COUNT; k++) {
		int i = k - 1, x = 8 + (i % 4) * 52, y = 54 + (i / 4) * 36;
		color_t c = k == key_now ? C_GREEN : (keys_seen >> k) & 1 ? C_BLUE : C_CARD;
		gfx_round(x, y, 48, 31, 10, c, C_BG);
		gfx_text_c(&f_small, x + 24, y + 7, key_names[k], C_TEXT, c);
	}
	gfx_text_c(&f_tiny, SAFE_W / 2, 284, "Blue: worked   Back 3 times: exit", C_DIM, C_BG);
}

static uint32_t raw_ms;
void ui_key_raw(int k)
{
	if (k != raw_key) { raw_key = k; raw_ms = 0; lock_fired = 0; }
	if (screen != S_APP || app_id != A_KEYTEST) return;
	if (k != key_now) { key_now = k; if (k) keys_seen |= 1u << k; keytest_draw(); }
}

// ---- lists: iOS grouped rows (channels, zones, weather) ----
#define LROWS 5
#define LROW_H 44
#define LIST_Y 52
typedef void (*row_fn)(int i, char *left, char *right);
static int lst_i, lst_top, lst_n, lst_small;
static row_fn lst_row;
static void list_row(int i)
{
	int r = i - lst_top;
	if (r < 0 || r >= LROWS || i >= lst_n) return;
	int y = LIST_Y + r * LROW_H, sel = i == lst_i, last = i + 1 >= lst_n || r + 1 >= LROWS;
	color_t bg = sel ? C_SEP : C_CARD;
	char a[24], b[24];
	a[0] = b[0] = 0;
	lst_row(i, a, b);
	gfx_round_tb(6, y, 208, LROW_H, 14, C_CARD, C_BG, r == 0, last);
	if (sel) gfx_round(8, y + 2, 204, LROW_H - 4, 12, C_SEP, C_CARD);
	int wb = gfx_text_w(&f_small, b);
	if (!lst_small && gfx_text_w(&f_med, a) + wb + 14 <= 188) gfx_text(&f_med, 16, y + 10, a, C_TEXT, bg);
	else gfx_text(&f_small, 16, y + 12, a, C_TEXT, bg);	// long: the smaller font so the two never meet
	gfx_text_r(&f_small, 204, y + 12, b, sel ? C_TEXT : C_DIM, bg);
	if (!sel && !last && i + 1 != lst_i) gfx_fill(16, y + LROW_H - 1, 190, 1, C_SEP);
}
static void list_draw(const char *title, const char *hint)
{
	app_title(title);
	int rows = lst_n - lst_top < LROWS ? lst_n - lst_top : LROWS;
	if (rows > 0) gfx_round(6, LIST_Y, 208, rows * LROW_H, 14, C_CARD, C_BG);
	for (int i = lst_top; i < lst_top + rows; i++) list_row(i);
	gfx_text_c(&f_tiny, SAFE_W / 2, LIST_Y + LROWS * LROW_H + 8, hint, C_DIM, C_BG);
}
static void empty_card(int icon, color_t col, const char *l1, const char *l2) { empty_card_at(LIST_Y, icon, col, l1, l2, 0); }
static int list_key(int k)		// 1 when the whole list needs drawing again
{
	int old = lst_i;
	if (!lst_n) return 0;
	if (k == K_DOWN) lst_i = (lst_i + 1) % lst_n;
	else if (k == K_UP) lst_i = (lst_i + lst_n - 1) % lst_n;
	else return 0;
	if (lst_i < lst_top || lst_i >= lst_top + LROWS) { lst_top = lst_i < lst_top ? lst_i : lst_i - LROWS + 1; return 1; }
	list_row(old); list_row(lst_i);
	return 0;
}
static void list_set(int n, int sel, row_fn f)
{
	lst_n = n; lst_row = f; lst_small = 0;
	lst_i = sel < n ? sel : 0;
	lst_top = lst_i >= LROWS ? lst_i - LROWS + 1 : 0;
}

#include "extras.inc"

// ---- channels and zones ----
static int ch_zone;
static void ch_row(int i, char *a, char *b)
{
	const chan_t *c = zone_chan(ch_zone, i);
	strncpy(a, c->name, 11); a[11] = 0;
	char *p = put_freq(b, c->rx, 3);
	if (c->digital) put_s(p, " D");
}
// 1.1.3: the zones the list shows (zmap): WaveX's own unless Settings hides it, Memories and Repeaters only with
// channels in them (GitHub #18: the zones that come with WaveX should go), old radio zones unless hidden (radio.c)
static uint8_t zmap[200]; static int zmap_n;
static int zone_shown(int z) { if (z == 0) return !settings[SET_ZWX].v; if (z == 1 || z == 2) return zone_len(z) > 0; return 1; }
static void zmap_build(void) { zmap_n = 0; for (int z = 0; z < zone_count() && zmap_n < 200; z++) if (zone_shown(z)) zmap[zmap_n++] = (uint8_t)z; if (!zmap_n) zmap[zmap_n++] = 0; }
static int zmap_pos(int z) { for (int i = 0; i < zmap_n; i++) if (zmap[i] == z) return i; return 0; }
static int zmap_step(int z, int d) { zmap_build(); int p = zmap_pos(z); return zmap[(p + d + zmap_n) % zmap_n]; }
static void zone_row(int i, char *a, char *b)
{
	int z = i < zmap_n ? zmap[i] : 0;
	strncpy(a, zone_name(z), 14); a[14] = 0;
	char *p = put_u(b, (uint32_t)zone_len(z), 1, ' ');
	put_s(p, zone_is_codeplug(z) ? " ch  old" : " ch");
}
static char ch_title[24];
static int ch_edit, ch_tap = -1, ch_tapi; static char ch_name[12]; static uint32_t ch_tap_ms;
static void channels_open(int z)
{
	ch_zone = z;
	list_set(zone_len(z), z == radio_zone() && !radio_is_vfo() ? radio_index() : 0, ch_row);
	strncpy(ch_title, zone_name(z), 16); ch_title[16] = 0;
}
static void channels_draw(void)
{
	if (ch_edit) { app_title("Rename"); gfx_round(CARD_X, 120, CARD_W, 40, 12, C_CARD, C_BG); gfx_text(&f_med, 16, 128, ch_name[0] ? ch_name : "", C_TEXT, C_CARD);
		gfx_fill(16 + gfx_text_w(&f_med, ch_name) + 1, 130, 2, 20, C_BLUE);
		gfx_text_c(&f_tiny, SAFE_W / 2, 180, "Letters on 2-9, 0 space", C_DIM, C_BG); gfx_text_c(&f_tiny, SAFE_W / 2, 196, "OK: save   Back: delete / leave", C_DIM, C_BG); return; }
	list_draw(ch_title, ch_zone == ZONE_MEM ? (lst_n ? (dmr_offer[0] ? "8: save the shared channel" : "OK  *: del  #: name  0: share") : "Tools > Save VFO adds channels")
		: zone_is_mine(ch_zone) ? (lst_n ? "#: edit  5: add  *: del  2 8: move" : "5: add a channel here") : "OK: listen  P1 P2: zone  1: find");
}
static int zdel_z = -1;		// 1.1.3: * twice deletes a zone of yours (the second within 3 s: del_ms)
static void zones_draw(void)
{
	int z = lst_n && lst_i < zmap_n ? zmap[lst_i] : -1;
	list_draw("Zones", z >= 0 && zone_is_mine(z) ? (zdel_z == z ? "* again: delete this zone" : "OK open  #: new  *: delete")
		: z >= 0 && zone_is_codeplug(z) ? "OK: open   5: copy to my zones" : "OK: open   #: new zone");
}

// ---- scan ----
static void scan_draw_part(int full)
{
	char t[32], *p;
	if (full) {
		app_title("Scan");
		gfx_round(83, 58, 54, 54, 14, C_RED, C_BG);
		gfx_icon(95, 70, icons[IC_SCAN], ICON_SIZE, C_WHITE, C_RED);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, "OK: start / stop   Up/Down: next", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "Home: # scan, * skips a channel", C_DIM, C_BG);
	}
	gfx_round(CARD_X, 124, CARD_W, 130, 14, C_CARD, C_BG);
	if (radio_is_vfo()) { p = put_s(t, "VFO band, "); p = put_s(p, v_step[settings[SET_STEP].v]); put_s(p, " steps"); }
	else { p = put_s(t, "Zone "); strncpy(p, zone_name(radio_zone()), 14); p[14] = 0; }
	gfx_text(&f_small, 16, 132, t, C_DIM, C_CARD);
	gfx_text(&f_med, 16, 156, rv.name, C_TEXT, C_CARD);
	put_freq(t, rv.hz, 4);
	gfx_text(&f_big, 16, 182, t, rv.rx ? C_GREEN : C_TEXT, C_CARD);
	p = put_s(t, radio_scanning() ? (rv.rx ? "Stopped on a signal" : "Scanning...") : "Not scanning");
	gfx_text(&f_small, 16, 222, t, radio_scanning() ? (rv.rx ? C_GREEN : C_ORANGE) : C_DIM, C_CARD);
}

// ---- band scope ----
static const uint32_t spans[] = { 5000, 12500, 25000, 100000 };
static const char *const span_names[] = { "5k", "12.5k", "25k", "100k" };
static int span_i = 1, scope_seen;
#define SC_Y 56
#define SC_H 74			// the spectrum
#define WF_Y (SC_Y + SC_H + 4)
#define WF_ROWS 72		// the waterfall below it: one row a sweep, newest on top
static uint8_t wf[WF_ROWS][SCOPE_N];
static int wf_top, wf_n;
static color_t wf_color(int v)	// 0..255 -> dark blue, cyan, green, yellow, red
{
	if (v < 64) return RGB(0, 0, 40 + v * 2);
	if (v < 128) return RGB(0, (v - 64) * 4, 168);
	if (v < 192) return RGB((v - 128) * 4, 255, 168 - (v - 128) * 2);
	return RGB(255, 255 - (v - 192) * 4, 40);
}
static void scope_draw_part(int full)
{
	char t[32], *p;
	if (full) {
		app_title("Scope");
		gfx_round(CARD_X, SC_Y - 4, CARD_W, SC_H + WF_ROWS + 12, 12, C_CARD, C_BG);
		wf_n = 0;
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, "Up/Down: move   P1/P2: width", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "OK: listen to the strongest", C_DIM, C_BG);
	}
	int best = 0;
	for (int i = 0; i < SCOPE_N; i++) {
		int d = scope_dbm[i];
		if (d > scope_dbm[best]) best = i;
		int h = (d + 130) * SC_H / 90;		// -130 .. -40 dBm
		if (h < 1) h = 1;
		if (h > SC_H) h = SC_H;
		int x = 9 + i * 5;
		gfx_fill(x, SC_Y, 4, SC_H - h, C_CARD);
		gfx_fill(x, SC_Y + SC_H - h, 4, h, i == SCOPE_N / 2 ? C_CYAN : d > -95 ? C_GREEN : C_TEAL);
	}
	if (!full) {				// a new sweep: a waterfall row, then the rows drawn newest first
		wf_top = (wf_top + WF_ROWS - 1) % WF_ROWS;
		for (int i = 0; i < SCOPE_N; i++) { int v = (scope_dbm[i] + 130) * 255 / 80; wf[wf_top][i] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
		if (wf_n < WF_ROWS) wf_n++;
		for (int r = 0; r < wf_n; r++) {
			const uint8_t *row = wf[(wf_top + r) % WF_ROWS];
			for (int i = 0; i < SCOPE_N; i++) gfx_fill(9 + i * 5, WF_Y + r, 5, 1, wf_color(row[i]));
		}
	}
	gfx_fill(0, 216, SAFE_W, 48, C_BG);
	p = put_freq(t, scope_center(), 4); p = put_s(p, "  ");
	p = put_s(p, "+/-"); put_s(p, span_names[span_i]);
	gfx_text_c(&f_small, SAFE_W / 2, 218, t, C_TEXT, C_BG);
	p = put_s(t, "Peak "); p = put_freq(p, scope_center() + (uint32_t)((best - SCOPE_N / 2) * (int)scope_step()), 4);
	p = put_s(p, "  "); p = put_s(p, scope_dbm[best] < 0 ? "-" : ""); put_u(p, (uint32_t)(scope_dbm[best] < 0 ? -scope_dbm[best] : scope_dbm[best]), 1, ' ');
	gfx_text_c(&f_tiny, SAFE_W / 2, 240, t, C_DIM, C_BG);
}

// ---- weather: the seven NOAA channels (WaveX zone, 5-11), strongest first pick ----
#define WX_FIRST 4
static int16_t wx_dbm[7];
static void wx_row(int i, char *a, char *b)
{
	const chan_t *c = zone_chan(0, WX_FIRST + i);
	char *p = put_s(a, c->name); (void)p;
	p = put_freq(b, c->rx, 3);
	if (wx_dbm[i] > -160) { p = put_s(p, "  "); p = put_s(p, "-"); put_u(p, (uint32_t)(-wx_dbm[i]), 1, ' '); }
}
static void weather_open(void)
{
	toast("Finding your station...");
	int best = 0;
	for (int i = 0; i < 7; i++) {
		wx_dbm[i] = (int16_t)radio_measure(zone_chan(0, WX_FIRST + i)->rx);
		if (wx_dbm[i] > wx_dbm[best]) best = i;
	}
	toast_ms = 0;
	list_set(7, best, wx_row);
	radio_select(0, WX_FIRST + best);
}
static void weather_draw(void) { list_draw("Weather", "Signal in dBm   OK: listen"); }

// ---- broadcast FM (SK2 anywhere) ----
static int fm_rssi, fm_stereo, fm_chip = -1;
// RDS: the call letters (from the PI code, the first thing a station sends) big, then its name and text; only this
// part is drawn again as the pieces come in
static void fm_draw_rds(void)
{
	const char *ps, *rt, *call = bcast_call();
	char a[24], b[48], *p;
	bcast_rds(&ps, &rt);
	char pst[9]; int n = 0; for (int i = 0; i < 8 && ps[i]; i++) pst[n++] = ps[i]; while (n && pst[n - 1] == ' ') n--; pst[n] = 0;
	const char *pss = pst; while (*pss == ' ') pss++;
	a[0] = b[0] = 0;
	if (fm_on) {
		if (call[0] && pss[0] && !memcmp(pss, call, strlen(call))) put_s(a, pss);	// the name already has the letters ("KSWD 94")
		else if (call[0]) { p = put_s(a, call); if (pss[0]) { p = put_s(p, "  "); put_s(p, pss); } }
		else put_s(a, pss);
		strncpy(b, rt, 47); b[47] = 0;
		n = (int)strlen(b); while (n && b[n - 1] == ' ') b[--n] = 0;
	}
	gfx_fill(CARD_X + 8, 196, CARD_W - 16, 44, C_CARD);
	if (a[0]) { if (gfx_text_w(&f_med, a) <= SAFE_W - 24) gfx_text_c(&f_med, SAFE_W / 2, 197, a, C_TEXT, C_CARD); else text_fit(&f_med, 12, 197, a, C_TEXT, C_CARD, SAFE_W - 10); }
	else if (fm_on) gfx_text_c(&f_tiny, SAFE_W / 2, 202, "Station name: waiting for RDS", C_SEP, C_CARD);
	if (b[0]) { if (gfx_text_w(&f_tiny, b) <= SAFE_W - 28) gfx_text_c(&f_tiny, SAFE_W / 2, 224, b, C_DIM, C_CARD); else text_fit(&f_tiny, 14, 224, b, C_DIM, C_CARD, 206); }
}
static void fm_draw_part(int full)
{
	char t[24], *p;
	if (full) {
		app_title("FM radio");
		gfx_round(83, 58, 54, 54, 14, C_PINK, C_BG);
		gfx_icon(95, 70, icons[IC_FM], ICON_SIZE, C_WHITE, C_PINK);
		gfx_text_c(&f_tiny, SAFE_W / 2, 254, "Up/Down: seek   P1/P2: 0.1 MHz", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, "0-9: type 1011 or 973   OK: on / off", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "SK2: stop, back to the radio", C_DIM, C_BG);
	}
	gfx_round(CARD_X, 120, CARD_W, 124, 14, C_CARD, C_BG);
	if (fm_chip == 0) {
		gfx_text_c(&f_small, SAFE_W / 2, 150, "The FM chip didn't answer", C_ORANGE, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 176, "Tools > Radio check shows the details", C_DIM, C_CARD);
		return;
	}
	if (fm_n) {	// typing: the digits so far, the decimal point before the last one
		int want = fm_dig[0] == '1' ? 4 : 3;	// the places still to type show as dashes
		p = t;
		for (int i = 0; i < want; i++) { if (i == want - 1) *p++ = '.'; *p++ = i < fm_n ? fm_dig[i] : '-'; }
		*p = 0;
	} else { p = put_u(t, fm_khz / 1000, 1, ' '); *p++ = '.'; p = put_u(p, (fm_khz % 1000) / 100, 1, '0'); }
	int w = gfx_text_w(&f_freq, t), x0 = (SAFE_W - w - 40) / 2;
	gfx_round(CARD_X + 4, 126, CARD_W - 8, 60, 10, C_CARD, C_CARD);
	gfx_text(&f_freq, x0, 130, t, fm_n ? C_ORANGE : fm_on ? C_TEXT : C_DIM, C_CARD);
	gfx_text(&f_small, x0 + w + 6, 150, "MHz", C_DIM, C_CARD);
	if (fm_on) {
		p = put_s(t, fm_stereo ? "Stereo   signal " : "Mono   signal ");
		put_u(p, (uint32_t)fm_rssi, 1, ' ');
	} else put_s(t, "Off");
	gfx_text_c(&f_small, SAFE_W / 2, 176, t, fm_on ? C_GREEN : C_DIM, C_CARD);
	fm_draw_rds();
}
static void fm_toggle(void)
{
	if (fm_on) { bcast_off(); fm_on = 0; radio_hold(0); }
	else {
		radio_hold(1);
		fm_on = bcast_on(fm_khz);
		fm_chip = fm_on;
		if (!fm_on) radio_hold(0);
	}
	if (screen == S_APP && app_id == A_FM) fm_draw_part(0);
	else if (screen == S_HOME) { home_name(); if (!fm_on && fm_chip == 0) toast("FM chip didn't answer"); }
	else toast(fm_on ? "FM radio on" : "FM radio off");
}

// The FM button (SK2, below PTT): a full switch, not a toggle in the background. Off: open the FM radio screen and
// play. On: stop and go back to the home screen.
static uint8_t fm_from_key;		// the FM screen was opened by the button: Back goes home, not to the apps
static void open_app(int id);
static void fm_button(void)
{
	if (!fm_on) {
		open_app(A_FM);
		fm_from_key = 1;
		fm_toggle();
		if (!fm_on) fm_draw_part(1);	// the chip didn't answer: the screen says so
	} else {
		fm_toggle();
		fm_from_key = 0;
		screen = S_HOME; home_draw();
	}
}

// The mode button (SK1, the first below PTT): Channel -> VFO FM -> SSB -> P25 -> DMR -> NXDN -> NXDN96 -> YSF -> M17 ->
// D-STAR -> dPMR -> Channel (1.1.3: the whole 1.1.1 cycle again; 1.1.2 had cut it to four modes).
// Each step keeps the frequency; the VFO's mode is Settings > Mode, so it is saved like any setting.
static int chan_zone(void)	// a zone with channels: the radio's own, else the first that has any; -1 none
{
	if (zone_len(radio_zone())) return radio_zone();
	for (int z = 0; z < zone_count(); z++) if (zone_len(z)) return z;
	return -1;
}
static void to_channels(void)
{
	int z = chan_zone();
	settings[SET_MODE].v = 0; settings_apply(SET_MODE);	// the VFO keeps FM for next time
	if (z < 0) { toast("No channels loaded"); return; }
	if (z == radio_zone()) radio_toggle_vfo(); else radio_select(z, 0);
}
static void mode_button(void)
{
	if (rv.scan) radio_scan(0);
	if (!radio_is_vfo()) {				// a channel: the VFO in FM on its frequency
		settings[SET_MODE].v = 0;
		radio_set_dmr(0, settings[SET_CC].v, settings[SET_TS].v + 1, TG_OF(settings[SET_TG].v));	// (on a channel: no retune)
		saved.v[SET_MODE] = 0; settings_dirty();
		radio_toggle_vfo();
	} else {
		// 1.1.3: every mode again, as in 1.1.1 (1.1.2's short cycle hid YSF, M17, D-STAR, dPMR and SSB: GitHub #12):
		// FM, SSB, P25, DMR, NXDN, NXDN96, YSF, M17, D-STAR, dPMR, then back to the channels
		static const int8_t next[10] = { 9, 2, 4, 1, 6, -1, 7, 8, 5, 3 };	// by Settings' Mode value
		int m = settings[SET_MODE].v;
		int nx = m >= 0 && m < 10 ? next[m] : 0;
		if (nx < 0) { to_channels(); home_draw(); return; }
		settings[SET_MODE].v = (uint8_t)nx;
		settings_apply(SET_MODE);
	}
	home_draw();			// the mode pill shows the new mode: no pop-up over the card
}

// ---- 1.1.2: sides A and B, as on the UV-32. * swaps them; each side keeps its own channel or VFO (frequency and
// mode). The side not in use shows in the small card on the home screen and is the one dual watch looks at.
// Kept in saved.x[140..150]: [140] 0xB1 when set, [141] 1 = VFO, [142] zone, [143..144] channel, [145..148] VFO Hz,
// [149] VFO mode, [150] 1 while B is in use
static void side_show_other(void)	// the other side's frequency and name to the home card and dual watch
{
	if (saved.x[140] != 0xB1) return;
	uint32_t hz; memcpy(&hz, &saved.x[145], 4);
	int z = saved.x[142], i = saved.x[143] | saved.x[144] << 8;
	if (!saved.x[141] && z < zone_count() && i < zone_len(z)) { const chan_t *c = zone_chan(z, i); radio_set_b(c->rx, c->name[0] ? c->name : "CHANNEL"); }
	else if (hz) radio_set_b(hz, "VFO");
}
static void ab_swap(void)
{
	if (rv.scan) radio_scan(0);
	// what this side is on now
	uint8_t was_vfo = (uint8_t)radio_is_vfo(), was_z = (uint8_t)radio_zone(), was_mode = (uint8_t)settings[SET_MODE].v;
	int was_i = radio_index(); uint32_t was_hz = rv.hz;
	// the other side (first time: the dual watch channel, so B starts somewhere useful)
	int vfo, z, i, mode; uint32_t hz;
	if (saved.x[140] == 0xB1) { vfo = saved.x[141]; z = saved.x[142]; i = saved.x[143] | saved.x[144] << 8; memcpy(&hz, &saved.x[145], 4); mode = saved.x[149]; }
	else { vfo = 0; z = 0; i = saved.b_idx < 40 ? saved.b_idx : 11; hz = 0; mode = 0; }
	if (vfo || z >= zone_count() || i >= zone_len(z)) {
		if (!hz) hz = rv.hz;
		settings[SET_MODE].v = mode <= 9 ? mode : 0; settings_apply(SET_MODE);
		radio_vfo(hz);
	} else {
		radio_select(z, i);
	}
	saved.x[140] = 0xB1; saved.x[141] = was_vfo; saved.x[142] = was_z;
	saved.x[143] = (uint8_t)was_i; saved.x[144] = (uint8_t)(was_i >> 8); memcpy(&saved.x[145], &was_hz, 4); saved.x[149] = was_mode;
	saved.x[150] = side_b_now() ? 0 : 1;
	settings_dirty();
	side_show_other();
	home_draw();
	toast(side_b_now() ? "Side B" : "Side A");
}
// * on the home screen: a press swaps A and B (on release), a hold (0.8 s) is the monitor, as before
static int star_wait, star_fired;
static void star_tick(uint32_t ms)
{
	static uint32_t t;
	if (!star_wait) { t = 0; return; }
	if (screen != S_HOME) { star_wait = 0; return; }
	if (raw_key == K_STAR) {
		if (!star_fired && (t += ms) >= 800) { star_fired = 1; radio_monitor(!radio_monitoring()); home_pills(); }
		return;
	}
	star_wait = 0;
	if (!star_fired) ab_swap();
}

// ---- dual watch ----
static int dual_b = 11;		// WaveX zone index for side B (GMRS 1)
static void dual_draw(void)
{
	char t[32], *p;
	app_title("Dual watch");
	gfx_round(83, 58, 54, 54, 14, C_ORANGE, C_BG);
	gfx_icon(95, 70, icons[IC_DUAL], ICON_SIZE, C_WHITE, C_ORANGE);
	gfx_round(CARD_X, 122, CARD_W, 120, 14, C_CARD, C_BG);
	gfx_text(&f_small, 16, 130, "SIDE A", C_DIM, C_CARD);
	p = put_s(t, rv.name); p = put_s(p, "  "); put_freq(p, rv.hz, 3);
	gfx_text(&f_med, 16, 148, t, C_TEXT, C_CARD);
	gfx_text(&f_small, 16, 180, "SIDE B  (Up/Down)", C_DIM, C_CARD);
	const chan_t *c = zone_chan(0, dual_b);
	p = put_s(t, c->name); p = put_s(p, "  "); put_freq(p, c->rx, 3);
	gfx_text(&f_med, 16, 198, t, C_TEXT, C_CARD);
	gfx_text_c(&f_med, SAFE_W / 2, 252, radio_dual_on() ? "Dual watch ON" : "Dual watch off", radio_dual_on() ? C_GREEN : C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 284, "OK: on / off", C_DIM, C_BG);
}

static int have_pos(void) { return gps.fix || saved.last_lat != 0x7FFFFFFF; }

// ---- repeaters: nearest first (GPS), OK listens with the offset and tone set ----
static void rpt_row(int i, char *a, char *b)
{
	const chan_t *c = zone_chan(ZONE_RPT, i);
	int n = 0;
	while (c->name[n] && c->name[n] != ' ' && n < 7) { a[n] = c->name[n]; n++; }	// the callsign
	a[n] = 0;
	char *p = put_freq(b, c->rx, 3);
	p = put_s(p, c->tx > c->rx ? "+ " : "- ");
	uint32_t mi10 = (uint32_t)radio_repeater_km10(i) * 621 / 1000;	// 0.1 mile
	if (have_pos()) { p = put_u(p, mi10 / 10, 1, ' '); put_s(p, "mi"); }
	else if (c->rx_tone && !(c->rx_tone & 0x8000)) put_fix(p, c->rx_tone, 1);
}
static void repeaters_open(void)
{
	if (gps.fix) radio_sort_repeaters(gps.lat_e5, gps.lon_e5);
	else if (saved.last_lat != 0x7FFFFFFF) radio_sort_repeaters(saved.last_lat, saved.last_lon);
	list_set(zone_len(ZONE_RPT), 0, rpt_row);
	lst_small = 1;
}
static void repeaters_draw(void)
{
	list_draw("Repeaters", "");
	if (!lst_n) {
		gfx_round(CARD_X, 60, CARD_W, 120, 14, C_CARD, C_BG);
		gfx_text_c(&f_med, SAFE_W / 2, 78, "No repeaters yet", C_TEXT, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 110, "Load the ones for your area", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 126, "from wavexradio.com/dm32", C_CYAN, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 142, "(My radio > Repeaters)", C_DIM, C_CARD);
	}
	if (lst_n) {			// the selected one's town and tone under the list
		const chan_t *c = zone_chan(ZONE_RPT, lst_i);
		char t[32], *p = put_s(t, c->name);
		if (c->rx_tone & 0x8000) { p = put_s(p, "  D"); uint16_t o = c->rx_tone & 0x1FF; *p++ = (char)('0' + (o >> 6 & 7)); *p++ = (char)('0' + (o >> 3 & 7)); *p++ = (char)('0' + (o & 7)); *p++ = c->rx_tone & 0x4000 ? 'I' : 'N'; *p = 0; }
		else if (c->rx_tone) { p = put_s(p, "  T"); put_fix(p, c->rx_tone, 1); }
		gfx_fill(0, 276, SAFE_W, 34, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 276, t, C_CYAN, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 292, gps.fix ? "Nearest first   OK: listen and talk" : have_pos() ? "From your last GPS position" : "No position yet: listed by area", C_DIM, C_BG);
	}
}

// ---- recent: every signal heard ----
static void recent_row(int i, char *a, char *b)
{
	const recent_t *r = &recent[i];
	int h = r->hour;
	if (!settings[SET_HOURS].v) h = h % 12 ? h % 12 : 12;
	char *p = put_u(a, (uint32_t)h, 1, ' '); *p++ = ':'; p = put_u(p, r->minute, 2, '0'); *p++ = ' ';
	strncpy(p, r->name, 8); p[8] = 0;
	p = put_freq(b, r->hz, 3); p = put_s(p, " ");
	p = put_u(p, r->secs, 1, ' '); put_s(p, "s");
}
static void recent_draw(void) { list_draw("Recent", recent_n ? (recent[lst_i].src ? "OK: go there   #: call this ID" : "OK: go to that frequency") : ""); if (!recent_n) empty_card(IC_RECENT, C_ORANGE, "Nothing heard yet", "Signals the radio hears show here"); }

// ---- distance on the ground, flat-earth (fine for radio range): 0.1 miles ----
static uint32_t isqrt64(uint64_t v) { uint64_t r = 0, b = (uint64_t)1 << 62; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return (uint32_t)r; }
static uint32_t miles10(int32_t la, int32_t lo)
{
	int64_t dy = (int64_t)(la - gps.lat_e5) * 1112 / 1000;				// metres
	int64_t dx = (int64_t)(lo - gps.lon_e5) * 1112 / 1000 * (int64_t)(m_cos(gps.lat_e5 / 1e5 * M_PI_D / 180.0) * 1000.0) / 1000;	// 1.1.3: cos(your latitude)
	return isqrt64((uint64_t)(dx * dx + dy * dy)) * 10 / 1609;
}

// ---- APRS: stations heard, beacons, your callsign ----
static const char *const v_beacon[] = { "Off", "5 min", "10 min", "30 min", "After TX", "Smart" };
static int call_edit, call_len, tap_key, tap_n;
static uint32_t tap_ms;
static void aprs_row(int i, char *a, char *b)
{
	const station_t *st = &stations[i];
	strcpy(a, st->call);
	if (st->lat_e5 != 0x7FFFFFFF && gps.fix) { uint32_t m = miles10(st->lat_e5, st->lon_e5); char *p = put_u(b, m / 10, 1, ' '); *p++ = '.'; p = put_u(p, m % 10, 1, '0'); put_s(p, " mi"); }
	else { int h = st->hour; if (!settings[SET_HOURS].v) h = h % 12 ? h % 12 : 12; char *p = put_u(b, (uint32_t)h, 1, ' '); *p++ = ':'; put_u(p, st->minute, 2, '0'); }
}
// ---- 1.1.3: the APRS map (0 in the APRS app): the stations heard around you, north up, with range rings ----
static void circle(int cx, int cy, int d, color_t c, color_t bg);	// (calls.inc)
static int aprs_map, aprs_range;	// aprs_range: index into map_km (0: automatic)
static const uint16_t map_km[] = { 0, 1, 2, 5, 10, 20, 50, 100, 200, 500 };
#define MAP_CX (SAFE_W / 2)
#define MAP_CY 166
#define MAP_R 96
static void aprs_map_draw(void)
{
	char t[32], *p;
	app_title("APRS map");
	gfx_fill(0, 52, SAFE_W, 268, C_BG);
	int have = gps.fix || saved.last_lat != 0x7FFFFFFF;
	int32_t mla = gps.fix ? gps.lat_e5 : saved.last_lat, mlo = gps.fix ? gps.lon_e5 : saved.last_lon;
	if (!have) { empty_card(IC_GPS, C_BLUE, "No position yet", "The map needs a GPS fix"); gfx_text_c(&f_tiny, SAFE_W / 2, 288, "0: the list", C_DIM, C_BG); return; }
	double kx = 111.32 * m_cos(mla / 1e5 * M_PI_D / 180.0), ky = 111.32;	// km per degree
	int km = aprs_range ? map_km[aprs_range] : 0;
	if (!km) {				// automatic: the farthest station with a position, rounded up
		double far = 0;
		for (int i = 0; i < nstations; i++) {
			if (stations[i].lat_e5 == 0x7FFFFFFF) continue;
			double dx = (stations[i].lon_e5 - mlo) / 1e5 * kx, dy = (stations[i].lat_e5 - mla) / 1e5 * ky, d = m_sqrt(dx * dx + dy * dy);
			if (d > far) far = d;
		}
		km = 500;
		for (int i = 1; i < (int)(sizeof map_km / sizeof map_km[0]); i++) if (map_km[i] >= far) { km = map_km[i]; break; }
	}
	// the rings: full range and half, 32 segments each; a cross through you
	for (int r = 1; r <= 2; r++) {
		int rad = MAP_R * r / 2, px = MAP_CX + rad, py = MAP_CY;
		for (int k = 1; k <= 32; k++) {
			double a = k * 2.0 * M_PI_D / 32.0;
			int x = MAP_CX + (int)(rad * m_cos(a)), y = MAP_CY - (int)(rad * m_sin(a));
			line(px, py, x, y, 1, C_SEP); px = x; py = y;
		}
	}
	line(MAP_CX - MAP_R, MAP_CY, MAP_CX + MAP_R, MAP_CY, 1, C_GROUP);
	line(MAP_CX, MAP_CY - MAP_R, MAP_CX, MAP_CY + MAP_R, 1, C_GROUP);
	gfx_text_c(&f_tiny, MAP_CX, MAP_CY - MAP_R - 14, "N", C_RED, C_BG);
	int imp = settings[SET_HOURS].v == 0;	// 12-hour clock: miles (the US), else km
	p = put_u(t, imp ? (uint32_t)(km * 621 / 1000 ? km * 621 / 1000 : 1) : (uint32_t)km, 1, ' '); put_s(p, imp ? " mi" : " km");
	gfx_text(&f_tiny, MAP_CX + MAP_R - 30, MAP_CY + 4, t, C_DIM, C_BG);
	circle(MAP_CX, MAP_CY, 7, C_CYAN, C_BG);	// you
	int shown = 0;
	for (int i = nstations - 1; i >= 0; i--) {	// the selected one last, on top
		int j = i == 0 ? lst_i : (i == lst_i ? 0 : i);
		const station_t *st = &stations[j];
		if (st->lat_e5 == 0x7FFFFFFF) continue;
		double dx = (st->lon_e5 - mlo) / 1e5 * kx, dy = (st->lat_e5 - mla) / 1e5 * ky;
		int x = MAP_CX + (int)(dx * MAP_R / km), y = MAP_CY - (int)(dy * MAP_R / km);
		if (x < 4 || x > SAFE_W - 4 || y < 44 || y > 266) continue;
		color_t c = j == lst_i ? C_ORANGE : C_GREEN;
		circle(x, y, j == lst_i ? 8 : 6, c, C_BG);
		char cs[8]; strncpy(cs, st->call, 7); cs[7] = 0;
		int w = gfx_text_w(&f_tiny, cs), tx = x + 6 + w > SAFE_W ? x - 6 - w : x + 6;
		gfx_text(&f_tiny, tx, y - 6, cs, j == lst_i ? C_TEXT : C_DIM, C_BG);
		shown++;
	}
	if (nstations && lst_i < nstations) {
		const station_t *st = &stations[lst_i];
		p = put_s(t, st->call);
		if (st->lat_e5 != 0x7FFFFFFF && gps.fix) { uint32_t m = miles10(st->lat_e5, st->lon_e5); p = put_s(p, "  "); p = put_u(p, m / 10, 1, ' '); *p++ = '.'; p = put_u(p, m % 10, 1, '0'); put_s(p, " mi"); }
		gfx_text_c(&f_small, SAFE_W / 2, 270, t, C_TEXT, C_BG);
	} else if (!shown) gfx_text_c(&f_small, SAFE_W / 2, 270, "No positions heard yet", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 292, aprs_range ? "P1 P2: station  Up Dn: range  0: list" : "P1 P2: station  Up Dn: range (auto)", C_DIM, C_BG);
}
static void aprs_draw(void)
{
	char t[40], *p;
	if (call_edit) {
		app_title("Your callsign");
		gfx_round(CARD_X, 70, CARD_W, 60, 14, C_CARD, C_BG);
		p = put_s(t, saved.call); p = put_s(p, "-"); put_u(p, saved.ssid, 1, ' ');
		gfx_text_c(&f_big, SAFE_W / 2, 84, saved.call[0] ? t : "(none)", C_TEXT, C_CARD);
		gfx_text_c(&f_small, SAFE_W / 2, 150, "Keys type letters like a phone:", C_DIM, C_BG);
		gfx_text_c(&f_small, SAFE_W / 2, 172, "2 = A B C 2, press again to cycle", C_DIM, C_BG);
		gfx_text_c(&f_small, SAFE_W / 2, 204, "Back: delete    P1/P2: SSID", C_DIM, C_BG);
		gfx_text_c(&f_small, SAFE_W / 2, 226, "OK: done", C_DIM, C_BG);
		return;
	}
	if (aprs_map) { aprs_map_draw(); return; }	// 1.1.3
	list_draw("APRS", "");
	lst_small = 1;
	if (!nstations) { char lt[24], *q = put_s(lt, "Listening on "); put_freq(q, radio_aprs_hz(), 3); empty_card(IC_APRS, C_GREEN, lt, "Stations show here when heard"); }
	gfx_fill(0, 268, SAFE_W, 42, C_BG);
	p = put_s(t, saved.call[0] ? saved.call : "No callsign"); p = put_s(p, "   beacon "); put_s(p, saved.beacon && saved.beacon < 6 ? v_beacon[saved.beacon] : "off");
	gfx_text_c(&f_tiny, SAFE_W / 2, 270, t, C_CYAN, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 288, "P2: beacon  #: timer  *: call  0: map", C_DIM, C_BG);	// 1.1.3: 0 the map
}
// 1.1.3: the APRS app puts the radio back where it was when it closes (GitHub #67: the VFO stayed on 144.390)
static int aprs_moved, aprs_pv, aprs_pz, aprs_pi; static uint32_t aprs_ph;
static void aprs_restore(void)
{
	if (!aprs_moved) return;
	aprs_moved = 0;
	if (rf.hz != radio_aprs_hz()) return;		// tuned elsewhere meanwhile: leave it there
	if (aprs_pv) radio_vfo(aprs_ph); else radio_select(aprs_pz, aprs_pi);
}
static void aprs_open(void)
{
	call_edit = 0;
	if (rf.hz != radio_aprs_hz()) {			// the APRS frequency (Settings > APRS frequency)
		if (!aprs_moved) { aprs_moved = 1; aprs_pv = radio_is_vfo(); aprs_pz = radio_zone(); aprs_pi = radio_index(); aprs_ph = rv.hz; }
		radio_vfo(radio_aprs_hz());
	}
	radio_decoders(DEC_APRS);
	list_set(nstations, 0, aprs_row);
	lst_small = 1;
}
static void call_type(int k)		// phone-style letters on the digit keys
{
	static const char *const keys[10] = { "0", "1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };
	int d = k - K_0;
	if (k == tap_key && tap_ms < 1200 && call_len > 0) { tap_n++; call_len--; }
	else tap_n = 0;
	if (call_len >= 9) return;
	const char *c = keys[d];
	saved.call[call_len++] = c[tap_n % (int)strlen(c)];
	saved.call[call_len] = 0;
	tap_key = k; tap_ms = 0;
}

// ---- pager: POCSAG pages on a pager frequency ----
// 1.2: DAPNET's 439.9875 (amateur paging, Europe and beyond) and the frequency you were on (tune the VFO to your local
// pager frequency, then open the app), and your channel back when the app closes, as APRS does (Discord: where is the
// POCSAG frequency?)
static const uint32_t pager_hz[] = { 152007500, 152240000, 157450000, 158100000, 163250000, 439987500, 0 };
#define NPAGER ((int)(sizeof pager_hz / sizeof pager_hz[0]))
static int pager_i, pg_moved, pg_pv, pg_pz, pg_pi; static uint32_t pg_ph;
static uint32_t pager_freq(int i) { return pager_hz[i] ? pager_hz[i] : pg_ph ? pg_ph : pager_hz[0]; }
static void pager_restore(void)
{
	if (!pg_moved) return;
	pg_moved = 0;
	if (rf.hz != pager_freq(pager_i)) return;	// tuned elsewhere meanwhile: leave it there
	if (pg_pv) radio_vfo(pg_ph); else radio_select(pg_pz, pg_pi);
}
static int page_view = -1;
static void pager_row(int i, char *a, char *b)
{
	const page_t *pg = &pages[i];
	char *p = put_u(a, pg->ric, 1, ' '); (void)p;
	int h = pg->hour; if (!settings[SET_HOURS].v) h = h % 12 ? h % 12 : 12;
	p = put_u(b, (uint32_t)h, 1, ' '); *p++ = ':'; put_u(p, pg->minute, 2, '0');
}
static void pager_draw(void)
{
	char t[48], *p;
	if (page_view >= 0 && page_view < npages) {
		const page_t *pg = &pages[page_view];
		app_title("Page");
		gfx_round(CARD_X, 52, CARD_W, 200, 14, C_CARD, C_BG);
		p = put_s(t, "RIC "); p = put_u(p, pg->ric, 1, ' '); p = put_s(p, pg->func == 0 ? "  numeric  " : "  text  "); p = put_u(p, (uint32_t)pg->baud * 100 + (pg->baud == 5 ? 12 : 0), 1, ' '); put_s(p, " bd");
		gfx_text(&f_small, 14, 60, t, C_DIM, C_CARD);
		for (int l = 0; l < 4; l++) {		// the text, 13 characters a line
			int a0 = l * 13; if (a0 >= (int)strlen(pg->text)) break;
			strncpy(t, pg->text + a0, 13); t[13] = 0;
			gfx_text(&f_med, 14, 90 + l * 30, t, C_TEXT, C_CARD);
		}
		gfx_text_c(&f_tiny, SAFE_W / 2, 288, "Back: the list", C_DIM, C_BG);
		return;
	}
	list_draw("Pager", "");
	if (!npages) empty_card(IC_PAGER, C_PURPLE, "Listening for pages", "POCSAG pages show here");
	gfx_fill(0, 268, SAFE_W, 42, C_BG);
	p = put_freq(t, rv.hz, 4); p = put_s(p, pager_hz[pager_i] == 439987500 ? " DAPNET  syncs " : !pager_hz[pager_i] ? " yours  syncs " : " MHz   syncs "); put_u(p, pocsag_syncs, 1, ' ');
	gfx_text_c(&f_tiny, SAFE_W / 2, 270, t, C_CYAN, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 288, "P1/P2: pager channel   OK: read", C_DIM, C_BG);
}
static void pager_open(void)
{
	page_view = -1;
	if (!pg_moved) { pg_moved = 1; pg_pv = radio_is_vfo(); pg_pz = radio_zone(); pg_pi = radio_index(); pg_ph = rv.hz; }
	radio_vfo(pager_freq(pager_i));
	radio_decoders(DEC_PAGER);
	list_set(npages, 0, pager_row);
}

// ---- satellites: next passes, live look angles, Doppler-corrected tuning ----
static int sat_view = -1, sat_tuned;
static double jd_now(void)
{
	return jd_of(2000 + gps.year, gps.month, gps.day, gps.hour, gps.minute, gps.second);
}
static double obs_lat(void) { return gps.fix ? gps.lat_e5 / 1e5 : saved.last_lat / 1e5; }
static double obs_lon(void) { return gps.fix ? gps.lon_e5 / 1e5 : saved.last_lon / 1e5; }
static char *put_local(char *p, double jd)	// a time as local h:mm
{
	double utc_min = (jd + 0.5 - (double)(long long)(jd + 0.5)) * 1440.0;
	int z = settings[SET_TZ].v;
	int m = (int)(utc_min + 0.5) + (z < NTZ ? tz_min[z] : 0) + lt_dst * 60;
	m = ((m % 1440) + 1440) % 1440;
	int h = m / 60;
	if (!settings[SET_HOURS].v) h = h % 12 ? h % 12 : 12;
	p = put_u(p, (uint32_t)h, 1, ' '); *p++ = ':';
	return put_u(p, (uint32_t)(m % 60), 2, '0');
}
static void sat_row(int i, char *a, char *b)
{
	strcpy(a, satdefs[i].name);
	if (!gps.have_time || !have_pos()) { put_s(b, "needs GPS"); return; }
	look_t L;
	look(&sats[i], jd_now(), obs_lat(), obs_lon(), 0.05, &L);
	char *p = b;
	if (L.el > 0) { p = put_s(p, "UP "); p = put_u(p, (uint32_t)L.el, 1, ' '); put_s(p, " deg"); return; }
	const pass_t *ps = &passes[i];
	if (ps->state == 2) { p = put_local(p, ps->rise_jd); p = put_s(p, "  "); p = put_u(p, (uint32_t)ps->max_el, 1, ' '); put_s(p, " deg"); }
	else put_s(p, ps->state == 3 ? "none today" : "...");
}
static void sat_detail(int full)
{
	char t[40], *p;
	const satdef_t *d = &satdefs[sat_view];
	if (full) {
		app_title(d->name);
		gfx_round(CARD_X, 52, CARD_W, 214, 14, C_CARD, C_BG);
	}
	if (!gps.have_time || !have_pos()) { gfx_text_c(&f_small, SAFE_W / 2, 120, "Needs a GPS fix once", C_DIM, C_CARD); return; }
	look_t L;
	look(&sats[sat_view], jd_now(), obs_lat(), obs_lon(), 0.05, &L);
	gfx_fill(10, 58, 200, 204, C_CARD);
	p = put_s(t, "Az "); p = put_u(p, (uint32_t)L.az, 1, ' '); p = put_s(p, "   El ");
	if (L.el < 0) { *p++ = '-'; p = put_u(p, (uint32_t)(-L.el), 1, ' '); } else p = put_u(p, (uint32_t)L.el, 1, ' ');
	gfx_text(&f_big, 16, 60, t, L.el > 0 ? C_GREEN : C_TEXT, C_CARD);
	p = put_u(t, (uint32_t)L.range_km, 1, ' '); p = put_s(p, " km   ");
	int rr = (int)(L.rate_kms * 1000); p = put_s(p, rr < 0 ? "-" : "+"); p = put_u(p, (uint32_t)(rr < 0 ? -rr : rr), 1, ' '); put_s(p, " m/s");
	gfx_text(&f_small, 16, 96, t, C_DIM, C_CARD);
	uint32_t dn = doppler(d->down, L.rate_kms, 0), up = doppler(d->up, L.rate_kms, 1);
	p = put_s(t, "RX "); put_freq(p, dn, 4);
	gfx_text(&f_med, 16, 124, t, C_TEXT, C_CARD);
	p = put_s(t, "TX "); p = put_freq(p, up, 4);
	if (d->tone) { p = put_s(p, " T"); put_fix(p, d->tone, 1); }
	gfx_text(&f_med, 16, 150, t, C_TEXT, C_CARD);
	const pass_t *ps = &passes[sat_view];
	if (ps->state == 2) {
		p = put_s(t, "Pass "); p = put_local(p, ps->rise_jd); p = put_s(p, " - "); p = put_local(p, ps->set_jd);
		p = put_s(p, "  "); p = put_u(p, (uint32_t)ps->max_el, 1, ' '); put_s(p, " deg");
		gfx_text(&f_small, 16, 182, t, C_CYAN, C_CARD);
	}
	gfx_text(&f_small, 16, 206, d->note, C_DIM, C_CARD);
	gfx_text(&f_small, 16, 232, sat_tuned ? "Tuned: follows Doppler" : "OK: tune the radio", sat_tuned ? C_GREEN : C_ORANGE, C_CARD);
	if (sat_tuned && !rv.tx) {		// keep the radio on the corrected frequencies
		static uint32_t last_dn;
		if (dn > last_dn + 400 || dn + 400 < last_dn) { radio_split(dn, up, d->tone); last_dn = dn; }
	}
}
static void sats_draw(void)
{
	if (sat_view >= 0) { sat_detail(1); return; }
	list_draw("Satellites", "OK: pass details and tuning");
}

// ---- contacts: your DMR ID, then the talkgroups (OK calls one on the VFO in DMR) ----
static int id_edit;
static uint32_t id_val;
// Contacts: your IDs first (DMR / P25 ID, NXDN ID, NXDN talk group, NXDN RAN), then the talk groups
#define C_IDS 9
static const char *const id_title[C_IDS] = { "My DMR ID", "My NXDN ID", "NXDN talk group", "NXDN RAN", "My MDC ID", "Emergency calls", "DMR privacy", "Privacy key", "Encrypt my TX" };
static const char *const id_help[C_IDS] = { "Your 7-digit ID (radioid.net); P25 too", "1 to 65519", "1 to 65519", "0 to 63", "1 to 65535 (sent as 4 hex digits)", "", "", "Basic: 1-255. 16-bit: 0-65535. Others: key ID", "" };
static const uint32_t id_max[C_IDS] = { 16777215u, 65519u, 65519u, 63u, 65535u, 1u, 0, 65535u, 1u };
// DMR privacy (crypt.h) in saved.x: [64] type, [65..66] basic key, [67] key ID, [68..99] key (the PC page), [100] encrypt TX
void ui_crypt_apply(void)
{
	crypt_set(saved.x[64], (uint16_t)(saved.x[65] << 8 | saved.x[66]), saved.x[67], &saved.x[68], saved.x[100]);
}
void ui_reapply(void) { analog_apply(); ui_crypt_apply(); }
static int key_present(void) { for (int i = 0; i < 32; i++) if (saved.x[68 + i]) return 1; return 0; }
static uint32_t id_get(int k)
{
	switch (k) {
	case 0: return radio_dmr_id();
	case 1: return saved.nxdn_id ? saved.nxdn_id : 1;
	case 2: return saved.nxdn_tg ? saved.nxdn_tg : 1;
	case 3: return saved.nxdn_ran ? saved.nxdn_ran : 1;
	default: { uint32_t m = (uint32_t)(saved.x[0] << 8 | saved.x[1]); return m ? m : 1; }
	}
}
static void contact_row(int i, char *a, char *b)
{
	if (i == 5) { put_s(a, id_title[i]); put_s(b, dmr_emergency ? "ON" : "Off"); return; }
	if (i == 6) { put_s(a, id_title[i]); put_s(b, priv_names[crypt_type()]); return; }
	if (i == 7) {
		int t = crypt_type(); put_s(a, t == PRIV_BASIC || t == PRIV_ANYTONE ? "Privacy key" : "Key ID");
		if (t == PRIV_OFF) put_s(b, "-");
		else if (t == PRIV_BASIC || t == PRIV_ANYTONE) put_u(b, (uint32_t)(saved.x[65] << 8 | saved.x[66]), 1, ' ');
		else { char *p = put_u(b, saved.x[67], 1, ' '); put_s(p, key_present() ? "  key set" : "  no key (PC page)"); }
		return;
	}
	if (i == 8) { put_s(a, id_title[i]); put_s(b, crypt_tx_on() ? "ON" : "Off"); return; }
	if (i < C_IDS) {
		put_s(a, id_title[i]);
		if (i == 0 && !radio_dmr_id()) put_s(b, "not set"); else put_u(b, id_get(i), 1, ' ');
		return;
	}
	put_u(a, tgs[i - C_IDS].id, 1, ' ');
	put_s(b, tgs[i - C_IDS].name);
}
static void contacts_draw(void)
{
	if (id_edit) {
		char t[16];
		app_title(id_title[id_edit - 1]);
		gfx_round(CARD_X, 80, CARD_W, 60, 14, C_CARD, C_BG);
		if (id_val) put_u(t, id_val, 1, ' '); else put_s(t, "-");
		gfx_text_c(&f_big, SAFE_W / 2, 94, t, C_TEXT, C_CARD);
		gfx_text_c(&f_small, SAFE_W / 2, 160, id_help[id_edit - 1], C_DIM, C_BG);
		gfx_text_c(&f_small, SAFE_W / 2, 184, "Back: delete    OK: save", C_DIM, C_BG);
		return;
	}
	list_draw("Contacts", "OK: call it on the VFO (DMR)");
}

// ---- tools > radio check: what the chips report, for photos ----
static void radiochk_draw(int full)
{
	char t[32], *p;
	if (full) app_title("Radio check");
	gfx_round(CARD_X, 48, CARD_W, 262, 14, C_CARD, C_BG);
	int y = 52;
	p = put_s(t, "RF section ");
	put_s(p, rf.section == 'A' ? "A  FD6818" : rf.section == 'B' ? "B  FD6818B" : "- (no lock: no TX)");
	if (rf.chip_id && rf.chip_id != 0x4819 && rf.chip_id != 0x4829) {	// an ID neither chip gives: shown for a report
		static const char hx[] = "0123456789ABCDEF"; char *q = t + strlen(t);
		q = put_s(q, "  ID "); for (int k = 12; k >= 0; k -= 4) *q++ = hx[(rf.chip_id >> k) & 15]; *q = 0;
	}
	gfx_text(&f_small, 16, y, t, rf.section == '-' ? C_RED : C_TEXT, C_CARD); y += 24;
	p = put_s(t, "Signal "); p = put_s(p, rf.dbm < 0 ? "-" : ""); p = put_u(p, (uint32_t)(rf.dbm < 0 ? -rf.dbm : rf.dbm), 1, ' ');
	p = put_s(p, "  quiet "); p = put_s(p, rf.quiet < 0 ? "-" : ""); p = put_u(p, (uint32_t)(rf.quiet < 0 ? -rf.quiet : rf.quiet), 1, ' ');	// 1.1.3
	p = put_s(p, "  raw "); put_u(p, rf.rssi_raw, 1, ' ');
	text_fit(&f_small, 16, y, t, C_TEXT, C_CARD, 206); y += 24;
	p = put_s(t, "Noise "); p = put_u(p, rf.noise, 1, ' '); p = put_s(p, rf.open ? "  open" : "  closed");
	gfx_text(&f_small, 16, y, t, rf.open ? C_GREEN : C_TEXT, C_CARD); y += 24;
	static const char hx[] = "0123456789ABCDEF";
	uint32_t id = flash_id();
	p = put_s(t, "Flash ");
	for (int i = 20; i >= 0; i -= 4) *p++ = hx[(id >> i) & 15];
	p = put_s(p, "  IDs "); p = put_u(p, iddb_count(), 1, ' ');	// the DMR ID database
	*p = 0;
	gfx_text(&f_small, 16, y, t, id ? C_TEXT : C_RED, C_CARD); y += 24;
	p = put_s(t, "Z"); p = put_u(p, (uint32_t)codeplug_found(), 1, ' ');
	if (cal_page()) { static const char hx[] = "0123456789ABCDEF"; p = put_s(p, " Cal "); for (int i = 16; i >= 0; i -= 4) *p++ = hx[(cal_page() >> i) & 15]; p = put_s(p, " rx"); p = put_u(p, cal_rx_adjust(), 1, ' '); *p++ = '/'; put_u(p, cal_tx_center() + 384u, 1, ' '); }	// 1.1.2: stored / old guess
	else put_s(p, "  Cal: none");
	text_fit(&f_small, 16, y, t, cal_page() ? C_TEXT : C_RED, C_CARD, 206); y += 24;
	p = put_s(t, "PA L/M/H "); p = put_u(p, cal_drive(rf.hz, 0), 1, ' '); *p++ = '/'; p = put_u(p, cal_drive(rf.hz, 1), 1, ' '); *p++ = '/';
	put_u(p, cal_drive(rf.hz, 2), 1, ' ');
	gfx_text(&f_tiny, 16, y + 2, t, C_TEXT, C_CARD); y += 20;
	p = put_s(t, "FM ");
	p = put_s(p, fm_chip < 0 ? "-" : fm_chip ? "ok" : "none");
	p = put_s(p, "  Cable "); p = put_u(p, port_rx_count(), 1, ' ');	// 1.1.1: bytes heard on the cable
	p = put_s(p, " ok"); p = put_u(p, port_frames_ok(), 1, ' ');	// 1.1.2: PC frames taken, and errors (bad checksums,
	if (port_errors()) { p = put_s(p, " err"); p = put_u(p, port_errors(), 1, ' '); }	// overruns, framing, breaks)
	if (board_uart_div != 45) { p = put_s(p, " "); p = put_u(p, board_sys_mhz, 1, ' '); p = put_s(p, "/"); p = put_u(p, board_uart_div, 1, ' '); }	// the clock / divisor, when odd
	*p = 0;
	gfx_fill(16, y, 206, 22, C_CARD);
	text_fit(&f_small, 16, y, t, fm_chip == 0 ? C_RED : board_uart_div != 45 || port_errors() ? C_ORANGE : C_TEXT, C_CARD, 206); y += 24;
	p = put_s(t, "Battery ADC "); p = put_u(p, (uint32_t)(rv.battery_raw < 0 ? 0 : rv.battery_raw), 1, ' ');
	p = put_s(p, "  DSP "); p = put_u(p, dsp_load, 1, ' '); put_s(p, "%  ");
	gfx_text(&f_small, 16, y, t, C_TEXT, C_CARD); y += 24;
	p = put_s(t, "Freq "); p = put_freq(p, rf.hz, 4); p = put_s(p, "  no-lock "); put_u(p, rf.pll_fail, 1, ' ');
	gfx_text(&f_small, 16, y, t, C_TEXT, C_CARD); y += 24;
	gfx_fill(10, y, 200, 20, C_CARD);
	{ char ct[64]; p = put_s(ct, "Codec: "); strncpy(p, codec_status(), 50); p[50] = 0;
	  text_fit(&f_tiny, 16, y + 2, ct, codec_ready() ? C_GREEN : C_ORANGE, C_CARD, 206); }
	uint32_t ns; int st = settings_state(&ns);
	p = put_s(t, "Settings: ");
	if (crash_log.magic == CRASH_MAGIC && crash_log.count) {	// 1.1: the last crash, for a report
		static const char hx[] = "0123456789ABCDEF";
		p = put_s(t, "Crash "); p = put_u(p, crash_log.count, 1, ' '); p = put_s(p, "x  v"); p = put_u(p, crash_log.vec, 1, ' '); p = put_s(p, " at ");
		for (int i = 28; i >= 0; i -= 4) *p++ = hx[(crash_log.pc >> i) & 15];
		*p = 0; st = 0;
	} else if (st < 0) put_s(p, "loaded, none saved yet");
	else { p = put_s(p, st ? "saved OK (" : "SAVE FAILED ("); p = put_u(p, ns, 1, ' '); put_s(p, ")"); }
	gfx_fill(16, y + 22, 200, 16, C_CARD);
	gfx_text(&f_tiny, 16, y + 22, t, st == 0 ? C_RED : C_DIM, C_CARD);
}

#include "wx11.inc"

// ---- SSTV. The picture (sstv.c) is drawn line by line as it comes, 220 x 176 below the title; it isn't kept
// in RAM (there is no room), so it stays only while this app is open. Its frequency is kept in saved.x[60..63]
// (u32 Hz, 0: the default 145.800, the ISS). Digits type another one ("4340" or "434*0" = 434.000), OK keeps it.
#define SSTV_Y 52
static char sstv_buf[12]; static int sstv_typing, sstv_fresh;
static uint32_t sstv_hz(void)
{
	uint32_t v; memcpy(&v, &saved.x[60], 4);
	return v >= 16000000 && v <= rf_rx_max() ? v : 145800000u;
}
void sstv_row(const uint16_t *px, int y0, int y1)	// (sstv.c) rows of the picture, straight to the panel
{
	if (y0 >= 0 && y1 <= SSTV_H) net_sstv_row(px, y0, y1);	// the computer's page too (Network on the cable)
	if (screen != S_APP || app_id != A_SSTV || y0 < 0 || y1 > SSTV_H) return;
	disp_window(SAFE_X, SAFE_Y + SSTV_Y + y0, SSTV_W, y1 - y0);
	for (int y = y0; y < y1; y++) disp_push(px, SSTV_W);
}
static void sstv_status(void)		// below the picture: the mode and progress, the frequency or the typing
{
	char t[40], *p;
	gfx_fill(0, SSTV_Y + SSTV_H, SAFE_W, 277 - SSTV_Y - SSTV_H, C_BG);
	if (sstv_typing) {
		p = put_s(t, sstv_buf); put_s(p, "_ MHz");
		gfx_text_c(&f_med, SAFE_W / 2, 236, t, C_TEXT, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 262, "*: point  OK: keep  Back: erase", C_DIM, C_BG);
		return;
	}
	if (sstv_busy()) { p = put_s(t, sstv_mode()); p = put_s(p, "  "); p = put_u(p, (uint32_t)sstv_pct(), 1, ' '); put_s(p, "%"); }
	else if (sstv_mode()[0]) { p = put_s(t, sstv_mode()); p = put_s(p, "  pictures "); put_u(p, sstv_count(), 1, ' '); }
	else put_s(t, "Waiting for a picture");
	gfx_text_c(&f_small, SAFE_W / 2, 236, t, sstv_busy() ? C_GREEN : C_TEXT, C_BG);
	p = put_freq(t, rv.hz, 4); put_s(p, " MHz   0-9: frequency");
	gfx_text_c(&f_tiny, SAFE_W / 2, 262, t, C_DIM, C_BG);
}
static void sstv_draw(void)
{
	if (sstv_fresh) {			// on opening: the whole page (the picture area too)
		sstv_fresh = 0;
		app_title("SSTV");
		gfx_fill(0, SSTV_Y, SSTV_W, SSTV_H, RGB(0, 0, 0));
		gfx_text_c(&f_small, SAFE_W / 2, SSTV_Y + 70, "The picture shows here", C_DIM, RGB(0, 0, 0));
		gfx_text_c(&f_tiny, SAFE_W / 2, SSTV_Y + 96, "Martin, Scottie, PD, Robot, SC2, B&W", C_DIM, RGB(0, 0, 0));
	} else {				// later (a toast gone): all but the picture
		gfx_fill(0, 0, SAFE_W, SSTV_Y, C_BG); status_bar();
		gfx_text_c(&f_big, SAFE_W / 2, 19, "SSTV", C_TEXT, C_BG);
		gfx_fill(0, 277, SAFE_W, SAFE_H - 277, C_BG);
	}
	sstv_status();
}
static void sstv_open(void)
{
	sstv_typing = 0; sstv_fresh = 1;
	radio_vfo(sstv_hz());
	sstv_reset();
	radio_decoders(DEC_SSTV);
}
static int sstv_key(int k)		// 1: the key was taken (the typed frequency)
{
	int n = (int)strlen(sstv_buf);
	if (!sstv_typing) {
		if (k < K_0 || k > K_9) return 0;
		sstv_typing = 1; sstv_buf[0] = 0; n = 0;
	}
	if (k >= K_0 && k <= K_9) { if (n < 10) { sstv_buf[n] = (char)('0' + k - K_0); sstv_buf[n + 1] = 0; } }
	else if (k == K_STAR) { int dot = 0; for (int i = 0; i < n; i++) dot |= sstv_buf[i] == '.'; if (!dot && n && n < 10) { sstv_buf[n] = '.'; sstv_buf[n + 1] = 0; } }
	else if (k == K_BACK) { if (n) sstv_buf[n - 1] = 0; else sstv_typing = 0; }
	else if (k == K_OK) {
		uint32_t hz = n ? ed_parse_mhz(sstv_buf) : 0;
		if (n && (hz < 16000000 || hz > rf_rx_max())) { toast("Out of the radio's range"); return 1; }
		sstv_typing = 0;
		memcpy(&saved.x[60], &hz, 4); settings_dirty();
		radio_vfo(sstv_hz());
		sstv_status();
		toast(n ? "Frequency kept" : "Back to 145.800");
		return 1;
	}
	else return 1;
	sstv_status();
	return 1;
}

static void app_draw(void)
{
	switch (app_id) {
	case A_GPS: gps_draw(); return;
	case A_CLOCK: clock_draw(); return;
	case A_TOOLS: tools_draw(); return;
	case A_RSSI: graph_draw(1); return;
	case A_TONE: tone_draw(1); return;
	case A_MORSE: morse_draw(1); return;
	case A_REF: ref_draw(); return;
	case A_CB: cb_draw(); return;
	case A_CLONE: clone_draw(); return;
	case A_SMETER: smeter_draw(1); return;
	case A_WAYPT: waypt_draw(1); return;
	case A_DTMF: dtmf_draw(1); return;
	case A_WIRESX: wiresx_draw(1); return;
	case A_NET: net_draw(1); return;
	case A_LIGHT: light_draw(); return;
	case A_KEYTEST: keytest_draw(); return;
	case A_CHANNELS: channels_draw(); return;
	case A_ZONES: zones_draw(); return;
	case A_SCAN: scan_draw_part(1); return;
	case A_SCOPE: scope_draw_part(1); return;
	case A_WEATHER: weather_draw(); return;
	case A_FM: fm_draw_part(1); return;
	case A_P25: p25_draw(1); return;
	case A_SIGNALS: signals_draw(1); return;
	case A_TEXT: text_draw(1); return;
	case A_CALL: call_open(); return;
	case A_HUNT: hunt_draw(1); return;
	case A_GAME: games_draw(); return;
	case A_DUAL: dual_draw(); return;
	case A_RADIOCHK: radiochk_draw(1); return;
	case A_REPEAT: repeaters_draw(); return;
	case A_RECENT: recent_draw(); return;
	case A_APRS: aprs_draw(); return;
	case A_PAGER: pager_draw(); return;
	case A_SSTV: sstv_draw(); return;
	case A_SAT: sats_draw(); return;
	case A_CONTACTS: contacts_draw(); return;
	case A_CHEDIT: ched_draw(); return;
	case A_FIND: find_draw(); return;
	case A_VOR: vor_draw(1); return;
	case A_FCOUNT: fcount_draw(1); return;
	case A_TRACKAPP: trackapp_draw(); return;
	case A_WXALERT: wxalert_draw(); return;
	case A_NUMENT: nument_draw(); return;
	}
}

static void open_app(int id)
{
	fm_from_key = 0;
	screen = S_APP;
	app_id = id;
	if (id == A_CHANNELS) channels_open(radio_zone());
	if (id == A_ZONES) { zmap_build(); zdel_z = -1; list_set(zmap_n, zmap_pos(radio_zone()), zone_row); }
	if (id == A_SCOPE) { scope_seen = 0; scope_start(rv.hz, spans[span_i]); }
	if (id == A_HUNT) { if (hunt_mode) fox_peak = -200; else hunt_start(); }
	if (id == A_TEXT) radio_text_listen(1);
	if (id == A_GAME) games_open();
	if (id == A_TOOLS) tools_list();
	if (id == A_CB) cb_open();
	if (id == A_TONE) tone_open();
	if (id == A_WEATHER) weather_open();
	if (id == A_REPEAT) repeaters_open();
	if (id == A_APRS) aprs_open();
	if (id == A_PAGER) pager_open();
	if (id == A_SSTV) sstv_open();
	if (id == A_CONTACTS) { id_edit = 0; list_set(NTGS + C_IDS, 0, contact_row); }
	if (id == A_SAT) { sat_view = -1; sat_tuned = 0; list_set(NSATS, 0, sat_row); lst_small = 1; }
	if (id == A_RECENT) { list_set(recent_n, 0, recent_row); lst_small = 1; }
	if (id == A_FIND) find_open();
	if (id == A_VOR) { an_clear(); radio_decoders(DEC_SIG); }
	if (id == A_FCOUNT) { fc_last = 0; fc_same = 0; rf_counter(1); }
	app_draw();
}

static void scope_off_for_tx(void) { if (screen == S_APP && (app_id == A_SCOPE || (app_id == A_HUNT && !hunt_mode))) { scope_stop(); screen = S_HOME; home_draw(); } }

static void open_app(int id);
static int light_home;		// the flashlight came from home (SK2): back there
static void home_live(void);
static void sk2_action(void)		// Settings > SK2 key
{
	switch (settings[SET_SK2].v) {
	case 1: light_home = screen == S_HOME; open_app(A_LIGHT); return;
	case 2: radio_monitor(!radio_monitoring()); toast(radio_monitoring() ? "Monitor on" : "Monitor off"); if (screen == S_HOME) home_pills(); return;
	case 3: if (screen != S_HOME) { screen = S_HOME; home_draw(); } radio_scan(!radio_scanning()); home_live(); return;
	case 4: open_app(A_CALL); return;
	case 5: open_app(A_SMETER); return;
	default: fm_button(); return;
	}
}
static void app_leave(void)
{
	radio_decoders(0);
	if (app_id == A_APRS) aprs_restore();	// 1.1.3
	if (app_id == A_PAGER) pager_restore();	// 1.2
	if (app_id == A_SCOPE || app_id == A_HUNT) scope_stop();
	if (app_id == A_TEXT) radio_text_listen(0);
	screen = S_APPS; apps_draw();
}
#include "calls.inc"

static void app_key(int k)
{
	static uint32_t back_count;
	if (app_id == A_KEYTEST) {			// every key is a test key: Back three times leaves
		if (k == K_BACK && ++back_count >= 3) { back_count = 0; open_app(A_TOOLS); }
		else if (k != K_BACK) back_count = 0;
		return;
	}
	if (app_id == A_CALL) { call_key(k); return; }
	if (app_id == A_WXALERT) { radio_wx_alert_dismiss(); screen = S_HOME; home_draw(); return; }
	if (app_id == A_CHEDIT) { ched_key(k); return; }
	if (app_id == A_NUMENT) { nument_key(k); return; }
	if (k == K_BACK && app_id == A_FIND && find_back()) return;
	if (k == K_BACK && (app_id == A_FIND || app_id == A_VOR || app_id == A_FCOUNT || app_id == A_TRACKAPP)) { if (app_id == A_VOR) radio_decoders(0); if (app_id == A_FCOUNT) rf_counter(0); open_app(A_TOOLS); return; }
	if (k == K_SK2 && !(app_id == A_GAME && gm_cur != GM_MENU)) { sk2_action(); return; }	// not in the middle of a game
	if (k == K_BACK && app_id == A_GAME && games_back()) return;
	if (k == K_BACK && app_id == A_FM && fm_n) { fm_n = 0; fm_draw_part(0); return; }
	if (k == K_BACK && app_id == A_P25 && p25_editing) { p25_editing = 0; p25_draw(0); return; }
	if (k == K_BACK && app_id == A_FM && fm_from_key) { fm_from_key = 0; screen = S_HOME; home_draw(); return; }
	if (k == K_BACK && app_id == A_CHANNELS && ch_edit) { int n = (int)strlen(ch_name); if (n) ch_name[n - 1] = 0; else ch_edit = 0; ch_tap = -1; channels_draw(); return; }
	if (k == K_BACK && app_id == A_CONTACTS && id_edit) { id_val /= 10; contacts_draw(); return; }
	if (k == K_BACK && app_id == A_SAT && sat_view >= 0) { sat_view = -1; sat_tuned = 0; list_set(NSATS, lst_i, sat_row); lst_small = 1; sats_draw(); return; }
	if (k == K_BACK && app_id == A_PAGER && page_view >= 0) { page_view = -1; pager_draw(); return; }
	if (app_id == A_SSTV && sstv_key(k)) return;	// typing its frequency
	if (k == K_BACK && app_id == A_APRS && call_edit) { if (call_len) { saved.call[--call_len] = 0; tap_key = 0; } aprs_draw(); return; }
	if (app_id == A_LIGHT) { gfx_clear(C_BG); backlight(1); if (light_home) { light_home = 0; screen = S_HOME; home_draw(); } else open_app(A_TOOLS); return; }	// any key: the light off (the white border too)
	if (k == K_BACK) {
		if (app_id == A_RADIOCHK || app_id == A_RSSI || app_id == A_TONE || app_id == A_REF || app_id == A_CLONE || app_id == A_SMETER || app_id == A_WAYPT) { if (app_id == A_TONE) tone_leave(0); open_app(A_TOOLS); return; }
		if (app_id == A_MORSE) { if (!morse_back()) open_app(A_TOOLS); return; }
		if (app_id == A_DTMF) { if (!dtmf_back()) open_app(A_TOOLS); return; }
		if (app_id == A_WIRESX) { if (!wiresx_back()) open_app(A_TOOLS); return; }
		if (app_id == A_NET) { open_app(A_TOOLS); return; }
		if (app_id == A_CHANNELS && zone_count() > 1) { open_app(A_ZONES); return; }
		app_leave(); return;
	}
	switch (app_id) {
	case A_RADIOCHK:
		if (k == K_OK && codec_ready()) { toast("Testing codec..."); codec_selftest(); toast_ms = 0; radiochk_draw(1); }
		break;
	case A_CLOCK:
		if (k == K_HASH) { tm_mode = !tm_mode; clock_part(1); break; }
		if (tm_mode) {
			if (tm_alarm) { tm_alarm = 0; tm_ms = 0; }
			else if (k >= K_0 && k <= K_9 && !tm_run) { tm_set = (tm_set * 10 + (uint32_t)(k - K_0)) % 1000; tm_ms = 0; }
			else if (k == K_OK) { if (!tm_run && !tm_ms) tm_ms = tm_set * 60000u; if (tm_ms) tm_run = !tm_run; }
			else if (k == K_STAR) { tm_run = 0; tm_ms = 0; tm_set = 0; }
			clock_part(0);
			break;
		}
		if (k == K_OK) sw_run = !sw_run;
		if (k == K_STAR) { sw_run = 0; sw_ms = 0; }
		clock_part(0);
		break;
	case A_TOOLS:
		if (list_key(k)) { tool_i = lst_i; tools_draw(); break; }
		tool_i = lst_i;
		if (k != K_OK) break;
		switch (tool_i) {
		case T_GRAPH: open_app(A_RSSI); return;
		case T_TONE: open_app(A_TONE); return;
		case T_MORSE: open_app(A_MORSE); return;
		case T_CHECK: open_app(A_RADIOCHK); return;
		case T_REF: open_app(A_REF); return;
		case T_LIGHT: open_app(A_LIGHT); return;
		case T_CLONE: open_app(A_CLONE); return;
		case T_SMETER: open_app(A_SMETER); return;
		case T_WAYPT: open_app(A_WAYPT); return;
		case T_DTMF: open_app(A_DTMF); return;
		case T_WIRESX: open_app(A_WIRESX); return;
		case T_NET: open_app(A_NET); return;
		case T_TRACK: open_app(A_TRACKAPP); return;
		case T_FCOUNT: open_app(A_FCOUNT); return;
		case T_VOR: open_app(A_VOR); return;
		case T_FIND: open_app(A_FIND); return;
		case T_ABOUT: screen = S_ABOUT; ui_redraw(); return;
		case T_REV: case T_TALK: {
			int m = tool_i == T_REV ? 1 : 2;
			if (!radio_has_split()) { toast("No repeater split here"); return; }
			radio_repeater_mode(radio_repeater_mode_get() == m ? 0 : m);
			list_row(tool_i);
			toast(radio_repeater_mode_get() == 1 ? "Reverse on" : radio_repeater_mode_get() == 2 ? "Talkaround on" : "Repeater normal");
			return;
		}
		case T_SAVE: {
			if (!radio_is_vfo()) { toast("Use VFO first (SK1)"); return; }
			int n = radio_save_vfo();
			if (n) { char t[32], *p = put_s(t, "In Memories as ch "); put_u(p, (uint32_t)n, 1, ' '); toast(t); }	// 1.1.3: says where it went
			else toast("Memories are full");
			return;
		}
		}
		break;
	case A_TONE:
		if (k == K_OK && ts_found) { tone_leave(1); toast("Tone kept"); open_app(A_TOOLS); return; }
		break;
	case A_RSSI:
		if (k == K_OK) { gr_scale_auto = !gr_scale_auto; if (!gr_scale_auto) { gr_lo = -130; gr_hi = -40; } graph_draw(1); }
		if (k == K_UP || k == K_DOWN) { gr_win = (gr_win + (k == K_UP ? 1 : 4)) % 5; graph_draw(1); }
		break;
	case A_MORSE: morse_key(k); return;
	case A_REF: ref_key(k); return;
	case A_CLONE: clone_key(k); return;
	case A_SMETER: if (k == K_OK) { sm_peak = -999; smeter_draw(0); }
		if (k == K_HASH) { if (sm_ref > -999) { sm_ref = -999; toast("Antenna check off"); } else { sm_ref = rf.dbm; toast("Antenna A saved: swap"); } smeter_draw(0); }
		return;
	case A_WAYPT: waypt_key(k); return;
	case A_DTMF: dtmf_key(k); return;
	case A_WIRESX: wiresx_key(k); return;
	case A_NET: net_key(k); return;
	case A_FIND: find_key(k); return;
	case A_TRACKAPP: trackapp_key(k); return;
	case A_FCOUNT: if (k == K_OK && fc_last) { rf_counter(0); radio_vfo(fc_last * 10u); screen = S_HOME; home_draw(); } return;
	case A_VOR: return;
	case A_CB:
		if (list_key(k)) { cb_i = lst_i; cb_draw(); break; }
		cb_i = lst_i;
		if (k == K_OK) { radio_vfo(cb_hz(cb_i)); screen = S_HOME; home_draw(); return; }
		break;
	case A_CHANNELS:
		if (ch_edit) {				// renaming a memory: multi-tap letters
			int n = (int)strlen(ch_name);
			if (k >= K_0 && k <= K_9) {
				static const char *const nt[10] = { " 0", "-/1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };
				int d = k - K_0, m = (int)strlen(nt[d]);
				if (d == ch_tap && ch_tap_ms < 1000 && n) { ch_tapi = (ch_tapi + 1) % m; ch_name[n - 1] = nt[d][ch_tapi]; }
				else if (n < 11) { ch_tapi = 0; ch_name[n] = nt[d][0]; ch_name[n + 1] = 0; }
				ch_tap = d; ch_tap_ms = 0;
			} else if (k == K_OK) { if (n) radio_rename(lst_i, ch_name); ch_edit = 0; channels_open(ZONE_MEM); toast("Renamed"); }
			channels_draw(); return;
		}
		if (channels_key11(k)) return;
		if (k == K_8 && ch_zone == ZONE_MEM && dmr_offer[0]) {	// save the channel someone shared
			char nm[17] = ""; uint32_t v[5] = { 0 }; int f = 0, n = 0; const char *s = dmr_offer;
			while (*s && *s != '|' && n < 12) nm[n++] = *s++;
			nm[n] = 0;
			while (*s && f < 5) { s++; uint32_t x = 0; while (*s >= '0' && *s <= '9') x = x * 10 + (uint32_t)(*s++ - '0'); v[f++] = x; }
			int w = *s == '|' ? s[1] == '1' : 1;
			if (f >= 2 && radio_mem_add(nm, v[0], v[1], (uint16_t)v[2], (uint16_t)v[3], w)) { dmr_offer[0] = 0; channels_open(ZONE_MEM); toast("Shared channel saved"); }
			else toast("Memories full or bad channel");
			channels_draw(); return;
		}
		if (k == K_0 && lst_n) {			// share this channel over DMR (to the talk group you're on)
			const chan_t *c = zone_chan(ch_zone, lst_i);
			char t[64], *p = put_s(t, "#WXH ");
			for (int i = 0; i < 12 && c->name[i]; i++) *p++ = c->name[i] == '|' ? ' ' : c->name[i];
			*p++ = '|'; p = put_u(p, c->rx, 1, ' '); *p++ = '|'; p = put_u(p, c->tx, 1, ' '); *p++ = '|'; p = put_u(p, c->rx_tone, 1, ' ');
			*p++ = '|'; p = put_u(p, c->tx_tone, 1, ' '); *p++ = '|'; *p++ = c->wide ? '1' : '0'; *p = 0;
			if (rv.mode != 1) { toast("Sharing goes over DMR: switch to DMR"); return; }
			toast(radio_text_send(t) ? "Channel shared" : radio_tx_why());
			return;
		}
		if (k == K_HASH && ch_zone == ZONE_MEM && lst_n) { ch_edit = 1; ch_name[0] = 0; ch_tap = -1; channels_draw(); return; }
		if (k == K_OK && lst_n) { radio_select(ch_zone, lst_i); screen = S_HOME; home_draw(); return; }
		if (k == K_STAR && ch_zone == ZONE_MEM && lst_n) {
			radio_delete(ZONE_MEM, lst_i);
			channels_open(ZONE_MEM); channels_draw(); toast("Deleted"); return;
		}
		if ((k == K_P1 || k == K_P2) && zone_count() > 1) {
			channels_open(zmap_step(ch_zone, k == K_P2 ? 1 : -1));	// 1.1.3: the shown zones only
			channels_draw(); return;
		}
		if (list_key(k)) channels_draw();
		break;
	case A_ZONES:
		if (zones_key11(k)) return;
		if (k == K_OK && lst_n) { channels_open(zmap[lst_i]); app_id = A_CHANNELS; channels_draw(); return; }
		if (k == K_STAR && lst_n && zone_is_mine(zmap[lst_i])) {	// 1.1.3: delete one of your zones (* twice)
			int z = zmap[lst_i];
			if (zdel_z != z || del_ms > 3000) { zdel_z = z; del_ms = 0; zones_draw(); return; }
			toast("Deleting...");
			int ok = radio_delete_zone(z);	// 1.2: the zone in use follows the numbers
			zdel_z = -1;
			zmap_build(); list_set(zmap_n, lst_i < zmap_n ? lst_i : zmap_n - 1, zone_row);
			toast(ok ? "Zone deleted" : "Couldn't delete it"); zones_draw(); return;
		}
		if (k == K_5 && lst_n && zone_is_codeplug(zmap[lst_i])) {	// 1.1.3: an old radio zone into your zones
			toast("Copying...");
			int nz = radio_copy_zone(zmap[lst_i]);
			zmap_build(); list_set(zmap_n, nz >= 0 ? zmap_pos(nz) : lst_i, zone_row);
			toast(nz >= 0 ? "Copied to your zones" : "No room for another zone"); zones_draw(); return;
		}
		zdel_z = -1;
		if (list_key(k) || k == K_UP || k == K_DOWN) zones_draw();	// 1.2: the hint line follows the zone picked (it kept the last one's)
		break;
	case A_SCAN:
		if (k == K_OK) radio_scan(!radio_scanning());
		else if (k == K_UP || k == K_DOWN) radio_step(k == K_UP ? 1 : -1);
		scan_draw_part(0);
		break;
	case A_SCOPE:
		if (k == K_UP || k == K_DOWN) scope_start(scope_center() + (k == K_UP ? 10 : -10) * spans[span_i], spans[span_i]);
		else if (k == K_P1 || k == K_P2) { span_i = (span_i + (k == K_P2 ? 1 : 3)) % 4; scope_start(scope_center(), spans[span_i]); }
		else if (k == K_OK) {
			int best = 0;
			for (int i = 0; i < SCOPE_N; i++) if (scope_dbm[i] > scope_dbm[best]) best = i;
			uint32_t hz = scope_center() + (uint32_t)((best - SCOPE_N / 2) * (int)scope_step());
			scope_stop(); radio_vfo(hz); screen = S_HOME; home_draw(); return;
		}
		scope_draw_part(0);
		break;
	case A_WEATHER:
		if (k == K_OK) { radio_select(0, WX_FIRST + lst_i); screen = S_HOME; home_draw(); return; }
		if (list_key(k)) weather_draw();
		if (k == K_UP || k == K_DOWN) radio_select(0, WX_FIRST + lst_i);
		break;
	case A_SIGNALS:
		if (k == K_STAR) { an_clear(); signals_draw(1); }
		return;
	case A_TEXT: text_key(k); return;
	case A_HUNT:
		if (k == K_HASH) { hunt_mode = !hunt_mode; if (hunt_mode) { scope_stop(); fox_peak = -200; } else hunt_start(); hunt_draw(1); return; }
		if (k == K_STAR && hunt_mode) { fox_peak = -200; hunt_draw(0); return; }
		if (k == K_OK && !hunt_mode && hunt_found > -200) { scope_stop(); radio_vfo(hunt_found_hz); screen = S_HOME; home_draw(); detect_start(); return; }
		return;
	case A_GAME: games_key(k); return;
	case A_P25:
		if (p25_editing) {			// typing the talk group
			if (k >= K_0 && k <= K_9 && p25_tg_edit < 6554) p25_tg_edit = p25_tg_edit * 10 + (uint32_t)(k - K_0);
			else if (k == K_OK || k == K_STAR) {
				if (p25_tg_edit >= 1 && p25_tg_edit <= 65535) { radio_set_p25(radio_p25_nac(), (uint16_t)p25_tg_edit); p25_save_tx(); }
				p25_editing = 0;
			}
			p25_draw(0);
			return;
		}
		if (k == K_STAR) { p25_editing = 1; p25_tg_edit = 0; p25_draw(0); return; }
		if (k == K_HASH) {			// NAC: the one heard on this frequency, the default 293, the next ones
			uint16_t n = radio_p25_nac();
			uint16_t heard = p25.nac && p25.nac != 0xF7E ? p25.nac : 0x293;
			n = n != heard ? heard : n == 0x293 ? 0x001 : 0x293;
			radio_set_p25(n, radio_p25_tg()); p25_save_tx();
			toast(n == heard && heard != 0x293 ? "NAC from the air" : "NAC set");
			p25_draw(1);
			return;
		}
		if (k == K_0 && rv.mode == 2) {	// trunking: this frequency is the control channel
			int now = !radio_trunking();
			radio_trunk(now);
			toast(now ? "Trunking on" : "Trunking off");
			p25_draw(1);
			return;
		}
		if (k == K_1 && rv.mode == 2) {	// every talk group / only the TX one / every one with the TX one first
			static int f;
			f = (f + 1) % 3;
			radio_trunk_filter(f == 1 ? radio_p25_tg() : 0);
			radio_trunk_priority(f == 2 ? radio_p25_tg() : 0);
			toast(f == 1 ? "Your talk group only" : f == 2 ? "All, yours first" : "Every talk group");
			p25_draw(0);
			return;
		}
		if (k == K_4 && rv.mode == 2) {	// skip the talk group playing now
			toast(radio_trunk_lockout() ? "Talk group skipped" : "Nothing playing to skip");
			p25_draw(0);
			return;
		}
		if (k == K_5 && rv.mode == 2) {	// hold: only the talk group playing now / back to all
			uint32_t thz; uint16_t ttg;
			if (radio_trunk_filter_tg()) { radio_trunk_filter(0); toast("Every talk group"); }
			else if (radio_trunk_voice(&thz, &ttg) && ttg) { radio_trunk_filter(ttg); toast("Holding this talk group"); }
			else toast("Nothing playing to hold");
			p25_draw(0);
			return;
		}
		if ((k == K_2 || k == K_3) && rv.mode == 2) {	// the systems to scan: add this control channel / clear
			uint32_t sys[4]; int n = 0;
			for (int i = 0; i < 4; i++) { uint32_t h = 0; for (int b = 0; b < 4; b++) h = h << 8 | saved.x[4 + 4 * i + b]; if (h) sys[n++] = h; }
			if (k == K_3) n = 0;
			else if (n < 4) { int dup = 0; for (int i = 0; i < n; i++) dup |= sys[i] == rv.hz; if (!dup) sys[n++] = rv.hz; }
			for (int i = 0; i < 4; i++) for (int b = 0; b < 4; b++) saved.x[4 + 4 * i + b] = (uint8_t)(i < n ? sys[i] >> (24 - 8 * b) : 0);
			settings_dirty();
			radio_trunk_systems(sys, n);
			char t[24], *p = put_s(t, "Systems: "); put_u(p, (uint32_t)n, 1, ' ');
			toast(n ? t : "System list cleared");
			p25_draw(0);
			return;
		}
		if (k == K_OK) { p25_set(rv.mode != 2); p25_draw(1); return; }
		if ((k == K_UP || k == K_DOWN) && rv.mode == 2) { radio_step(k == K_UP ? 1 : -1); p25_draw(0); return; }
		break;
	case A_FM:
		if (k >= K_0 && k <= K_9) {
			if (fm_n < 4) fm_dig[fm_n++] = (char)('0' + k - K_0);
			int want = fm_dig[0] == '1' ? 4 : 3;		// 101.1 has four digits, 97.3 three
			if (fm_n < want) { fm_draw_part(0); return; }
			k = K_HASH;				// complete: tune it
		}
		if (fm_n && (k == K_HASH || k == K_OK)) {
			uint32_t v = 0; for (int i = 0; i < fm_n; i++) v = v * 10 + (uint32_t)(fm_dig[i] - '0');
			fm_n = 0;
			v *= 100;					// tenths of a MHz to kHz
			if (v >= 65000 && v <= 108000) {
				fm_khz = v;
				if (!fm_on) fm_toggle(); else bcast_tune(fm_khz);
				saved.fm_khz = fm_khz; settings_dirty();
			} else toast("65.0 to 108.0 MHz");
			fm_draw_part(0);
			return;
		}
		if (fm_n && k == K_STAR) { fm_n--; fm_draw_part(0); return; }	// *: delete a digit
		if (k == K_OK) { fm_toggle(); return; }
		if (fm_on && (k == K_UP || k == K_DOWN)) bcast_seek(k == K_UP);
		if (k == K_P1 || k == K_P2) {
			fm_khz = k == K_P2 ? fm_khz + 100 : fm_khz - 100;
			if (fm_khz > 108000) fm_khz = 65000;		// 65-108 MHz (65-76: the old OIRT band, 76-88: Japan)
			if (fm_khz < 65000) fm_khz = 108000;
			bcast_tune(fm_khz);
		}
		saved.fm_khz = fm_khz; settings_dirty();
		fm_draw_part(0);
		break;
	case A_REPEAT:
		if (k == K_OK && lst_n) { radio_select(ZONE_RPT, lst_i); screen = S_HOME; home_draw(); return; }
		list_key(k); repeaters_draw();
		break;
	case A_RECENT:
		if (k == K_OK && lst_n) { radio_vfo(recent[lst_i].hz); screen = S_HOME; home_draw(); return; }
		if (k == K_HASH && lst_n && recent[lst_i].src) { uint32_t id = recent[lst_i].src; open_app(A_CALL); cl_num = id; cl_dial(id); return; }
		if (list_key(k)) recent_draw();
		break;
	case A_APRS:
		if (call_edit) {
			if (k >= K_0 && k <= K_9) call_type(k);
			else if (k == K_BACK && call_len) { saved.call[--call_len] = 0; tap_key = 0; }
			else if (k == K_P1 || k == K_P2) saved.ssid = (uint8_t)((saved.ssid + (k == K_P2 ? 1 : 15)) % 16);
			else if (k == K_OK) { call_edit = 0; settings_dirty(); }
			aprs_draw();
			return;
		}
		if (k == K_0) { aprs_map = !aprs_map; aprs_draw(); return; }	// 1.1.3: the map
		if (aprs_map) {
			if (k == K_UP || k == K_DOWN) { int n = (int)(sizeof map_km / sizeof map_km[0]); aprs_range = (aprs_range + (k == K_UP ? 1 : n - 1)) % n; aprs_draw(); return; }
			if ((k == K_P1 || k == K_P2) && nstations) { lst_i = (lst_i + (k == K_P2 ? 1 : nstations - 1)) % nstations; aprs_draw(); return; }
			if (k == K_BACK) { aprs_map = 0; aprs_draw(); return; }
			if (k != K_OK) return;
		}
		if (k == K_STAR) { call_edit = 1; call_len = (int)strlen(saved.call); tap_key = 0; aprs_draw(); return; }
		if (k == K_HASH) { saved.beacon = (uint8_t)((saved.beacon + 1) % 6); settings_dirty(); aprs_draw(); return; }
		if (k == K_P2) { const char *w = radio_beacon(); aprs_draw(); toast(w); return; }
		if (k == K_OK && lst_n) {
			const station_t *st = &stations[lst_i];
			char t[40]; strncpy(t, st->text, 24); t[24] = 0;
			toast(t[0] ? t : st->call);
			return;
		}
		if (list_key(k)) aprs_draw();
		break;
	case A_CONTACTS:
		if (id_edit) {
			uint32_t mx = id_max[id_edit - 1];
			if (k >= K_0 && k <= K_9 && id_val * 10 + (uint32_t)(k - K_0) <= mx) id_val = id_val * 10 + (uint32_t)(k - K_0);
			else if (k == K_OK) {
				int w = id_edit - 1;
				if (w == 0) saved.dmr_id = id_val;
				else if (w == 1 && id_val) saved.nxdn_id = (uint16_t)id_val;
				else if (w == 2 && id_val) saved.nxdn_tg = (uint16_t)id_val;
				else if (w == 3) saved.nxdn_ran = (uint8_t)id_val;
				else if (w == 4 && id_val) { saved.x[0] = (uint8_t)(id_val >> 8); saved.x[1] = (uint8_t)id_val; analog_apply(); }
				else if (w == 7) {
					int t = crypt_type();
					if (t == PRIV_BASIC || t == PRIV_ANYTONE) { uint32_t v = t == PRIV_BASIC && (id_val < 1 || id_val > 255) ? 1 : id_val; saved.x[65] = (uint8_t)(v >> 8); saved.x[66] = (uint8_t)v; }
					else saved.x[67] = (uint8_t)(id_val > 255 ? 255 : id_val);
					ui_crypt_apply();
				}
				settings_dirty(); id_edit = 0; list_set(NTGS + C_IDS, w, contact_row);
			}
			contacts_draw();
			return;
		}
		if (k == K_OK && lst_i == 5) { dmr_emergency = !dmr_emergency; toast(dmr_emergency ? "DMR calls go out as emergency" : "Emergency off"); list_set(NTGS + C_IDS, 5, contact_row); contacts_draw(); return; }
		if (k == K_OK && lst_i == 6) { saved.x[64] = (uint8_t)((saved.x[64] + 1) % PRIV_N); ui_crypt_apply(); settings_dirty(); list_set(NTGS + C_IDS, 6, contact_row); contacts_draw(); return; }
		if (k == K_OK && lst_i == 8) {
			if (!crypt_type()) { toast("Choose a privacy type first"); return; }
			saved.x[100] = !saved.x[100]; ui_crypt_apply(); settings_dirty();
			toast(crypt_tx_on() ? "Your DMR calls go out encrypted" : "Your DMR calls go out clear");
			list_set(NTGS + C_IDS, 8, contact_row); contacts_draw(); return;
		}
		if (k == K_OK && lst_i == 7 && !crypt_type()) { toast("Choose a privacy type first"); return; }
		if (k == K_OK && lst_i < C_IDS) { id_edit = lst_i + 1; id_val = 0; contacts_draw(); return; }	// typed fresh
		if (k == K_OK) {
			uint32_t id = tgs[lst_i - C_IDS].id;
			settings[SET_TG].v = TG_CUSTOM; memcpy(&saved.x[130], &id, 4);	// a talk group not in the short list: kept as Custom
			for (int t = 0; t < 12; t++) if (tg_ids[t] == id) settings[SET_TG].v = (uint8_t)t;
			settings[SET_MODE].v = 1;
			saved.v[SET_TG] = settings[SET_TG].v; saved.v[SET_MODE] = 1; settings_dirty();
			if (!radio_is_vfo()) radio_toggle_vfo();
			radio_set_dmr(1, settings[SET_CC].v, settings[SET_TS].v + 1, id);
			screen = S_HOME; home_draw();
			return;
		}
		if (list_key(k)) contacts_draw();
		break;
	case A_SAT:
		if (sat_view >= 0) { if (k == K_OK) { sat_tuned = 1; sat_detail(0); } return; }
		if (k == K_OK) { sat_view = lst_i; sat_tuned = 0; sats_draw(); return; }
		list_key(k);
		break;
	case A_PAGER:
		if (page_view >= 0) { if (k == K_BACK) { page_view = -1; pager_draw(); } return; }
		if (k == K_P1 || k == K_P2) { pager_i = (pager_i + (k == K_P2 ? 1 : NPAGER - 1)) % NPAGER; radio_vfo(pager_freq(pager_i)); pager_draw(); return; }
		if (k == K_OK && lst_n) { page_view = lst_i; pager_draw(); return; }
		if (list_key(k)) pager_draw();
		break;
	case A_DUAL:
		if (k == K_OK) radio_dual(!radio_dual_on());
		else if (k == K_UP || k == K_DOWN) {
			dual_b = (dual_b + (k == K_UP ? 1 : zone_len(0) - 1)) % zone_len(0);
			radio_set_b(zone_chan(0, dual_b)->rx, zone_chan(0, dual_b)->name);
			saved.b_idx = (uint8_t)dual_b;
			saved.x[140] = 0xB1; saved.x[141] = 0; saved.x[142] = 0; saved.x[143] = (uint8_t)dual_b; saved.x[144] = 0;	// 1.1.2: also side B
			settings_dirty();
		}
		dual_draw();
		break;
	}
}

// ---- settings: iOS grouped rows, a coloured icon square, the value and a chevron ----
#define ROWS 5
#define ROW_H 46
#define GRP_Y 52

// Settings come in groups: the first page lists them (Channel, FM, DMR ...), OK opens one
static const char *const grp_name[] = { "Channel", "FM", "DMR & digital", "Display & sound", "Lock & power", "Scan & more", "Keys", "Zones & region", "About" };
static const uint8_t grp_icon[] = { IC_RADIO, IC_FM, IC_P25, IC_WEATHER, IC_TOOLS, IC_GPS, IC_RADIO, IC_ZONES, IC_RADIO };
static const color_t grp_color[] = { C_BLUE, C_PINK, C_PURPLE, C_ORANGE, C_RED, C_GREEN, C_TEAL, C_TEAL, C_GRAY };
static const int8_t grp_rows[][14] = {
	{ SET_MODE, SET_SQ, SET_STEP, SET_BW, SET_OFFS, SET_AUTOOFS, SET_POWER, SET_TOT, SET_BUSY, -1 },
	{ SET_TONE, SET_DCS, SET_ROGER, SET_MIC, SET_VOX, SET_MDC, -1 },
	{ SET_CC, SET_TS, SET_TG, SET_TRUNK, SET_ROAM, SET_PERMIT, SET_DLEVEL, SET_DECODE, SET_CALLCH, SET_SHAREPOS, SET_TALIAS, -1 },
	{ SET_THEME, SET_BRIGHT, SET_LIGHT, SET_DIM, SET_LED, SET_HOURS, SET_TZ, SET_BOOTSND, SET_ENDBEEP, -1 },
	{ SET_AUTOLOCK, SET_PIN, SET_APO, SET_SLEEP, SET_SAVER, SET_WDOG, SET_LATCH, SET_BTRIM, -1 },
	{ SET_SCANRES, SET_SCANALL, SET_PRIOW, SET_SCANBOOT, SET_WXALERT, SET_TRACK, SET_SATALARM, SET_WIDERX, SET_TRIM, SET_GPS, SET_TEXTBG, SET_PORT, -1 },
	{ SET_SK1K, SET_SK2, SET_SK1L, SET_SK2L, SET_P1L, SET_P2L, -1 },
	{ SET_ZWX, SET_ZOLD, SET_TZ, SET_APRSF, SET_APATH, SET_CBREG, -1 },	// 1.1.3, 1.2 the APRS path
	{ -1 },
};
#define NGRP ((int)(sizeof grp_name / sizeof grp_name[0]))
// set_grp -1: the group list; else the open group (set_grp_i: where the list was)
static int set_n(void) { if (set_grp < 0) return NGRP; int n = 0; while (grp_rows[set_grp][n] >= 0) n++; return n; }
static int set_id(int i) { return grp_rows[set_grp][i]; }	// the setting on row i of the open group
static void set_row(int i)
{
	int r = i - set_top, n = set_n();
	if (r < 0 || r >= ROWS || i >= n) return;
	int y = GRP_Y + r * ROW_H, sel = i == set_i;
	color_t bg = sel ? C_SEP : C_CARD;
	int last = i + 1 >= n || r + 1 >= ROWS;
	gfx_round_tb(6, y, 208, ROW_H, 14, C_CARD, C_BG, r == 0, last);
	if (sel) gfx_round(8, y + 2, 204, ROW_H - 4, 12, C_SEP, C_CARD);
	const char *name, *val = "";
	int icon; color_t col;
	if (set_grp < 0) { name = grp_name[i]; icon = grp_icon[i]; col = grp_color[i]; }
	else { const setting_t *st = &settings[set_id(i)]; name = st->name; icon = st->icon; col = st->color; if (st->n) val = st->values[st->v]; }
	gfx_round(16, y + 8, 30, 30, 8, col, bg);
	gfx_icon(21, y + 13, icons_small[icon], ICON_SMALL, C_WHITE, col);
	int vw = gfx_text_w(&f_small, val), room = 190 - vw - 8 - 56;	// the name gets what the value leaves
	if (gfx_text_w(&f_med, name) <= room) gfx_text(&f_med, 56, y + 12, name, C_TEXT, bg);
	else text_fit(&f_small, 56, y + 14, name, C_TEXT, bg, 56 + room);
	gfx_text(&f_med, 196, y + 12, ">", C_DIM, bg);
	if (val[0]) gfx_text_r(&f_small, 190, y + 14, val, sel ? C_TEXT : C_DIM, bg);
	if (!sel && r + 1 < ROWS && i + 1 < n && i + 1 != set_i) gfx_fill(56, y + ROW_H - 1, 150, 1, C_SEP);
}
static void set_row_id(int id)	// a setting's row, if it is on the open page
{
	if (set_grp < 0) return;
	for (int i = 0; grp_rows[set_grp][i] >= 0; i++) if (grp_rows[set_grp][i] == id) set_row(i);
}

static void settings_draw(void)
{
	gfx_fill(0, GRP_Y, SAFE_W, ROWS * ROW_H + 24, C_BG);
	app_title(set_grp < 0 ? "Settings" : grp_name[set_grp]);
	int n = set_n(), rows = n - set_top < ROWS ? n - set_top : ROWS;
	gfx_round(6, GRP_Y, 208, rows * ROW_H, 14, C_CARD, C_BG);
	for (int i = set_top; i < set_top + rows; i++) set_row(i);
	gfx_text_c(&f_tiny, SAFE_W / 2, GRP_Y + ROWS * ROW_H + 6, set_grp < 0 ? "DM-32  WaveX " VERSION : "OK P2: next   P1: back one   #: off", C_DIM, C_BG);
}

static void settings_key(int k)
{
	int old = set_i, n = set_n();
	if (k == K_BACK) {
		if (set_grp >= 0) { set_i = set_grp; set_top = set_grp_i; set_grp = -1; settings_draw(); return; }
		screen = S_APPS; apps_draw(); return;
	}
	if (k == K_DOWN) set_i = (set_i + 1) % n;
	else if (k == K_UP) set_i = (set_i + n - 1) % n;
	else if (set_grp < 0) {
		if (k != K_OK) return;
		if (grp_rows[set_i][0] < 0) { screen = S_ABOUT; ui_redraw(); return; }	// About
		set_grp_i = set_top; set_grp = set_i; set_i = set_top = 0; settings_draw(); return;
	} else if (k == K_P2 || k == K_P1 || k == K_OK || k == K_HASH) {
		int id = set_id(set_i);
		setting_t *s = &settings[id];
		if (!s->n) return;
		if (k == K_HASH) s->v = 0;			// #: off / the first value
		else s->v = (uint8_t)((s->v + (k == K_P1 ? s->n - 1 : 1)) % s->n);
		settings_apply(id);
		if (screen != S_SETTINGS) return;		// (a new PIN: its own screen)
		if (id == SET_TONE && s->v) { settings[SET_DCS].v = 0; settings_apply(SET_DCS); }	// one tone kind at a time
		if (id == SET_DCS && s->v) { settings[SET_TONE].v = 0; }
		if (id == SET_TONE || id == SET_DCS) { set_row_id(SET_TONE); set_row_id(SET_DCS); }
		set_row(set_i);
		if (id == SET_HOURS || id == SET_TZ || id == SET_GPS) status_bar();
		return;
	}
	if (set_i < set_top || set_i >= set_top + ROWS) {
		set_top = set_i < set_top ? set_i : set_i - ROWS + 1;
		settings_draw();
		return;
	}
	set_row(old);
	set_row(set_i);
}

static void about_draw(void)
{
	gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG);
	status_bar();
	gfx_round(70, 40, 80, 80, 22, C_BLUE, C_BG);
	gfx_icon(95, 65, icons[IC_RADIO], ICON_SIZE, C_WHITE, C_BLUE);
	gfx_text_c(&f_big, SAFE_W / 2, 132, "WaveX", C_TEXT, C_BG);
	gfx_text_c(&f_small, SAFE_W / 2, 162, "for the Baofeng DM-32", C_DIM, C_BG);
	gfx_text_c(&f_med, SAFE_W / 2, 196, "Version " VERSION, C_TEXT, C_BG);
	gfx_text_c(&f_small, SAFE_W / 2, 226, "wavexradio.com", C_CYAN, C_BG);
	{	// 1.2: the radio ID (from its factory calibration), to match backup files to radios (GitHub #27)
		char t[24], *p = put_s(t, "Radio ID ");
		uint32_t id = cal_radio_id();
		if (id) { for (int i = 7; i >= 0; i--) *p++ = "0123456789ABCDEF"[(id >> (4 * i)) & 15]; *p = 0; } else put_s(p, "-");
		gfx_text_c(&f_small, SAFE_W / 2, 250, t, C_DIM, C_BG);
	}
	gfx_text_c(&f_small, SAFE_W / 2, 280, "Back: Settings", C_DIM, C_BG);
}

// ---- dispatch ----
void ui_init(void)
{
	memset(&rv, 0, sizeof rv);
	rv.ts = 1; rv.cc = 1; rv.tg = 91; strcpy(rv.tg_name, "WORLDWIDE");
	settings_restore();
	ui_crypt_apply();
	sats_init();
	fm_khz = saved.fm_khz >= 65000 && saved.fm_khz <= 108000 ? saved.fm_khz : 97300;
	{ uint32_t sys[4]; int n = 0;			// P25 trunking: the systems to scan
	  for (int i = 0; i < 4; i++) { uint32_t h = 0; for (int b = 0; b < 4; b++) h = h << 8 | saved.x[4 + 4 * i + b]; if (h) sys[n++] = h; }
	  radio_trunk_systems(sys, n); }
	if (saved.v[0] != 0xFF && (saved.v[20] | saved.v[21] | saved.v[22] | saved.v[23]))	// P25 transmit: NAC, talk group
		radio_set_p25((uint16_t)(saved.v[20] << 8 | saved.v[21]), (uint16_t)(saved.v[22] << 8 | saved.v[23]));
	dual_b = saved.b_idx < 40 ? saved.b_idx : 11;
	radio_set_b(zone_chan(0, dual_b)->rx, zone_chan(0, dual_b)->name);
	side_show_other();	// 1.1.2: the other side (A/B) on the home card
	rv.battery = 0; rv.battery_raw = -1; rv.hour = 12; rv.minute = 0;
	screen = S_HOME;
	app_i = 0;
	if (settings[SET_PIN].v && saved.x[200] == 0xA5) { screen = S_PIN; pin_new = 0; pin_n = 0; }	// the power-on PIN first
}

void ui_refresh(void) { if (screen == S_HOME) home_draw(); else ui_redraw(); }
void ui_redraw(void)
{
	switch (screen) {
	case S_HOME: home_draw(); break;
	case S_APPS: apps_draw(); break;
	case S_SETTINGS: settings_draw(); break;
	case S_ABOUT: about_draw(); break;
	case S_APP: app_draw(); break;
	case S_PIN: pin_draw(); break;
	}
}

static void fm_toggle(void);
static void scope_off_for_tx(void);
static void home_live(void);
// PTT latch (Settings): one press starts, the next stops; only with a TX limit set, so it never talks for ever
static int latch_on(void) { return settings[SET_LATCH].v && settings[SET_TOT].v; }
void ui_ptt(int down)
{
	if (down) radio_wake();
	if (screen == S_PIN && !pin_new) return;		// locked until the PIN
	if (latch_on()) { if (!down) return; down = !rv.tx; }
	if (down) {
		if (fm_on) fm_toggle();		// broadcast FM pauses for a transmission
		scope_off_for_tx();
		if (!radio_ptt(1)) { toast(radio_tx_why()); return; }
	} else {
		if (!rv.tx) return;
		radio_ptt(0);
	}
	if (screen == S_HOME) { home_live(); }
	else if (down && !(screen == S_APP && app_id == A_CALL)) toast("Transmitting");
}
static void home_live(void) { home_name(); home_freq(); home_pills(); home_meter(); home_info(); }

// ---- which mode a signal is (after Hunt finds it): each digital mode tried for 0.8 s while the signal is on, the
// first whose frames are found is kept; none: FM ----
static const uint8_t det_modes[] = { 1, 3, 2, 6, 7, 8, 4 };	// Settings' Mode values: DMR, P25, NXDN, YSF, M17, D-STAR, NXDN96
static int det_i = -1; static uint32_t det_ms, det_syncs, det_bursts;
static void detect_try(void)
{
	settings[SET_MODE].v = det_modes[det_i]; settings_apply(SET_MODE);
	det_ms = 0; det_syncs = fsk4_syncs; det_bursts = dmr_stats.bursts;
	if (screen == S_HOME) home_live();
}
static void detect_start(void) { det_i = 0; toast("Finding the mode..."); detect_try(); }
static void detect_tick(uint32_t ms)
{
	if (det_i < 0 || (det_ms += ms) < 800) return;
	int got = det_modes[det_i] == 1 ? dmr_stats.bursts - det_bursts >= 4 || dmr_call.active : fsk4_syncs - det_syncs >= 2;
	if (got) { char t[24], *p = put_s(t, "Found: "); put_s(p, v_mode[det_modes[det_i]]); toast(t); det_i = -1; return; }
	if (++det_i < (int)sizeof det_modes) { detect_try(); return; }
	det_i = -1; settings[SET_MODE].v = 0; settings_apply(SET_MODE); if (screen == S_HOME) home_live(); toast("No digital mode found: FM");
}

static void entry_done(void)
{
	uint32_t v = 0; int n = 0;
	for (; entry[n]; n++) v = v * 10 + (uint32_t)(entry[n] - '0');
	for (int i = n; i < 7; i++) v *= 10;		// 146 -> 146.0000, 14652 -> 146.5200
	uint32_t hz = entry_big ? v * 1000 : v * 100;	// (1296 -> 1296.000)
	entry[0] = 0; entry_big = 0;
	if (hz >= 16000000 && hz <= rf_rx_max()) {
		radio_vfo(hz);
		if (settings[SET_AUTOOFS].v) {		// the usual repeater split for where it is (US band plan)
			int o = 0;
			if ((hz >= 145100000 && hz < 145500000) || (hz >= 146610000 && hz < 147000000)) o = 2;	// -600k
			else if (hz >= 147000000 && hz < 147400000) o = 1;	// +600k
			else if (hz >= 442000000 && hz < 445000000) o = 3;	// +5M
			settings[SET_OFFS].v = (uint8_t)o; settings_apply(SET_OFFS);
			if (o) toast(v_offs[o]);
		}
	}
	else toast("Out of range");
	home_live();
}

// 1.1.3: a channel number typed in channel mode: it goes as soon as another digit couldn't make a channel of this zone
static int chn_value(void) { int v = 0; for (int i = 0; chn_entry[i]; i++) v = v * 10 + chn_entry[i] - '0'; return v; }
static int chn_full(void) { return (int)strlen(chn_entry) >= 4 || chn_value() * 10 > zone_len(radio_zone()); }
static void chn_done(void)
{
	int v = chn_value(), z = radio_zone();
	chn_entry[0] = 0;
	if (v >= 1 && v <= zone_len(z)) radio_select(z, v - 1);
	else { char t[24], *p = put_s(t, "No channel "); put_u(p, (uint32_t)v, 1, ' '); toast(t); }
	home_live();
}
static void home_key(int k)
{
	if (chn_entry[0]) {		// 1.1.3: typing a channel number
		int n = (int)strlen(chn_entry);
		if (k >= K_0 && k <= K_9 && n < 4) { chn_entry[n] = (char)('0' + k - K_0); chn_entry[n + 1] = 0; if (chn_full()) chn_done(); else home_freq(); }
		else if (k == K_HASH || k == K_OK) chn_done();
		else if (k == K_BACK) { chn_entry[n - 1] = 0; home_freq(); }
		else if (k == K_STAR) { strcpy(entry, chn_entry); chn_entry[0] = 0; home_freq(); }	// a frequency instead
		return;
	}
	if (entry[0]) {			// typing a frequency
		int n = (int)strlen(entry);
		if (k >= K_0 && k <= K_9 && n < 7) { entry[n] = (char)('0' + k - K_0); entry[n + 1] = 0; if (n + 1 == 7) entry_done(); else home_freq(); }
		else if (k == K_HASH || k == K_OK) entry_done();
		else if (k == K_BACK) { entry[n - 1] = 0; if (!entry[0]) entry_big = 0; home_freq(); }
		else if (k == K_STAR && rf_rx_max() > 1000000000u && n <= 4) { entry_big = !entry_big; home_freq(); }	// 1000 MHz and up
		return;
	}
	switch (k) {
	case K_OK: screen = S_APPS; apps_draw(); return;
	case K_UP: case K_DOWN:
		if (rv.scan) { radio_scan_skip(k == K_UP ? 1 : -1); home_live(); return; }	// scanning: on to the next, this way
		radio_step(k == K_UP ? 1 : -1);
		home_live();
		return;
	case K_P1: case K_P2:
		rv.sq = (uint8_t)(k == K_P2 ? (rv.sq < 9 ? rv.sq + 1 : 9) : (rv.sq ? rv.sq - 1 : 0));
		settings[SET_SQ].v = rv.sq; settings_apply(SET_SQ);	// 1.1.3: kept across power-off (it wasn't)
		home_pills();
		if (radio_sq_now() != rv.sq) toast("This channel has its own squelch");	// 1.1.3: per-channel squelch wins
		return;
	case K_HASH: radio_scan(!radio_scanning()); home_live(); return;	// # scans (the SCAN pill shows it), as on the UV-32
	case K_STAR:
		if (rv.scan) { radio_scan_lockout(); home_live(); { char t[32], *p = put_s(t, "Skipped until off ("); p = put_u(p, (uint32_t)radio_scan_lockouts(), 1, ' '); put_s(p, ")"); toast(t); } return; }
		star_wait = 1; star_fired = 0; return;		// * : A/B on release, monitor when held (star_tick)
	case K_SK1: mode_button(); return;
	case K_SK2:			// DMR, after a group call: talk back to that talk group (else the FM radio)
		if (rv.mode == 1 && dmr_call.dst && dmr_call.group && radio_is_vfo()) {
			int ts = dmr_call.ts ? dmr_call.ts : settings[SET_TS].v + 1;
			radio_set_dmr(1, settings[SET_CC].v, ts, dmr_call.dst);
			char t[32], *p = put_s(t, "Talking to TG "); put_u(p, dmr_call.dst, 1, ' '); toast(t); home_live(); return;
		}
		sk2_action(); return;
	case K_SK1 + 100: return;
	}
	if (k >= K_0 && k <= K_9) {
		if (rv.scan) radio_scan(0);
		if (!radio_is_vfo() && zone_len(radio_zone()) > 1) {	// 1.1.3: channel mode: a channel number (* turns it into MHz)
			chn_entry[0] = (char)('0' + k - K_0); chn_entry[1] = 0;
			if (chn_full()) chn_done(); else home_freq();
			return;
		}
		entry[0] = (char)('0' + k - K_0); entry[1] = 0; home_freq();
	}
}

static uint32_t burst_ms;
// The channel knob: Up / Down everywhere (the next channel, the VFO by its step, a list's row, a setting), except
// the FM radio, where it tunes 0.1 MHz a click as P1 / P2 do
void ui_knob(int dir)
{
	if (screen == S_APP && app_id == A_FM) ui_key(dir > 0 ? K_P2 : K_P1);
	else ui_key(dir > 0 ? K_UP : K_DOWN);
}

// ---- the power-on PIN: four digits, asked at power-on (Settings > Power-on PIN; set when it is switched on).
// Forgotten: the PC page's "Reset settings" clears it ----
static void pin_draw(void)
{
	gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG);
	status_bar();
	gfx_round(80, 50, 60, 60, 16, C_BLUE, C_BG);
	gfx_icon(95, 65, icons[IC_TOOLS], ICON_SIZE, C_WHITE, C_BLUE);
	gfx_text_c(&f_med, SAFE_W / 2, 124, pin_new == 1 ? "Choose a 4-digit PIN" : pin_new == 2 ? "Type it again" : "Enter your PIN", C_TEXT, C_BG);
	for (int i = 0; i < 4; i++) gfx_round(56 + i * 30, 170, 18, 18, 9, i < pin_n ? C_TEXT : C_SEP, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 270, pin_new ? "Back: cancel" : "Back: delete a digit", C_DIM, C_BG);
}
static void pin_key(int k)
{
	if (k == K_BACK) {
		if (pin_n) pin_n--;
		else if (pin_new) { settings[SET_PIN].v = 0; *slot(SET_PIN) = 0; settings_dirty(); screen = S_SETTINGS; settings_draw(); return; }
		pin_draw(); return;
	}
	if (k < K_0 || k > K_9 || pin_n >= 4) return;
	pin_try[pin_n++] = (char)('0' + k - K_0);
	pin_draw();
	if (pin_n < 4) return;
	pin_try[4] = 0; pin_n = 0;
	if (pin_new == 1) { memcpy(pin_first, pin_try, 5); pin_new = 2; pin_draw(); return; }
	if (pin_new == 2) {
		if (memcmp(pin_first, pin_try, 4)) { pin_new = 1; pin_draw(); toast("They didn't match: again"); return; }
		saved.x[200] = 0xA5; memcpy(&saved.x[201], pin_try, 4); *slot(SET_PIN) = 1; settings_dirty();
		pin_new = 0; screen = S_SETTINGS; settings_draw(); toast("PIN set"); return;
	}
	if (!memcmp(&saved.x[201], pin_try, 4)) { screen = S_HOME; home_draw(); return; }
	pin_draw(); toast("Wrong PIN");
}

void ui_key(int k)
{
	idle_key_ms = 0;
	radio_wake();
	if (screen == S_PIN) { pin_key(k); return; }
	ui_key2(k);
	if (theme_redraw) { theme_redraw = 0; ui_redraw(); }
}
static void ui_key2(int k)
{
	if (rv.tx) {				// while transmitting: SK1 sends a 1750 Hz burst (repeater access)
		if (k == K_SK1) { radio_burst(1); burst_ms = 1000; toast("1750 Hz"); }
		else if ((k >= K_0 && k <= K_9) || k == K_STAR || k == K_HASH) {	// FM: the key's DTMF digit on the air
			char ch = k == K_STAR ? '*' : k == K_HASH ? '#' : (char)('0' + k - K_0);
			if (radio_dtmf(ch)) { char t[8] = "DTMF  "; t[5] = ch; toast(t); }
		}
		return;
	}
	if (key_lock) { if (k != K_BACK) toast("Hold Back to unlock"); return; }
	if (keys11_key(k)) return;
	switch (screen) {
	case S_HOME: home_key(k); break;
	case S_APPS: apps_key(k); break;
	case S_SETTINGS: settings_key(k); break;
	case S_ABOUT: if (k == K_BACK) { screen = S_SETTINGS; settings_draw(); } break;
	case S_APP: app_key(k); break;
	}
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
static void local_time(void)
{
	int z = settings[SET_TZ].v, y = 2000 + gps.year;
	int32_t day = days_from_civil(y, gps.month ? gps.month : 1, gps.day ? gps.day : 1);
	int32_t utc = day * 1440 + gps.hour * 60 + gps.minute;	// minutes since 2000, UTC
	int dst = 0;
	if (z >= NTZ) z = 8;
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
	int32_t loc = utc + tz_min[z] + dst * 60;
	int32_t ld = loc >= 0 ? loc / 1440 : (loc - 1439) / 1440;
	int32_t mins = loc - ld * 1440;
	int yy, mm, dd;
	civil_from_days(ld, &yy, &mm, &dd);
	rv.hour = (uint8_t)(mins / 60);
	rv.minute = (uint8_t)(mins % 60);
	lt_day = (uint8_t)dd; lt_month = (uint8_t)mm; lt_year = (uint8_t)(yy - 2000); lt_dst = (uint8_t)dst;
}

// A new text with the Text app closed: an iPhone-style banner across the top, as the UV-32 shows it (the
// Messages icon, MESSAGES, "now", the sender and the text); it goes after five seconds (the toast's redraw)
static void text_banner(const char *msg, int from)
{
	const color_t bg = C_GROUP;
	char t[40], *p;
	gfx_round(2, 2, SAFE_W - 4, 76, 16, bg, C_BG);
	gfx_round(12, 10, 26, 26, 7, C_GREEN, bg);
	gfx_icon(15, 13, icons_small[IC_CHAT], ICON_SMALL, C_WHITE, C_GREEN);
	gfx_text(&f_tiny, 46, 15, "MESSAGES", C_DIM, bg);
	gfx_text_r(&f_tiny, SAFE_W - 14, 15, "now", C_DIM, bg);
	p = put_s(t, "From "); put_u(p, (uint32_t)from, 1, ' ');
	gfx_text(&f_small, 14, 36, t, C_TEXT, bg);
	text_fit(&f_small, 14, 55, msg, C_DIM, bg, SAFE_W - 14);
	toast_ms = 5000;
	chime();
}

void ui_demo_banner(void) { text_banner("HI FROM THE UV-32, HOW ARE YOU DOING TODAY", 167); }	// the simulator's picture

void ui_tick(uint32_t ms)
{
	if (settings[SET_THEME].v == 8) { static int was_day = -1; int d = rv.hour >= 7 && rv.hour < 19; if (d != was_day) { was_day = d; gfx_theme(d ? 3 : 0); ui_redraw(); } }	// Auto theme
	{ static uint32_t up_ms; if (up_ms < 2000 && (up_ms += ms) >= 2000 && settings[SET_SCANBOOT].v && !radio_scanning() && screen == S_HOME) { radio_scan(1); home_live(); } }	// Scan at start
	static uint32_t sec_acc, redraw_acc;
	static uint8_t last_minute = 255, last_fix = 255, last_batt = 255;
	tx_tap_ms += ms;
	if (nument_want && screen == S_SETTINGS) { int w = nument_want; nument_want = 0; nument_open(w); }
	keys11_tick(ms); star_tick(ms); mt_ms += ms; del_ms += ms; tr_clear_ms += ms;
	wxalert_tick(ms); sleep11_tick(ms); pass_alarm_tick(ms);
	{ static uint32_t fc_t, vr_t; if (screen == S_APP && app_id == A_FCOUNT && (fc_t += ms) >= 250) { fc_t = 0; fcount_draw(0); }
	  if (screen == S_APP && app_id == A_VOR && (vr_t += ms) >= 300) { vr_t = 0; vor_draw(0); }
	  { static uint32_t tk_t, tk_n; if (screen == S_APP && app_id == A_TRACKAPP && !toast_ms && (tk_t += ms) >= 1000) { tk_t = 0; if (track_points() != tk_n) { tk_n = track_points(); trackapp_draw(); } } } }
	// 1.1.2: unlocking works on every screen (auto-lock can lock in a menu, where only Home took the hold: issue #54)
	if (raw_key == K_BACK && (screen == S_HOME || key_lock) && !lock_fired && (raw_ms += ms) >= 1500) {
		lock_fired = 1; key_lock = !key_lock;
		status_bar(); toast(key_lock ? "Keys locked" : "Keys unlocked");
	}
	if (screen == S_APP && app_id == A_GAME) games_tick(ms);
	if (screen == S_APP && app_id == A_TONE) tone_tick(ms);
	{ static uint32_t sm_t, wp_t; if (screen == S_APP && app_id == A_SMETER && (sm_t += ms) >= 100) { sm_t = 0; smeter_draw(0); }
	  if (screen == S_APP && app_id == A_WAYPT && (wp_t += ms) >= 2000 && !toast_ms) { wp_t = 0; waypt_draw(0); }
	  if (screen == S_APP && app_id == A_WIRESX && ysf.wx_seq != wx_seen) wiresx_draw(0);
	  if (screen == S_APP && app_id == A_NET && !toast_ms && (net_hits() != net_seen || net_up() != net_was)) net_draw(0); }
	call_tick(ms);
	{	// End beep: a short tone when a signal heard for a second or more ends; and a warning 10 s before the TX limit
		static uint32_t rx_ms; static int warned;
		if (rv.rx && !rv.tx) rx_ms += ms;
		else { if (rx_ms >= 1000 && !rv.tx && settings[SET_ENDBEEP].v) { beep_tone(1200, 70); beep_done(); } rx_ms = 0; }
		uint32_t lim = tot_s[settings[SET_TOT].v];
		if (!rv.tx) warned = 0;
		else if (lim && !warned && radio_tx_seconds() + 10 >= lim) { warned = 1; toast("TX limit in 10 s"); }
	}
	{ static uint32_t off_seq; if (dmr_offer_seq != off_seq) { off_seq = dmr_offer_seq; if (dmr_offer[0]) { char w[48], *q = put_s(w, "Channel shared: "); for (int i = 0; i < 14 && dmr_offer[i] && dmr_offer[i] != '|'; i++) *q++ = dmr_offer[i]; *q = 0; toast(w); chime(); } } }
	{	// Share position: 1 s after a DMR transmission ends, at most every 2 minutes
		static int was_tx; static uint32_t wait_ms, since_ms = 120000;
		if (since_ms < 120000) since_ms += ms;
		if (rv.tx) { was_tx = rv.mode == 1; wait_ms = 0; }
		else if (was_tx && (wait_ms += ms) >= 1000) {
			was_tx = 0;
			if (settings[SET_SHAREPOS].v && since_ms >= 120000 && radio_share_position()) since_ms = 0;
		}
	}
	if (fm_on && screen == S_APP && app_id == A_FM && !fm_n) { const char *ps, *rt; if (bcast_rds(&ps, &rt)) fm_draw_rds(); }	// RDS every 10 ms: no group missed (11 a second)
	detect_tick(ms);
	{	// Auto lock (Settings): the keys lock after this long without a key (PTT still works)
		static const uint32_t al[] = { 0, 60000, 120000, 300000, 600000 };
		idle_key_ms += ms;
		uint32_t lim = al[settings[SET_AUTOLOCK].v % 5];
		if (lim && !key_lock && idle_key_ms > lim && screen != S_PIN) { key_lock = 1; if (screen == S_HOME) { status_bar(); toast("Keys locked"); } }
	}
	mo_tap_ms += ms; ch_tap_ms += ms;
	{ static uint32_t ga; if (screen == S_APP && app_id == A_RSSI && (ga += ms) >= (uint32_t)gr_secs[gr_win] * 1000u / GR_W) { ga = 0; graph_draw(0); } }
	{	// texts: always while Text is up; on an FM channel or VFO also in the background when Settings > Text alerts is on
		int text_app = screen == S_APP && app_id == A_TEXT;
		int bg = settings[SET_TEXTBG].v && rv.mode == 0 && !rv.am && !rv.scan && !rv.dual && screen != S_APP;
		if (!text_app) radio_text_listen(bg ? 2 : 0);
	}
	if (tm_run) {				// the countdown: at zero the alarm, whatever screen is up
		if (tm_ms <= ms) { tm_ms = 0; tm_run = 0; tm_alarm = 1; toast("Timer done"); if (screen == S_APP && app_id == A_CLOCK) clock_part(0); }
		else {
			tm_ms -= ms;
			static uint32_t td; td += ms;
			if (td >= 250 && screen == S_APP && app_id == A_CLOCK) { td = 0; clock_part(0); }
		}
	}
	if (tm_alarm) {				// blink until a key on the clock (or 30 s)
		static uint32_t ta; ta += ms;
		if (ta % 1000 < ms) { toast("Timer done"); backlight((ta / 1000) & 1); }
		if (ta > 30000) { tm_alarm = 0; ta = 0; backlight(1); }
	}
	if (sw_run) {
		sw_ms += ms;
		if (screen == S_APP && app_id == A_CLOCK) {
			static uint32_t d; d += ms;
			if (d >= 100) { d = 0; clock_part(0); }
		}
	}
	if (gps.have_time && have_pos() && screen == S_APP && app_id == A_SAT) sats_step(jd_now(), obs_lat(), obs_lon(), 1);	// pass search, bit by bit
	if (gps.fix) {
		int32_t dla = gps.lat_e5 - saved.last_lat, dlo = gps.lon_e5 - saved.last_lon;
		if (saved.last_lat == 0x7FFFFFFF || dla > 2000 || dla < -2000 || dlo > 3000 || dlo < -3000) {
			saved.last_lat = gps.lat_e5; saved.last_lon = gps.lon_e5; settings_dirty();
		}
	}
	if (burst_ms) { burst_ms = burst_ms > ms ? burst_ms - ms : 0; if (!burst_ms) radio_burst(0); }
	if (rv.tx && screen == S_HOME && !toast_ms) {	// the TX seconds counter
		static uint32_t txd; txd += ms;
		if (txd >= 1000) { txd = 0; home_info(); }
	}
	if (toast_ms) {
		toast_ms = toast_ms > ms ? toast_ms - ms : 0;
		if (!toast_ms) ui_redraw();
	}
	sec_acc += ms;
	if (gps.have_time) { local_time(); if (!time_known) { time_known = 1; last_minute = 255; } }
	else if (sec_acc >= 60000) { sec_acc -= 60000; if (++rv.minute == 60) { rv.minute = 0; rv.hour = (uint8_t)((rv.hour + 1) % 24); } }
	if (sec_acc >= 60000) sec_acc = 0;
	if (rv.minute != last_minute || rv.battery != last_batt) {
		last_minute = rv.minute; last_batt = rv.battery;
		if (screen != S_ABOUT && !toast_ms) status_bar();
		if (screen == S_HOME && !toast_ms) home_gps();
	}
	// the radio: the home card follows the receiver; the live apps follow their data
	static uint32_t live_acc;
	static uint8_t last_level = 255, last_rx = 255;
	live_acc += ms;
	if (live_acc >= 100 && !toast_ms) {
		live_acc = 0;
		if (radio_changed()) {
			if (screen == S_HOME && !entry[0] && !chn_entry[0]) {
				if (rv.level != last_level || rv.rx != last_rx) { home_meter(); home_info(); home_name(); }
				{ static uint32_t dseq; if (rv.mode == 1 && (rv.src != last_src || rv.tg != last_tg || rv.rx != last_rx || dmr_call.seq != dseq)) { dseq = dmr_call.seq; home_side_b(); } }
				if (strcmp(rv.name, last_name) || rv.hz != last_hz || rv.scan != last_scan || rv.dual != last_dual) {
					home_live(); if (rv.dual != last_dual) home_side_b();
				}
			}
			if (screen == S_APP && app_id == A_SCAN) scan_draw_part(0);
			if (rv.tx != last_tx) {		// a transmission ended by itself (TX limit)
				if (!rv.tx && screen == S_HOME) { home_live(); if (radio_tx_why()[0]) toast(radio_tx_why()); }
				last_tx = rv.tx;
			}
			last_level = rv.level; last_rx = rv.rx; last_src = rv.src; last_tg = rv.tg; strcpy(last_name, rv.name); last_hz = rv.hz;
			last_scan = rv.scan; last_dual = rv.dual;
		}
		tap_ms += 100;
		if (aprs_new() && screen == S_APP && app_id == A_APRS && !call_edit) { list_set(nstations, lst_i, aprs_row); lst_small = 1; aprs_draw(); }
		if (pocsag_new() && screen == S_APP && app_id == A_PAGER && page_view < 0) { list_set(npages, 0, pager_row); pager_draw(); }
		if (sstv_new() && screen == S_APP && app_id == A_SSTV) sstv_status();
		if (screen == S_APP && app_id == A_SCOPE && scope_pass() != scope_seen) { scope_seen = scope_pass(); scope_draw_part(0); }
		if (screen == S_APP && app_id == A_HUNT && !hunt_mode) hunt_tick();
		{ static int fx; if (screen == S_APP && app_id == A_HUNT && hunt_mode && ++fx >= 2) { fx = 0; hunt_draw(0); } }
	}
	redraw_acc += ms;
	if (redraw_acc >= 1000) {			// once a second: live screens
		{	// a text came in with Text not open: a banner, as the UV-32 shows it
			static int seen_n = -1;
			if (seen_n < 0) seen_n = wxt.n;
			if (wxt.n < seen_n) seen_n = wxt.n;
			if (wxt.n > seen_n) {
				const wx_msg_t *m = &wxt.log[wxt.n - 1];
				if (m->st == WX_GOT && !(screen == S_APP && app_id == A_TEXT)) {
					text_banner(m->t, m->from);
				}
				seen_n = wxt.n;
			}
		}
		if (screen == S_APP && app_id == A_RADIOCHK) radiochk_draw(0);
		if (screen == S_APP && app_id == A_SAT) { if (sat_view >= 0) sat_detail(0); else { for (int i = lst_top; i < lst_top + LROWS && i < NSATS; i++) list_row(i); } }
		p25_track();
		if (screen == S_APP && app_id == A_P25) p25_draw(0);
		{ static uint32_t ts1, ts2; if (screen == S_APP && app_id == A_TEXT && (wxt.seq != ts1 || dmr_msg_seq != ts2)) { ts1 = wxt.seq; ts2 = dmr_msg_seq; text_draw(0); } }
		{ static uint32_t sig_seen; if (screen == S_APP && app_id == A_SIGNALS && an_heard.seq != sig_seen) { sig_seen = an_heard.seq; signals_draw(0); } }
		if (screen == S_HOME && rv.mode == 6 && !entry[0] && !chn_entry[0] && !toast_ms) {
			static uint32_t ysig;
			uint32_t s = ysf.ids ^ (rv.rx ? 0x80000000u : 0) ^ ((uint32_t)ysf.dt << 24) ^ ((uint32_t)ysf.dgid << 16);
			if (s != ysig) { ysig = s; home_side_b(); home_info(); }
		}
		if (screen == S_HOME && (rv.mode == 3 || rv.mode == 4) && !entry[0] && !chn_entry[0] && !toast_ms) {
			static uint32_t nsig;
			uint32_t s = nxdn.src ^ ((uint32_t)nxdn.dst << 16) ^ nxdn.ids ^ (rv.rx ? 0x80000000u : 0) ^ ((uint32_t)nxdn.ran << 24);
			if (s != nsig) { nsig = s; home_side_b(); }
		}
		if (screen == S_HOME && (rv.mode == 5 || rv.mode == 7 || rv.mode == 8) && !entry[0] && !chn_entry[0] && !toast_ms) {	// dPMR, M17, D-STAR
			static uint32_t osig;
			uint32_t h = 5381;
			const char *ss = rv.mode == 7 ? m17.src : rv.mode == 8 ? dstar.my : "";
			for (; *ss; ss++) h = h * 33 + (uint8_t)*ss;
			if (rv.mode == 8) for (ss = dstar.text; *ss; ss++) h = h * 33 + (uint8_t)*ss;
			uint32_t s2 = h ^ (rv.rx ? 0x80000000u : 0) ^ (rv.mode == 5 ? dpmr.id : 0) ^ (rv.mode == 7 ? (uint32_t)m17.can << 24 : 0) ^ (uint32_t)rv.mode << 28;
			if (s2 != osig) { osig = s2; home_side_b(); }
		}
		if (screen == S_HOME && rv.mode == 2 && !entry[0] && !chn_entry[0] && !toast_ms) {
			static uint32_t sig;
			uint32_t s = p25.tg ^ (p25.src << 3) ^ ((uint32_t)p25.nac << 20) ^ ((uint32_t)p25.alg << 12) ^ (rv.rx ? 0x80000000u : 0) ^ p25.lc_ok;
			if (s != sig) { sig = s; home_side_b(); }
		}
		if (fm_on) {
			uint32_t khz; int done;
			if (bcast_status(&khz, &fm_rssi, &fm_stereo, &done)) { if (done) fm_khz = khz; }
			if (screen == S_APP && app_id == A_FM) fm_draw_part(0);
		}
		redraw_acc = 0;
		if (screen == S_APP && app_id == A_GPS) gps_draw_part(0);
		if (screen == S_APP && app_id == A_CLOCK && !sw_run) clock_part(0);
		if (gps.fix != last_fix) { last_fix = gps.fix; if (screen == S_HOME && !toast_ms) { home_gps(); status_bar(); } }
		else if (screen == S_HOME && !toast_ms) home_gps();
	}
}
