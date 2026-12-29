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
#include "net.h"
#include "port.h"
#include "version.h"

// ---- Reference: pages of radio facts to look up in the field. Up/Down scroll, P1/P2 page ----
static const char *const ref_title[] = { "Phonetic alphabet", "Q codes", "2 m band (US)", "70 cm band (US)", "GMRS / FRS", "Signal reports", "Weather radio", "Common tones" };
static const char *const ref_text[] = {
	"A Alfa      N November\nB Bravo     O Oscar\nC Charlie   P Papa\nD Delta     Q Quebec\nE Echo      R Romeo\nF Foxtrot   S Sierra\nG Golf      T Tango\nH Hotel     U Uniform\nI India     V Victor\nJ Juliett   W Whiskey\nK Kilo      X X-ray\nL Lima      Y Yankee\nM Mike      Z Zulu",
	"QRM  interference\nQRN  static, noise\nQRO  more power\nQRP  low power\nQRT  stopping\nQRZ  who is calling?\nQSB  signal fading\nQSL  received, confirm\nQSO  a contact\nQSY  change frequency\nQTH  location",
	"144.00-144.10  CW, weak\n144.10-144.30  SSB\n144.39  APRS\n145.10-145.50  rpt, -600k\n145.80  ISS, satellites\n146.52  national simplex\n146.61-147.00  rpt, -600k\n147.00-147.39  rpt, +600k\nSimplex: 146.40-146.58",
	"420-432  ATV, links\n432.10  SSB, weak signal\n435-438  satellites\n440-445  repeaters\n  input +5 MHz above\n  (ARS sets it)\n446.00  national simplex\n441.00  DMR simplex",
	"1-7  462.5625-.7125\n  5 W, shared with FRS\n8-14  467.5625-.7125\n  0.5 W, narrow\n15-22  462.550-.725\n  50 W, repeater outputs\nRepeater input +5 MHz\nGMRS needs a license\n(FCC, no test, 10 years)",
	"R  readability 1-5\n  1 unreadable, 5 perfect\nS  strength 1-9\n  S9 = -73 dBm (HF),\n  -93 dBm (VHF/UHF)\nT  tone 1-9 (CW)\n59  a perfect phone report\n599  a perfect CW report",
	"NOAA weather radio\n1  162.550   5  162.450\n2  162.400   6  162.500\n3  162.475   7  162.525\n4  162.425\nThe Weather app shows\nwhich one is strongest",
	"CTCSS often used here:\n100.0  103.5  110.9\n114.8  123.0  127.3\n131.8  136.5  141.3\n146.2  151.4  156.7\nTools > Tone scan finds\nthe one a station uses",
};
#define NREF ((int)(sizeof ref_title / sizeof ref_title[0]))
static int ref_page, ref_top;
void ref_draw(void)
{
	app_title(ref_title[ref_page]);
	gfx_round(CARD_X, 50, CARD_W, 220, 14, C_CARD, C_BG);
	const char *s = ref_text[ref_page];
	int line = 0, y = 58;
	while (*s) {
		char l[40]; int n = 0;
		while (*s && *s != '\n' && n < 39) l[n++] = *s++;
		l[n] = 0; if (*s == '\n') s++;
		if (line++ < ref_top) continue;
		if (y > 250) break;
		char *gap = 0; for (int i = 1; l[i] && l[i + 1] && l[i + 2]; i++) if (l[i] == ' ' && l[i + 1] == ' ' && l[i + 2] == ' ') { gap = &l[i]; break; }		// two columns: the second one lined up at the middle
		if (gap && gap != l) { char *r = gap; while (*r == ' ') r++; *gap = 0; gfx_text(&f_small, 14, y, l, C_TEXT, C_CARD); gfx_text(&f_small, 112, y, r, C_TEXT, C_CARD); }
		else gfx_text(&f_small, 14, y, l, C_TEXT, C_CARD);
		y += 20;
	}
	char t[80], *p = put_u(t, (uint32_t)ref_page + 1, 1, ' '); *p++ = '/'; p = put_u(p, NREF, 1, ' '); put_s(p, "   P1 P2: page   Up Dn: scroll");	// 1.7: what Up / Down do
	gfx_text_c(&f_tiny, SAFE_W / 2, 284, t, C_DIM, C_BG);
}
void ref_key(int k)
{
	if (k == K_P2 || k == K_P1) { ref_page = (ref_page + (k == K_P2 ? 1 : NREF - 1)) % NREF; ref_top = 0; }
	else if (k == K_DOWN) { int n = 1; for (const char *s = ref_text[ref_page]; *s; s++) n += *s == '\n'; if (ref_top + 10 < n) ref_top++; }
	else if (k == K_UP) { if (ref_top) ref_top--; }
	else return;
	ref_draw();
}
// ---- CB: the 40 US channels, receive only (the radio may not transmit there), AM like most CB traffic; # AM / FM ----
static const uint16_t cb_khz[40] = { 26965, 26975, 26985, 27005, 27015, 27025, 27035, 27055, 27065, 27075, 27085, 27105, 27115,
	27125, 27135, 27155, 27165, 27175, 27185, 27205, 27215, 27225, 27255, 27235, 27245, 27265, 27275, 27285, 27295, 27305,
	27315, 27325, 27335, 27345, 27355, 27365, 27375, 27385, 27395, 27405 };	// (23 sits between 25 and 26)
// 1.1.3: Settings > CB channels: the same 40 in AM or FM, Poland's "zeros" (5 kHz lower), or the UK's 27/81 band in FM
static uint32_t cb_hz(int i)
{
	int r = ui_setting(SET_CBREG)->v;
	if (r == 4) return 27601250u + 10000u * (uint32_t)i;		// UK FM: 27.60125-27.99125 MHz
	return (uint32_t)cb_khz[i] * 1000u - (r == 2 || r == 3 ? 5000u : 0u);
}
static void cb_row(int i, char *a, char *b)
{
	char *p = put_s(a, "CH "); p = put_u(p, (uint32_t)i + 1, 1, ' ');
	if (ui_setting(SET_CBREG)->v != 4) { if (i == 8) put_s(p, "  emergency"); else if (i == 18) put_s(p, "  highway"); }
	uint32_t hz = cb_hz(i);
	p = put_u(b, hz / 1000000u, 1, ' '); *p++ = '.'; p = put_u(p, hz / 1000u % 1000u, 3, '0');
	if (hz % 1000u) put_u(p, hz % 1000u / 10u, 2, '0');
}
static int cb_i = 18;
void cb_open(void) { list_set(ui_screen_list(), 40, cb_i, cb_row); }
void cb_draw(void) { list_draw(ui_screen_list(), cb_is_fm() ? "CB radio  FM" : "CB radio  AM", cb_is_fm() ? "OK: listen (receive only)  #: AM" : "OK: listen (receive only)  #: FM"); }
static void cb_mod_toggle(void)		// EA7JRS: # in the list: AM <-> FM, kept (x[45] bits 3-4) until the CB band changes
{
	xbits_set(45, 3, 2, cb_is_fm() ? 1u : 2u); settings_dirty(); cb_apply();
	radio_retune();			// on a CB channel now: heard the new way at once
	cb_draw(); ui_toast(cb_is_fm() ? "CB in FM" : "CB in AM");
}

// ---- Clone to radio: this radio's settings and channels to another WaveX DM-32 over a radio-to-radio cable ----
void clone_draw(void)
{
	app_title("Clone to radio");
	empty_card_at(52, IC_DUAL, C_TEAL, "Copy to another DM-32", "Settings and channels go over", "a radio-to-radio clone cable");
	gfx_text_c(&f_tiny, SAFE_W / 2, 220, "Other radio: WaveX " WAVEX_VERSION, C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 236, "turned on, Cable = PC link", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 252, "It keeps its own IDs, keys, PIN", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 276, "OK: send   Back: leave", C_DIM, C_BG);
}
void clone_key(int k)
{
	if (k != K_OK) return;
	ui_toast("Sending...");
	const char *why = port_clone();
	ui_toast(why[0] ? why : "Copied, other radio restarts");
}


// ---- DTMF dialer: type a sequence, # sends it on the air (FM), 100 ms a digit ----
static char df_txt[24]; static int df_n;
void dtmf_draw(int full)
{
	if (full) { app_title("DTMF dialer"); gfx_text_c(&f_tiny, SAFE_W / 2, 262, "0-9 * #: digits   P1 P2: A B", C_DIM, C_BG); gfx_text_c(&f_tiny, SAFE_W / 2, 278, "OK: send on air   Back: delete", C_DIM, C_BG); }
	gfx_round(CARD_X, 60, CARD_W, 70, 14, C_CARD, C_BG);
	if (df_n) text_fit(&f_big, 14, 82, df_txt, C_TEXT, C_CARD, SAFE_W - 10);
	else gfx_text_c(&f_med, SAFE_W / 2, 84, "Type digits", C_SEP, C_CARD);
	gfx_round(CARD_X, 140, CARD_W, 110, 14, C_CARD, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 150, "Repeater control, autopatch,", C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 166, "EchoLink and AllStar nodes", C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 194, "While talking on FM, the", C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 210, "keypad sends DTMF too", C_DIM, C_CARD);
}
int dtmf_back(void) { if (!df_n) return 0; df_txt[--df_n] = 0; dtmf_draw(0); return 1; }
void dtmf_key(int k)
{
	char c = 0;
	if (k >= K_0 && k <= K_9) c = (char)('0' + k - K_0);
	else if (k == K_STAR) c = '*'; else if (k == K_HASH) c = '#'; else if (k == K_P1) c = 'A'; else if (k == K_P2) c = 'B';
	if (c) { if (df_n < 22) { df_txt[df_n++] = c; df_txt[df_n] = 0; } dtmf_draw(0); return; }
	if (k != K_OK || !df_n) return;
	if (rv.mode) { ui_toast("DTMF needs an FM channel"); return; }
	if (!radio_ptt(1)) { ui_toast(radio_tx_why()); return; }
	delay_ms(dtmflead_ms[ui_setting(SET_DTMFLEAD)->v % 6]);	// EA7JRS (#66): Settings > FM > DTMF lead-in, for repeaters and EchoLink
	for (int i = 0; i < df_n; i++) { radio_dtmf(df_txt[i]); delay_ms(100); radio_tick_dtmf_off(); delay_ms(60); }
	delay_ms(150); radio_ptt(0);
	ui_toast("Sent");
	dtmf_draw(1);
}


// ---- Network: the radio as a tiny IP host on the cable (net.h) ----
static uint32_t net_seen = 0xFFFFFFFF; static int net_was = -1;
void net_draw(int full)
{
	char t[80], *p;
	if (full) {
		app_title("Network");
		gfx_round(CARD_X, 160, CARD_W, 98, 14, C_CARD, C_BG);
		gfx_text(&f_tiny, 14, 166, "ON THE COMPUTER", C_DIM, C_CARD);
		gfx_text(&f_tiny, 14, 184, "pppd <port> 115200 noauth local", C_TEXT, C_CARD);
		gfx_text(&f_tiny, 14, 200, "Browser: http://10.73.0.1", C_TEXT, C_CARD);
		gfx_text(&f_tiny, 14, 216, "Hamlib: NET rigctl 10.73.0.1:4532", C_TEXT, C_CARD);
		gfx_text(&f_tiny, 14, 232, "Full guide: the WaveX install page", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 268, "OK: Cable port to Network", C_DIM, C_BG);
	}
	int on = port_mode() == PORT_NET, up = on && net_up();
	gfx_round(CARD_X, 52, CARD_W, 98, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 58, "LINK", C_DIM, C_CARD);
	gfx_text(&f_med, 14, 74, !on ? "Cable: not Network" : up ? "Connected" : "Waiting for PC", !on ? C_DIM : up ? C_GREEN : C_ORANGE, C_CARD);
	p = put_s(t, "Radio 10.73.0.1   "); put_s(p, up ? "PC .2" : "");
	gfx_text(&f_small, 14, 102, t, C_TEXT, C_CARD);
	p = put_s(t, "Requests "); put_u(p, net_hits(), 1, ' ');
	gfx_text(&f_small, 14, 124, t, C_DIM, C_CARD);
	net_seen = net_hits(); net_was = up;
}
void net_key(int k)
{
	if (k == K_OK && port_mode() != PORT_NET) { port_set_mode(PORT_NET); ui_toast("Cable port: Network"); net_draw(0); }
}

// ---- Flashlight: full light; P1 / P2 pick white, red, green, amber or blue; any other key ends it ----
static uint8_t light_col;		// 0 white, 1 red, 2 green, 3 amber, 4 blue; kept until the radio is off
#define N_LIGHT 5			// white, red, green, then the other APRS+ night colours (amber, blue)
void light_step(int d) { light_col = (uint8_t)((light_col + d + N_LIGHT) % N_LIGHT); }
void light_draw(void)
{
	static const color_t c[] = { RGB(255, 255, 255), RGB(255, 0, 0), RGB(0, 255, 0), RGB(255, 191, 0), RGB(0, 0, 255) };
	uint8_t mode = gfx_out_mode;
	gfx_out_mode = 0;		// the APRS+ themes would recolour and darken the light
	gfx_clear(c[light_col]);
	gfx_out_mode = mode;
	backlight_full();
}


void cb_key(int k)
{
	list_key(ui_screen_list(), k);
	cb_i = ui_screen_list()->selected;
	if (k == K_OK) { int was = vfo_clean(); radio_vfo(cb_hz(cb_i)); ui_open_home(); vfo_clean_note(was); return; }
	if (k == K_HASH) cb_mod_toggle();
}

void net_view_refresh(void) { if (!ui_overlay_visible() && (net_hits() != net_seen || net_up() != net_was)) net_draw(0); }
