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
#include "language.h"
#include "aprs_app.h"
#include "c7000.h"
#include "geo.h"
#include "morse.h"

static void cwb_draw(int full); static void cwb_key_in(int k); static uint8_t mo_page;	// (cwb.inc: the CW beacon, the app's second page)
// ---- Morse: type a message; OK plays it here (practice), # sends it on the air (FM, a 700 Hz tone);
// * a practice group: five random letters played, shown after ----
static char mo_txt[33]; static int mo_n, mo_tap = -1, mo_tapi, mo_wpm = 15; static uint32_t mo_tap_ms;
static char mo_quiz[8]; static int mo_show;
void morse_draw(int full)
{
	char t[80], *p;
	if (mo_page) { cwb_draw(full); return; }
	if (full) {
		app_title(ui_tr(TXT_TOOLS_MORSE));
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, ui_tr(TXT_MORSE_PRACTICE), C_DIM, C_BG);	// 1.7: "delete" whole ("del")
		gfx_text_c(&f_tiny, SAFE_W / 2, 254, ui_tr(TXT_MORSE_PLAY_HINT), C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, ui_tr(TXT_MORSE_SPEED_HINT), C_DIM, C_BG);
	}
	gfx_round(CARD_X, 52, CARD_W, 190, 14, C_CARD, C_BG);
	p = put_u(t, (uint32_t)mo_wpm, 1, ' '); put_s(p, ui_tr(TXT_MORSE_WPM));
	gfx_text_c(&f_small, SAFE_W / 2, 60, t, C_DIM, C_CARD);
	text_fit(&f_med, 16, 92, mo_n ? mo_txt : ui_tr(TXT_MORSE_ENTER), mo_n ? C_TEXT : C_DIM, C_CARD, 206);
	if (mo_n) {				// the code of the last letter, as dots and dashes
		const char *code = morse_alnum(mo_txt[mo_n - 1]);
		if (code) gfx_text_c(&f_big, SAFE_W / 2, 130, code, C_YELLOW, C_CARD);
	}
	if (mo_quiz[0]) gfx_text_c(&f_med, SAFE_W / 2, 196, mo_show ? mo_quiz : "? ? ? ? ?", mo_show ? C_GREEN : C_DIM, C_CARD);
}
static int morse_send(const char *s, int air)	// plays (air: keys the radio, a tone instead of the mic); 0 refused
{
	uint32_t dot = 1200 / (uint32_t)mo_wpm;
	if (air && radio_digital()) { ui_toast(ui_tr(TXT_MORSE_NEED_FM)); return 0; }	// 1.8 test10 (wavex-uv32 #203)
	if (air) { if (!radio_ptt(1)) { ui_toast(ui_tr_radio_notice(radio_tx_why())); return 0; } delay_ms(300); }
	for (; *s; s++) {
		wd_feed();		// 1.5: a long text at 5 wpm takes longer than the watchdog's 4 s (Settings > Watchdog)
		if (*s == ' ') { delay_ms(dot * 7); continue; }
		const char *code = morse_alnum(*s);
		if (!code) continue;
		for (const char *c = code; *c; c++) {
			wd_feed();
			uint32_t len = *c == '-' ? dot * 3 : dot;
			if (air) { c7_tone(700); delay_ms(len); c7_tone(0); delay_ms(dot); }
			else { beep_tone(700, len); beep_tone(0, dot); }
		}
		if (air) delay_ms(dot * 2); else beep_tone(0, dot * 2);
	}
	if (air) { delay_ms(200); radio_ptt(0); } else beep_done();
	return 1;
}
void morse_key(int k)
{
	if (mo_page) { cwb_key_in(k); return; }
	if (k == K_DOWN || k == K_UP) { mo_tap = -1; mo_page = 1; cwb_draw(1); return; }
	if (k >= K_0 && k <= K_9) {
		static const char *const mt[10] = { " 0", "1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };
		int d = k - K_0, n = (int)strlen(mt[d]);
		if (d == mo_tap && mo_tap_ms < 1000 && mo_n) { mo_tapi = (mo_tapi + 1) % n; mo_txt[mo_n - 1] = mt[d][mo_tapi]; }
		else if (mo_n < 32) { mo_tapi = 0; mo_txt[mo_n++] = mt[d][0]; mo_txt[mo_n] = 0; }
		mo_tap = d; mo_tap_ms = 0; morse_draw(0); return;
	}
	mo_tap = -1;
	if (k == K_P1 || k == K_P2) { mo_wpm = k == K_P2 ? (mo_wpm < 30 ? mo_wpm + 1 : 30) : (mo_wpm > 5 ? mo_wpm - 1 : 5); morse_draw(0); return; }
	if (k == K_OK && mo_n) { morse_send(mo_txt, 0); return; }
	if (k == K_HASH && mo_n) { morse_send(mo_txt, 1); morse_draw(1); return; }
	if (k == K_STAR) {			// practice: listen first, then * again shows them
		if (mo_quiz[0] && !mo_show) { mo_show = 1; morse_draw(0); return; }
		for (int i = 0; i < 5; i++) mo_quiz[i] = (char)('A' + (board_ticks() >> (3 + i * 3)) % 26);
		mo_quiz[5] = 0; mo_show = 0; morse_draw(0);
		char g[12]; int n = 0; for (int i = 0; i < 5; i++) { g[n++] = mo_quiz[i]; } g[n] = 0;
		morse_send(g, 0);
		return;
	}
}
int morse_back(void) { if (!mo_n) return 0; mo_txt[--mo_n] = 0; morse_draw(0); return 1; }

// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: a CW beacon, as the one of the APRS LoRa+ tracker (EA7JRS), and a fox for hunts. The second page of the
// Morse app (Down). On this radio CW is a 700 Hz tone on FM (MCW), on the channel or VFO frequency you are on.
//  - Beacon: a text every so many minutes, with the tracker's fields: {CALL} your callsign, {LOC} the 6-character
//    locator from the GPS, {VBAT} the battery in volts. "VVV DE EA7JRS IM76HR" is what the tracker's CW listening and
//    the rotor read. After the text, if chosen, one-second dashes at stepped power (high, mid, low), as the tracker's
//    "beaconDashes" and the IBP beacons do: whoever hears it knows the margin by how many dashes get through.
//  - Fox: MOE, MOI, MOS, MOH or MO5 for its minute of every five (by the clock), ended with your callsign; MO is the
//    homing beacon, sent every so many minutes.
// It waits for a quiet channel, only sends from the home screen or the Morse app, and any key stops it.
// A fourth mode is ARTS (further down). 1.5: kept in saved.x[41..42] (x[4..8] are the P25 scan systems): x[41] the
// mode (2 bits), interval (3) and text (3); x[42] the dashes (2), the fox (3) and the ARTS interval (2).

#define CWB_MODE  ((int)xbits(41, 0, 2))	// 0 off, 1 beacon, 2 fox, 3 ARTS
#define CWB_EVERY ((int)xbits(41, 2, 3))	// index into cwb_min
#define CWB_TEXT  ((int)xbits(41, 5, 3))	// 0..4 the texts below, 5 the one typed in the Morse app
#define CWB_DASH  ((int)xbits(42, 0, 2))	// 0 none, 2 high + low, 3 high + mid + low
#define CWB_FOX   ((int)(xbits(42, 2, 3) % 6))	// 0 MO (homing), 1..5 MOE MOI MOS MOH MO5
static const uint8_t cwb_min[8] = { 1, 2, 3, 5, 10, 15, 30, 60 };
static const char *const cwb_preset[5] = { "VVV DE {CALL} {LOC}", "DE {CALL}/B {LOC} V{VBAT}", "CQ CQ DE {CALL} {CALL} K", "TEST DE {CALL}", "QRZ DE {CALL} K" };
static const char *const cwb_fox[6] = { "MO", "MOE", "MOI", "MOS", "MOH", "MO5" };
static uint8_t cwb_row, cwb_last_min = 255;
static uint32_t cwb_since = 0xFFFFFFFFu, cwb_quiet, cwb_el;
static const char *cwb_note = "";
// Store language-independent status messages so changing language also updates the last status.
static const char *cw_status_display(const char *s)
{
    static const ui_text_id_t ids[] = { TXT_CW_DCS_BOTH, TXT_CW_HAM_ONLY, TXT_CW_NEED_FM, TXT_CW_REGION_1, TXT_CW_REGION_2, TXT_CW_REGION_3, TXT_CW_STOPPED, TXT_MSG_SENT, TXT_RADIO_SET_CALLSIGN_FIRST };
    for (unsigned i = 0; i < sizeof ids / sizeof ids[0]; i++)
        if (!strcmp(s, ui_tr_english(ids[i]))) return ui_tr(ids[i]);
    return ui_tr_radio_notice(s);
}


const char *cwb_code(char c)
{
	if (c >= 'a' && c <= 'z') c = (char)(c - 32);
	const char *code = morse_alnum(c);
	if (code) return code;
	switch (c) { case '/': return "-..-."; case '.': return ".-.-.-"; case ',': return "--..--"; case '?': return "..--..";
		case '=': return "-...-"; case '-': return "-....-"; case '+': return ".-.-."; }
	return 0;
}
void cwb_expand(char *out, int max, const char *in)	// {CALL} {LOC} {VBAT}, as the tracker
{
	int n = 0;
	for (; *in && n < max - 1; in++) {
		if (*in != '{') { out[n++] = *in; continue; }
		char f[12]; f[0] = 0;
		if (!memcmp(in, "{CALL}", 6)) { int k = 0; while (saved.call[k] && k < 8) { f[k] = saved.call[k]; k++; } f[k] = 0; in += 5; }
		else if (!memcmp(in, "{LOC}", 5)) { if (gps.fix) {		// Maidenhead, 6 characters
			uint32_t lo = (uint32_t)(gps.lon_e5 + 18000000), la = (uint32_t)(gps.lat_e5 + 9000000);
			f[0] = (char)('A' + lo / 2000000); f[1] = (char)('A' + la / 1000000); f[2] = (char)('0' + lo % 2000000 / 200000); f[3] = (char)('0' + la % 1000000 / 100000);
			f[4] = (char)('A' + lo % 200000 * 24 / 200000); f[5] = (char)('A' + la % 100000 * 24 / 100000); f[6] = 0;
		} in += 4; }
		else if (!memcmp(in, "{VBAT}", 6)) { if (rv.battery_mv) { char *p = put_u(f, rv.battery_mv / 1000u, 1, ' '); *p++ = '.'; *put_u(p, rv.battery_mv % 1000u / 100u, 1, '0') = 0; } in += 5; }
		else { out[n++] = *in; continue; }
		for (int k = 0; f[k] && n < max - 1; k++) out[n++] = f[k];
	}
	while (n && out[n - 1] == ' ') n--;		// (a field with nothing to say leaves no gap at the end)
	out[n] = 0;
}
static const char *cwb_text(void) { return CWB_TEXT < 5 ? cwb_preset[CWB_TEXT] : mo_n ? mo_txt : cwb_preset[0]; }
int cwb_wait(uint32_t ms)		// 0: a key was pressed (stop)
{
	// (1.5: the watchdog fed meanwhile: a beacon text or the fox's minute is far longer than its 4 s, Settings > Watchdog)
	while (ms) { uint32_t d = ms > 10 ? 10 : ms; delay_ms(d); wd_feed(); ms -= d; cwb_el += d; if (keys_scan() != K_NONE) return 0; }
	return 1;
}
int cwb_key(const char *s)		// the text as tone on the air (the radio already transmitting)
{
	uint32_t dot = 1200 / (uint32_t)mo_wpm;
	for (; *s; s++) {
		if (*s == ' ') { if (!cwb_wait(dot * 4)) return 0; continue; }	// (with the 3 after the letter: 7)
		const char *c = cwb_code(*s);
		if (!c) continue;
		for (; *c; c++) {
			c7_tone(700);
			int ok = cwb_wait(*c == '-' ? dot * 3 : dot);
			c7_tone(0);
			if (!ok || !cwb_wait(dot)) return 0;
		}
		if (!cwb_wait(dot * 2)) return 0;
	}
	return 1;
}
static void cwb_send(void)			// one beacon (or the fox's minute), now
{
	char t[72];
	int fox = CWB_MODE == 2, ok;
	if (!saved.call[0]) { cwb_note = ui_tr_english(TXT_RADIO_SET_CALLSIGN_FIRST); return; }
	if (radio_digital()) { cwb_note = ui_tr_english(TXT_CW_NEED_FM); return; }	// 1.8 test10 (wavex-uv32 #203): it keyed up the DMR talk group
	while (keys_scan() != K_NONE) delay_ms(10);	// (the key that asked for it)
	if (!radio_ham_tx()) { static const ui_text_id_t n[4] = { TXT_CW_HAM_ONLY, TXT_CW_REGION_1, TXT_CW_REGION_2, TXT_CW_REGION_3 }; cwb_note = ui_tr_english(n[radio_region() & 3]); return; }	// (radio_ptt lets GMRS voice through; a CW beacon is not for there)
	if (!radio_ptt(1)) { cwb_note = radio_tx_why(); return; }
	cwb_el = 0;
	ok = cwb_wait(300);
	if (fox && CWB_FOX) {				// its minute: the letters over and over, then who it is
		while (ok && cwb_el < 50000) ok = cwb_key(cwb_fox[CWB_FOX]) && cwb_wait(1200u / (uint32_t)mo_wpm * 7);
		if (ok) { cwb_expand(t, sizeof t, "DE {CALL}"); ok = cwb_key(t); }
	} else {
		cwb_expand(t, sizeof t, fox ? "MO MO MO DE {CALL}" : cwb_text());
		ok = cwb_key(t);
		for (int i = 0; ok && !fox && i < CWB_DASH; i++) {	// dashes at stepped power: high, (mid,) low
			radio_ptt(0);
			radio_set_power(CWB_DASH == 2 ? (i ? 0 : 2) : 2 - i);
			ok = cwb_wait(150) && radio_ptt(1) && cwb_wait(250);
			if (ok) { c7_tone(700); ok = cwb_wait(1000); c7_tone(0); }
		}
		radio_set_power(ui_setting(SET_POWER)->v);
	}
	if (ok) cwb_wait(200);
	c7_tone(0);
	radio_ptt(0);
	cwb_note = ok ? ui_tr_english(TXT_MSG_SENT) : ui_tr_english(TXT_CW_STOPPED);
	while (keys_scan() != K_NONE) delay_ms(10);
}
static void cwb_draw(int full);
// ---- ARTS, as Yaesu's (Auto Range Transponder System): both radios on the same DCS code; each sends about a second
// of carrier with the code every 25 s (15 or 30 can be set); hearing the other's is IN RANGE, four polls with nothing
// is OUT OF RANGE; the callsign in Morse every 10 minutes. The code is the channel's or the VFO's DCS (both ways).
// Which way up this radio sends DCS against a Yaesu has to be tried with one: if they do not hear each other, the other
// name of the code will do (023 on one is 047 on the other).
#define ARTS_EVERY ((int)xbits(42, 5, 2))	// index into arts_s
static const uint8_t arts_s[3] = { 25, 15, 30 };
static uint8_t arts_in, arts_any; static uint32_t arts_poll_ms, arts_heard_ms, arts_id_ms;
static int arts_dcs(void) { return (radio_tx_tone() & 0x8000) && radio_tone() == radio_tx_tone(); }
static void arts_poll(void)
{
	if (radio_digital()) { cwb_note = ui_tr_english(TXT_CW_NEED_FM); return; }	// 1.8 test10 (wavex-uv32 #203)
	while (keys_scan() != K_NONE) delay_ms(10);
	if (!radio_ham_tx()) { cwb_note = ui_tr_english(TXT_CW_HAM_ONLY); return; }	// (as the beacon: #44's check)
	if (!radio_ptt(1)) { cwb_note = radio_tx_why(); return; }
	if (arts_id_ms >= 600000 && saved.call[0]) {	// who it is, every 10 minutes
		char t[24]; arts_id_ms = 0;
		cwb_expand(t, sizeof t, "DE {CALL}");
		if (cwb_wait(300)) cwb_key(t);
		c7_tone(0);
	} else cwb_wait(1000);
	radio_ptt(0);
	cwb_note = "";
}
static void arts_tick(uint32_t ms, int here)
{
	uint32_t every = (uint32_t)arts_s[ARTS_EVERY % 3] * 1000u;
	if (arts_id_ms < 600000) arts_id_ms += ms;
	if (arts_heard_ms < 0xFFFFFF) arts_heard_ms += ms;
	if (!arts_dcs()) { cwb_note = ui_tr_english(TXT_CW_DCS_BOTH); return; }
	if (rv.rx) {				// the squelch opens only with the code: the other station
		arts_heard_ms = 0;
		if (!arts_in) { arts_in = 1; arts_any = 1; aprs_note_banner("ARTS", ui_tr(TXT_CW_IN_RANGE), RGB(0x1E, 0x8E, 0x3E), 1); }
	} else if (arts_in && arts_heard_ms > 4 * every + 5000) { arts_in = 0; aprs_note_banner("ARTS", ui_tr(TXT_CW_OUT_RANGE), C_ORANGE, 3); }
	if ((arts_poll_ms += ms) < every || !here || rv.rx || rv.tx) return;
	arts_poll_ms = 0;
	arts_poll();
}
static void cwb_tick(uint32_t ms)
{
	if (rv.rx || rv.tx) cwb_quiet = 0; else if (cwb_quiet < 60000) cwb_quiet += ms;
	{ static uint8_t told; if (!told && ui_screen_current() == S_HOME) { told = 1; if (CWB_MODE) ui_toast(CWB_MODE == 3 ? ui_tr(TXT_CW_ARTS_ON) : CWB_MODE == 2 ? ui_tr(TXT_CW_FOX_ON) : ui_tr(TXT_CW_BEACON_ON)); } }	// 1.5: it sends by itself
	if (CWB_MODE == 3) { arts_tick(ms, ui_screen_current() == S_HOME || (ui_is_app(A_MORSE))); return; }
	if (!CWB_MODE) { cwb_since = 0xFFFFFFFFu; return; }
	uint32_t every = (uint32_t)cwb_min[CWB_EVERY & 7] * 60000u;
	if (cwb_since == 0xFFFFFFFFu) cwb_since = every > 10000 ? every - 10000 : 0;	// the first one 10 s after it is turned on
	else if (cwb_since < every) cwb_since += ms;
	int here = ui_screen_current() == S_HOME || (ui_is_app(A_MORSE));
	int due;
	if (CWB_MODE == 2 && CWB_FOX) {		// its minute of every five, once
		due = rv.minute % 5 == CWB_FOX - 1 && rv.minute != cwb_last_min;
		if (due && here && cwb_quiet >= 500) cwb_last_min = rv.minute;
	} else due = cwb_since >= every;
	if (!due || !here || cwb_quiet < (CWB_MODE == 2 && CWB_FOX ? 500u : 2000u)) return;	// (a busy channel: it waits)
	if (!radio_duty_ok()) { cwb_note = radio_tx_why(); return; }	// 1.5 (PR #86): 50 % of 6 minutes used: it waits
	cwb_since = 0;
	cwb_send();
	if (ui_is_app(A_MORSE) && mo_page) cwb_draw(0);
}
static void cwb_draw(int full)
{
	char t[72], *p;
	static const ui_text_id_t lab[5] = { TXT_CW_MODE, TXT_CW_EVERY, TXT_CW_TEXT, TXT_CW_SPEED, TXT_CW_DASHES };
	if (full) {
		app_title(ui_tr(TXT_CW_TITLE));
		gfx_round(CARD_X, 52, CARD_W, 104, 14, C_CARD, C_BG);
		gfx_round(CARD_X, 162, CARD_W, 84, 14, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 254, ui_tr(TXT_CW_ROW_HINT), C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, ui_tr(TXT_CW_SEND_HINT), C_DIM, C_BG);
	}
	int fox = CWB_MODE == 2, arts = CWB_MODE == 3;
	for (int i = 0; i < 5; i++) {
		int y = 56 + i * 19;
		int sel = i == cwb_row; color_t bg = sel ? (SEL_ON ? C_SELBG : C_GROUP) : C_CARD;
		gfx_fill(12, y, 198, 19, bg);
		gfx_text(&f_small, 16, y, i == 1 && fox ? ui_tr(TXT_CW_FOX) : ui_tr(lab[i]), SEL_TX(C_DIM, sel), bg);
		p = t;
		if (i == 0) put_s(p, CWB_MODE == 1 ? ui_tr(TXT_CW_BEACON) : fox ? ui_tr(TXT_CW_FOX_ARDF) : arts ? "ARTS (Yaesu)" : ui_tr(TXT_VAL_OFF));
		else if (arts) { if (i == 1) { p = put_u(p, arts_s[ARTS_EVERY % 3], 1, ' '); put_s(p, " s"); } else put_s(p, "--"); }
		else if (i == 1 && fox) { p = put_s(p, cwb_fox[CWB_FOX]); if (CWB_FOX) { p = put_s(p, "  min "); p = put_u(p, (uint32_t)CWB_FOX, 1, ' '); put_s(p, ui_tr(TXT_CW_OF_5)); } else { p = put_s(p, "  "); p = put_u(p, cwb_min[CWB_EVERY & 7], 1, ' '); put_s(p, " min"); } }
		else if (i == 1) { p = put_u(p, cwb_min[CWB_EVERY & 7], 1, ' '); put_s(p, " min"); }
		else if (i == 2) { if (fox) put_s(p, "--"); else if (CWB_TEXT < 5) { p = put_s(p, ui_tr(TXT_CW_TEXT_PREFIX)); *put_u(p, (uint32_t)CWB_TEXT + 1, 1, ' ') = 0; } else put_s(p, ui_tr(TXT_CW_TYPED)); }
		else if (i == 3) { p = put_u(p, (uint32_t)mo_wpm, 1, ' '); put_s(p, " wpm"); }
		else put_s(p, fox ? "--" : CWB_DASH == 2 ? ui_tr(TXT_CW_HIGH_LOW) : CWB_DASH == 3 ? ui_tr(TXT_CW_HML) : ui_tr(TXT_VAL_OFF));
		gfx_text_r(&f_small, 204, y, t, SEL_TX(i == 0 && CWB_MODE ? C_GREEN : C_TEXT, sel), bg);
	}
	// what goes out, and when
	gfx_fill(12, 166, 198, 76, C_CARD);
	if (arts) {
		uint16_t d = radio_tx_tone();
		gfx_text(&f_med, 16, 170, arts_in ? ui_tr(TXT_CW_IN_RANGE) : ui_tr(TXT_CW_OUT_RANGE), arts_in ? C_GREEN : C_ORANGE, C_CARD);
		if (arts_dcs()) {
			p = put_s(t, "DCS "); *p++ = (char)('0' + ((d >> 6) & 7)); *p++ = (char)('0' + ((d >> 3) & 7)); *p++ = (char)('0' + (d & 7)); *p++ = d & 0x4000 ? 'I' : 'N';
			if (arts_any) { p = put_s(p, ui_tr(TXT_CW_HEARD)); p = put_u(p, arts_heard_ms / 1000u, 1, ' '); p = put_s(p, ui_tr(TXT_TIME_AGO_S)); }
			*p = 0;
			gfx_text(&f_small, 16, 204, t, C_TEXT, C_CARD);
		}
		else gfx_text(&f_small, 16, 204, ui_tr(TXT_CW_DCS), C_ORANGE, C_CARD);
		if (cwb_note[0] && arts_dcs()) gfx_text(&f_tiny, 16, 226, cw_status_display(cwb_note), C_ORANGE, C_CARD);
		return;
	}
	if (fox && CWB_FOX) { p = put_s(t, cwb_fox[CWB_FOX]); p = put_s(p, " "); p = put_s(p, cwb_fox[CWB_FOX]); p = put_s(p, " ... "); cwb_expand(p, 24, "DE {CALL}"); }
	else cwb_expand(t, sizeof t, fox ? "MO MO MO DE {CALL}" : cwb_text());
	{	// on two lines, broken at a space
		int n = (int)strlen(t), cut = n;
		if (n > 21) { cut = 21; while (cut > 8 && t[cut] != ' ') cut--; }
		char c = t[cut]; t[cut] = 0;
		gfx_text(&f_small, 16, 168, t, C_YELLOW, C_CARD);
		t[cut] = c;
		if (cut < n) text_fit(&f_small, 16, 186, t + cut + (c == ' '), C_YELLOW, C_CARD, 206);
	}
	p = t;
	if (!saved.call[0]) put_s(p, ui_tr(TXT_RADIO_SET_CALLSIGN_FIRST));
	else if (!CWB_MODE) put_s(p, cwb_note[0] ? cw_status_display(cwb_note) : ui_tr(TXT_VAL_OFF));
	else if (fox && CWB_FOX) { p = put_s(p, ui_tr(TXT_CW_MINUTES)); p = put_u(p, (uint32_t)CWB_FOX - 1, 1, ' '); p = put_s(p, ", "); p = put_u(p, (uint32_t)CWB_FOX + 4, 1, ' '); p = put_s(p, ", "); p = put_u(p, (uint32_t)CWB_FOX + 9, 1, ' '); put_s(p, " ..."); }
	else {
		uint32_t every = (uint32_t)cwb_min[CWB_EVERY & 7] * 60000u, left = cwb_since == 0xFFFFFFFFu ? 10 : cwb_since >= every ? 0 : (every - cwb_since) / 1000u;
		if (!left) put_s(p, ui_tr(TXT_CW_WAIT));
		else { p = put_s(p, ui_tr(TXT_CW_NEXT)); p = put_u(p, left / 60, 1, ' '); *p++ = ':'; *put_u(p, left % 60, 2, '0') = 0; }
	}
	gfx_text(&f_small, 16, 208, t, CWB_MODE ? C_TEXT : C_DIM, C_CARD);
	if (cwb_note[0] && CWB_MODE) gfx_text(&f_tiny, 16, 228, cw_status_display(cwb_note), C_DIM, C_CARD);
}
static void cwb_key_in(int k)
{
	if (k == K_UP) { if (cwb_row) cwb_row--; else { mo_page = 0; morse_draw(1); return; } }
	else if (k == K_DOWN) { if (cwb_row < 4) cwb_row++; }
	else if (k == K_HASH && CWB_MODE == 3) { if (arts_dcs()) { arts_poll_ms = 0; arts_poll(); } cwb_draw(1); return; }
	else if (k == K_HASH) { cwb_note = ""; cwb_send(); cwb_since = 0; cwb_draw(1); return; }
	else if (k == K_OK || k == K_P1 || k == K_P2) {
		int d = k == K_P1 ? -1 : 1, fox = CWB_MODE == 2;
		if (cwb_row == 0) { xbits_set(41, 0, 2, (CWB_MODE + 4 + d) % 4); cwb_since = 0xFFFFFFFFu; cwb_last_min = 255; cwb_note = ""; arts_in = 0; arts_any = 0; arts_poll_ms = 0xFFFFFF; arts_id_ms = 600000; }
		else if (CWB_MODE == 3) { if (cwb_row == 1) xbits_set(42, 5, 2, (ARTS_EVERY % 3 + 3 + d) % 3); }
		else if (cwb_row == 1 && fox && k == K_OK) xbits_set(42, 2, 3, (CWB_FOX + 1) % 6);	// OK: the fox; P1 P2: MO's minutes
		else if (cwb_row == 1) { xbits_set(41, 2, 3, ((CWB_EVERY & 7) + 8 + d) % 8); cwb_since = 0xFFFFFFFFu; }
		else if (cwb_row == 2 && !fox) xbits_set(41, 5, 3, (CWB_TEXT + 6 + d) % 6);
		else if (cwb_row == 3) mo_wpm = mo_wpm + d < 5 ? 5 : mo_wpm + d > 30 ? 30 : mo_wpm + d;
		else if (cwb_row == 4 && !fox) xbits_set(42, 0, 2, CWB_DASH == 0 ? 2 : CWB_DASH == 2 ? 3 : 0);
		settings_dirty();
	}
	cwb_draw(0);
}

int morse_wpm(void) { return mo_wpm; }
void morse_elapsed(uint32_t ms) { mo_tap_ms += ms; }

void morse_tick(uint32_t ms)
{
	static uint32_t elapsed;
	cwb_tick(ms);
	if (ui_is_app(A_MORSE) && mo_page && (elapsed += ms) >= 1000) { elapsed = 0; cwb_draw(0); }
}
