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
#include "net.h"
#include "port.h"
#include "version.h"

// ---- Reference: pages of radio facts to look up in the field. Up/Down scroll, P1/P2 page ----
static const ui_text_id_t ref_title[] = { TXT_REF_TITLE_PHONETIC, TXT_REF_TITLE_Q_CODES, TXT_REF_TITLE_2M_US, TXT_REF_TITLE_70CM_US, TXT_REF_TITLE_GMRS, TXT_REF_TITLE_RST, TXT_REF_TITLE_WEATHER, TXT_REF_TITLE_TONES };
static const ui_text_id_t ref_text[] = { TXT_REF_TEXT_PHONETIC, TXT_REF_TEXT_Q_CODES, TXT_REF_TEXT_2M_US, TXT_REF_TEXT_70CM_US, TXT_REF_TEXT_GMRS, TXT_REF_TEXT_RST, TXT_REF_TEXT_WEATHER, TXT_REF_TEXT_TONES };
#define NREF ((int)(sizeof ref_title / sizeof ref_title[0]))
static int ref_page, ref_top;
void ref_draw(void)
{
	app_title(ui_tr(ref_title[ref_page]));
	gfx_round(CARD_X, 50, CARD_W, 220, 14, C_CARD, C_BG);
	const char *s = ui_tr(ref_text[ref_page]);
	int lines = 1; for (const char *q = s; *q; q++) lines += *q == '\n';
	if (ref_top + 10 > lines) ref_top = lines > 10 ? lines - 10 : 0;
	int line = 0, y = 58;
	while (*s) {
		char l[80]; int n = 0;
		while (*s && *s != '\n') {
			int bytes = ui_utf8_char_bytes(s);
			if (n + bytes >= (int)sizeof l) break;
			memcpy(l + n, s, bytes); n += bytes; s += bytes;
		}
		l[n] = 0; if (*s == '\n') s++;
		if (line++ < ref_top) continue;
		if (y > 250) break;
		char *gap = 0; for (int i = 1; l[i] && l[i + 1] && l[i + 2]; i++) if (l[i] == ' ' && l[i + 1] == ' ' && l[i + 2] == ' ') { gap = &l[i]; break; }		// two columns: the second one lined up at the middle
		if (gap && gap != l) { char *r = gap; while (*r == ' ') r++; *gap = 0; gfx_text(&f_small, 14, y, l, C_TEXT, C_CARD); gfx_text(&f_small, 112, y, r, C_TEXT, C_CARD); }
		else { const font_t *f = gfx_text_w(&f_small, l) > CARD_W - 8 && ui_language_get() != UI_LANG_EN ? &f_tiny : &f_small; gfx_text(f, 14, y, l, C_TEXT, C_CARD); }
		y += 20;
	}
	char t[80], *p = put_u(t, (uint32_t)ref_page + 1, 1, ' '); *p++ = '/'; p = put_u(p, NREF, 1, ' '); put_s(p, ui_tr(TXT_REF_HINT));	// 1.7: what Up / Down do
	gfx_text_c(&f_tiny, SAFE_W / 2, 284, t, C_DIM, C_BG);
}
void ref_key(int k)
{
	if (k == K_P2 || k == K_P1) { ref_page = (ref_page + (k == K_P2 ? 1 : NREF - 1)) % NREF; ref_top = 0; }
	else if (k == K_DOWN) { int n = 1; for (const char *s = ui_tr(ref_text[ref_page]); *s; s++) n += *s == '\n'; if (ref_top + 10 < n) ref_top++; }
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
	char *p = put_s(a, ui_tr(TXT_CB_CH_PREFIX)); p = put_u(p, (uint32_t)i + 1, 1, ' ');
	if (ui_setting(SET_CBREG)->v != 4) { if (i == 8) put_s(p, ui_tr(TXT_CB_EMERGENCY)); else if (i == 18) put_s(p, ui_tr(TXT_CB_HIGHWAY)); }
	uint32_t hz = cb_hz(i);
	p = put_u(b, hz / 1000000u, 1, ' '); *p++ = '.'; p = put_u(p, hz / 1000u % 1000u, 3, '0');
	if (hz % 1000u) put_u(p, hz % 1000u / 10u, 2, '0');
}
static int cb_i = 18;
void cb_open(void) { list_set(ui_screen_list(), 40, cb_i, cb_row); }
void cb_draw(void) { list_draw(ui_screen_list(), cb_is_fm() ? ui_tr(TXT_CB_FM_TITLE) : ui_tr(TXT_CB_AM_TITLE), cb_is_fm() ? ui_tr(TXT_CB_FM_HINT) : ui_tr(TXT_CB_AM_HINT)); }
static void cb_mod_toggle(void)		// EA7JRS: # in the list: AM <-> FM, kept (x[45] bits 3-4) until the CB band changes
{
	xbits_set(45, 3, 2, cb_is_fm() ? 1u : 2u); settings_dirty(); cb_apply();
	radio_retune();			// on a CB channel now: heard the new way at once
	cb_draw(); ui_toast(cb_is_fm() ? ui_tr(TXT_CB_FM_TOAST) : ui_tr(TXT_CB_AM_TOAST));
}

// ---- Clone to radio: this radio's settings and channels to another WaveX DM-32 over a radio-to-radio cable ----
void clone_draw(void)
{
	app_title(ui_tr(TXT_TOOLS_CLONE));
	empty_card_at(52, IC_DUAL, C_TEAL, ui_tr(TXT_CLONE_COPY), ui_tr(TXT_CLONE_SETTINGS), ui_tr(TXT_CLONE_CABLE));
	char ver[64]; char *p = put_s(ver, ui_tr(TXT_CLONE_OTHER_PREFIX)); put_s(p, WAVEX_VERSION);
	gfx_text_c(&f_tiny, SAFE_W / 2, 220, ver, C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 236, ui_tr(TXT_CLONE_OTHER_ON), C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 252, ui_tr(TXT_CLONE_KEEPS), C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 276, ui_tr(TXT_CLONE_HINT), C_DIM, C_BG);
}
void clone_key(int k)
{
	if (k != K_OK) return;
	ui_toast(ui_tr(TXT_CLONE_SENDING));
	const char *why = port_clone();
	ui_toast(why[0] ? ui_tr_radio_notice(why) : ui_tr(TXT_CLONE_DONE));
}


// ---- DTMF dialer: type a sequence, # sends it on the air (FM), 100 ms a digit ----
static char df_txt[24]; static int df_n;
void dtmf_draw(int full)
{
	if (full) { app_title(ui_tr(TXT_DTMF_TITLE)); gfx_text_c(&f_tiny, SAFE_W / 2, 262, ui_tr(TXT_DTMF_DIGIT_HINT), C_DIM, C_BG); gfx_text_c(&f_tiny, SAFE_W / 2, 278, ui_tr(TXT_DTMF_SEND_HINT), C_DIM, C_BG); }
	gfx_round(CARD_X, 60, CARD_W, 70, 14, C_CARD, C_BG);
	if (df_n) text_fit(&f_big, 14, 82, df_txt, C_TEXT, C_CARD, SAFE_W - 10);
	else gfx_text_c(&f_med, SAFE_W / 2, 84, ui_tr(TXT_DTMF_ENTER), C_SEP, C_CARD);
	gfx_round(CARD_X, 140, CARD_W, 110, 14, C_CARD, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 150, ui_tr(TXT_DTMF_USE_1), C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 166, ui_tr(TXT_DTMF_USE_2), C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 194, ui_tr(TXT_DTMF_USE_3), C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 210, ui_tr(TXT_DTMF_USE_4), C_DIM, C_CARD);
}
int dtmf_back(void) { if (!df_n) return 0; df_txt[--df_n] = 0; dtmf_draw(0); return 1; }
void dtmf_key(int k)
{
	char c = 0;
	if (k >= K_0 && k <= K_9) c = (char)('0' + k - K_0);
	else if (k == K_STAR) c = '*'; else if (k == K_HASH) c = '#'; else if (k == K_P1) c = 'A'; else if (k == K_P2) c = 'B';
	if (c) { if (df_n < 22) { df_txt[df_n++] = c; df_txt[df_n] = 0; } dtmf_draw(0); return; }
	if (k != K_OK || !df_n) return;
	if (rv.mode) { ui_toast(ui_tr(TXT_DTMF_NEEDS_FM)); return; }
	if (!radio_ptt(1)) { ui_toast(ui_tr_radio_notice(radio_tx_why())); return; }
	delay_ms(dtmflead_ms[ui_setting(SET_DTMFLEAD)->v % 6]);	// EA7JRS (#66): Settings > FM > DTMF lead-in, for repeaters and EchoLink
	for (int i = 0; i < df_n; i++) { radio_dtmf(df_txt[i]); delay_ms(100); radio_tick_dtmf_off(); delay_ms(60); }
	delay_ms(150); radio_ptt(0);
	ui_toast(ui_tr(TXT_MSG_SENT));
	dtmf_draw(1);
}


// ---- Network: the radio as a tiny IP host on the cable (net.h) ----
static uint32_t net_seen = 0xFFFFFFFF; static int net_was = -1;
void net_draw(int full)
{
	char t[80], *p;
	if (full) {
		app_title(ui_tr(TXT_TOOLS_NETWORK));
		gfx_round(CARD_X, 160, CARD_W, 98, 14, C_CARD, C_BG);
		gfx_text(&f_tiny, 14, 166, ui_tr(TXT_NET_PC_TITLE), C_DIM, C_CARD);
		gfx_text(&f_tiny, 14, 184, "pppd <port> 115200 noauth local", C_TEXT, C_CARD);
		gfx_text(&f_tiny, 14, 200, ui_tr(TXT_NET_BROWSER), C_TEXT, C_CARD);
		gfx_text(&f_tiny, 14, 216, "Hamlib: NET rigctl 10.73.0.1:4532", C_TEXT, C_CARD);
		gfx_text(&f_tiny, 14, 232, ui_tr(TXT_NET_GUIDE), C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 268, ui_tr(TXT_NET_HINT), C_DIM, C_BG);
	}
	int on = port_mode() == PORT_NET, up = on && net_up();
	gfx_round(CARD_X, 52, CARD_W, 98, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 58, ui_tr(TXT_NET_LINK), C_DIM, C_CARD);
	gfx_text(&f_med, 14, 74, !on ? ui_tr(TXT_NET_NOT_ON) : up ? ui_tr(TXT_NET_CONNECTED) : ui_tr(TXT_NET_WAITING), !on ? C_DIM : up ? C_GREEN : C_ORANGE, C_CARD);
	p = put_s(t, ui_tr(TXT_NET_RADIO_PREFIX)); put_s(p, up ? "PC .2" : "");
	gfx_text(&f_small, 14, 102, t, C_TEXT, C_CARD);
	p = put_s(t, ui_tr(TXT_NET_REQ)); put_u(p, net_hits(), 1, ' ');
	gfx_text(&f_small, 14, 124, t, C_DIM, C_CARD);
	net_seen = net_hits(); net_was = up;
}
void net_key(int k)
{
	if (k == K_OK && port_mode() != PORT_NET) { port_set_mode(PORT_NET); ui_toast(ui_tr(TXT_NET_ON)); net_draw(0); }
}

// ---- Flashlight: the screen all white at full light; any key ends it ----
void light_draw(void) { gfx_clear(RGB(255, 255, 255)); backlight_full(); }


void cb_key(int k)
{
	list_key(ui_screen_list(), k);
	cb_i = ui_screen_list()->selected;
	if (k == K_OK) { int was = vfo_clean(); radio_vfo(cb_hz(cb_i)); ui_open_home(); vfo_clean_note(was); return; }
	if (k == K_HASH) cb_mod_toggle();
}

void net_view_refresh(void) { if (!ui_overlay_visible() && (net_hits() != net_seen || net_up() != net_was)) net_draw(0); }
