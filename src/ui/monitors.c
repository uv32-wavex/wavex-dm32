// SPDX-License-Identifier: GPL-3.0-or-later
#include "monitors.h"
#include "analog.h"
#include "chans.h"
#include "chrome.h"
#include "clock.h"
#include "draw.h"
#include "language.h"
#include "fonts.h"
#include "format.h"
#include "mini.h"
#include "p25.h"
#include "preferences.h"
#include "radio.h"
#include "rf.h"
#include "route.h"
#include "settings.h"
#include "ui.h"

// ---- P25: a live monitor of the receiver (conventional, Phase 1) ----
#define P25_LOG 3
static struct { uint16_t tg; uint32_t src; uint8_t group, enc, h, m; } p25_log[P25_LOG];
static int p25_nlog;
void p25_track(void)		// once a second: a new call (or a new talker) goes to the top of the log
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
	p25_log[0].enc = p25_encrypted(); p25_log[0].h = clock_has_time() ? rv.hour : 99; p25_log[0].m = rv.minute;
	if (p25_nlog < P25_LOG) p25_nlog++;
}
static uint32_t p25_tg_edit; static int p25_editing;	// typing a talk group: * starts, OK sets
void p25_save_tx(void)
{
	saved.v[20] = (uint8_t)(radio_p25_nac() >> 8); saved.v[21] = (uint8_t)radio_p25_nac();
	saved.v[22] = (uint8_t)(radio_p25_tg() >> 8); saved.v[23] = (uint8_t)radio_p25_tg();
	if (saved.v[0] == 0xFF) for (int i = 0; i < NSET; i++) if (ui_setting(i)->n) *slot(i) = ui_setting(i)->v;	// (first save: the rows too)
	settings_dirty();
}
void p25_draw(int full)
{
	char t[96], *p;	// 1.1.2: room for the diagnostic line (40 overflowed while sending and crashed the radio)
	static const char hx[] = "0123456789ABCDEF";
	int on = rv.mode == 2;
	if (full) {
		app_title("P25");
		gfx_text_c(&f_tiny, SAFE_W / 2, 278, on ? ui_tr(TXT_P25_HINT_ON) : ui_tr(TXT_P25_HINT_OFF), C_DIM, C_BG);	// 1.7: the keys written out
		if (on) gfx_text_c(&f_tiny, SAFE_W / 2, 293, ui_tr(TXT_P25_HINT_TRUNK), C_DIM, C_BG);
	}
	// issue #74: each part is drawn in one go (gfx_text_panel), the cards only on a full drawing: this runs each second
	gfx_item_t it[6]; char bf[6][96]; int ni;
#define P_ADD(f_, x_, y_, s_, c_) do { strncpy(bf[ni], s_, 95); bf[ni][95] = 0; it[ni] = (gfx_item_t){ f_, (int16_t)(x_), (int16_t)(y_), c_, bf[ni] }; ni++; } while (0)
#define P_ADDC(f_, y_, s_, c_) P_ADD(f_, SAFE_W / 2 - gfx_text_w(f_, s_) / 2, y_, s_, c_)
	// what PTT sends
	ni = 0;
	p = put_s(t, radio_p25_tx() ? ui_tr(TXT_P25_SENDING) : "TX  NAC ");
	for (int i = 8; i >= 0; i -= 4) *p++ = hx[(radio_p25_nac_now() >> i) & 15];	// 1.7: the channel's own where it has them
	p = put_s(p, "  TG ");
	if (p25_editing) { p = put_u(p, p25_tg_edit, 1, ' '); *p++ = '_'; *p = 0; }
	else p = put_u(p, radio_p25_tg_now(), 1, ' ');
	p = put_s(p, "  ID ");
	if (radio_p25_id_now()) put_u(p, radio_p25_id_now(), 1, ' '); else put_s(p, ui_tr(TXT_P25_NOT_SET));
	P_ADDC(&f_tiny, 262, t, radio_p25_tx() ? C_RED : p25_editing ? C_ORANGE : C_TEXT);
	gfx_text_panel(0, 260, SAFE_W, 16, C_BG, it, ni);
	if (full) gfx_round(CARD_X, 46, CARD_W, 92, 14, C_CARD, C_BG);
	ni = 0;
	p = put_freq(t, rv.hz, 4); put_s(p, " MHz");
	P_ADD(&f_med, 14, 52, t, C_TEXT);
	uint32_t thz; uint16_t ttg;
	int tvoice = radio_trunk_voice(&thz, &ttg);
	if (!on) { p = put_s(t, ui_tr(TXT_P25_MODE_OFF)); put_s(p, mode_name(rv.mode)); }
	else if (radio_trunking()) {
		if (tvoice) { p = put_s(t, rv.rx ? ui_tr(TXT_P25_TRUNK_CALL) : ui_tr(TXT_P25_TRUNK)); p = put_freq(p, thz, 4); }
		else if (radio_trunk_cc_lost()) put_s(t, ui_tr(TXT_P25_CONTROL_LOST));
		else if (p25t.seen) { p = put_s(t, ui_tr(TXT_P25_CONTROL_SYS)); for (int i = 8; i >= 0; i -= 4) *p++ = hx[(p25t.sysid >> i) & 15];
			p = put_s(p, ui_tr(TXT_P25_SITE)); put_u(p, p25t.site, 1, ' '); }
		else put_s(t, ui_tr(TXT_P25_CONTROL_FIND));
	}
	else if (rv.rx) put_s(t, ui_tr(TXT_P25_IN_CALL));
	else put_s(t, ui_tr(TXT_P25_LISTENING));
	P_ADD(&f_small, 14, 76, t, !on ? C_DIM : rv.rx ? C_GREEN : radio_trunking() ? C_PURPLE : C_TEXT);
	if (on) {
		// 1.7: the talk group and its name on their own line, the NAC heard after the caller below ("NAC 293   TG 100
		// Dispa.." was cut); with no link control yet, the NAC alone as before
		char nac[12]; p = put_s(nac, "NAC "); for (int i = 8; i >= 0; i -= 4) *p++ = hx[(p25.nac >> i) & 15]; *p = 0;
		if (p25.lc_ok) { if (p25.group) { p = put_s(t, "TG "); put_tg(p, TGN_P25, p25.tg); } else { p = put_s(t, ui_tr(TXT_UI_TO_PREFIX)); put_u(p, p25.dst, 1, ' '); } }
		else put_s(t, nac);
		fit_item(&it[ni], bf[ni], &f_small, 14, 96, t, C_CYAN, 200); ni++;
		if (p25.es_ok && p25.alg != 0x80) { p = put_s(t, ui_tr(TXT_P25_ENCRYPT_ALG)); *p++ = hx[p25.alg >> 4]; *p++ = hx[p25.alg & 15]; p = put_s(p, ")"); }
		else if (p25.prot) p = put_s(t, ui_tr(TXT_UI_ENCRYPTED));	// (1.7, GitHub #178)
		else if (p25.lc_ok && p25.src) { p = put_s(t, ui_tr(TXT_UI_FROM_PREFIX)); p = put_u(p, p25.src, 1, ' '); }
		else p = put_s(t, p25.ldus ? ui_tr(TXT_P25_CLEAR_VOICE) : ui_tr(TXT_P25_NO_RX));
		if (p25.lc_ok && 14 + gfx_text_w(&f_small, t) + gfx_text_w(&f_small, "   ") + gfx_text_w(&f_small, nac) <= 200) { p = put_s(p, "   "); put_s(p, nac); }
		P_ADD(&f_small, 14, 116, t, p25_encrypted() ? C_ORANGE : C_TEXT);
	}
	gfx_text_panel(12, 50, 198, 85, C_CARD, it, ni);
	// the log
	if (full) gfx_round(CARD_X, 144, CARD_W, 86, 14, C_CARD, C_BG);
	ni = 0;
	P_ADD(&f_tiny, 14, 148, ui_tr(TXT_P25_RECENT), C_DIM);
	if (!p25_nlog) P_ADD(&f_small, 14, 168, ui_tr(TXT_P25_NO_CALLS), C_DIM);
	for (int i = 0; i < p25_nlog && ni < 6; i++) {
		p = t;
		if (p25_log[i].h < 24) { p = put_hm(p, p25_log[i].h, p25_log[i].m); *p++ = ' '; }	// 1.7: as the clock
		const char *lnm = p25_log[i].group ? chans_tg_name(TGN_P25, p25_log[i].tg) : 0;
		if (lnm) p = put_s(p, lnm);			// 1.3: its name in place of the number and the caller
		else if (p25_log[i].group) { p = put_s(p, "TG "); p = put_u(p, p25_log[i].tg, 1, ' '); } else p = put_s(p, ui_tr(TXT_CH_PRIVATE));
		if (!lnm && p25_log[i].src) { p = put_s(p, "  "); p = put_u(p, p25_log[i].src, 1, ' '); }
		if (p25_log[i].enc) p = put_s(p, ui_tr(TXT_P25_ENC_SHORT));
		*p = 0;
		P_ADD(&f_small, 14, 166 + i * 20, t, i ? C_DIM : C_TEXT);
	}
	gfx_text_panel(12, 146, 197, 79, C_CARD, it, ni);
	// the receiver's numbers
	ni = 0;
	if (on) {
		if (radio_trunking()) {
			if (p25t.oob && (p25t.grants <= p25t.oob + p25t.phase2 + p25t.enc)) { p = put_s(t, ui_tr(TXT_P25_CALLS_ON)); p = put_freq(p, p25t.oob_hz, 3); put_s(p, ui_tr(TXT_P25_OUT_RANGE)); }
			else if (p25t.phase2 && (p25t.grants <= p25t.oob + p25t.phase2 + p25t.enc)) { p = put_s(t, ui_tr(TXT_P25_PHASE2)); put_u(p, p25t.phase2_tg, 1, ' '); }
			else {
				p = put_s(t, ui_tr(TXT_P25_BLOCKS)); p = put_u(p, p25t.tsbks, 1, ' '); p = put_s(p, ui_tr(TXT_P25_CALLS)); p = put_u(p, p25t.grants, 1, ' ');
				if (p25t.enc) { p = put_s(p, ui_tr(TXT_P25_ENC)); p = put_u(p, p25t.enc, 1, ' '); }
				if (radio_trunk_lockouts()) { p = put_s(p, ui_tr(TXT_P25_SKIP)); p = put_u(p, (uint32_t)radio_trunk_lockouts(), 1, ' '); }
				if (radio_trunk_system()) { p = put_s(p, ui_tr(TXT_P25_SYS)); p = put_u(p, (uint32_t)radio_trunk_system(), 1, ' '); }
				p = put_s(p, radio_trunk_filter_tg() ? ui_tr(TXT_P25_TG_ONLY) : "");
			}
		} else {
		p = put_s(t, ui_tr(TXT_P25_FRAMES)); p = put_u(p, p25.ldus, 1, ' '); p = put_s(p, ui_tr(TXT_P25_ERRORS)); p = put_u(p, p25.bad, 1, ' ');
		p = put_s(p, "  LC "); p = put_u(p, p25.lc_ok, 1, ' '); p = put_s(p, "  DSP "); p = put_u(p, dsp_load, 1, ' '); put_s(p, "%");
		}
		P_ADDC(&f_tiny, 240, t, radio_trunking() && p25t.phase2 ? C_ORANGE : C_DIM);
	}
	gfx_text_panel(0, 236, SAFE_W, 20, C_BG, it, ni);
#undef P_ADD
#undef P_ADDC
}
// ---- signals: what the FM decoders heard (Settings > Decoders) ----
void signals_draw(int full)
{
	char t[80], *p;
	if (full) {
		app_title(ui_tr(TXT_SIGNALS_TITLE));
		gfx_text_c(&f_tiny, SAFE_W / 2, 280, ui_setting(SET_DECODE)->v ? ui_tr(TXT_SIGNALS_CLEAR) : ui_tr(TXT_SIGNALS_ENABLE), C_DIM, C_BG);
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
		p = put_s(p, an_heard.mdc_op == 0x01 ? (an_heard.mdc_arg & 0x80 ? ui_tr(TXT_SIGNALS_PTT_START) : ui_tr(TXT_SIGNALS_PTT_END)) : ui_tr(TXT_SIGNALS_OTHER));
		*p = 0;
	} else put_s(t, "-");
	gfx_text(&f_med, 14, 142, t, C_CYAN, C_CARD);
	gfx_round(CARD_X, 192, CARD_W, 80, 14, C_CARD, C_BG);
	p = put_s(t, ui_tr(TXT_SIGNALS_MORSE));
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

static void p25_set(int on)		// Settings > Mode to P25 (or back to FM): the VFO on this frequency
{
	ui_setting(SET_MODE)->v = (uint8_t)(on ? 3 : 0);
	ui_preferences_apply(SET_MODE, 0);
	if (!radio_is_vfo() && rf.hz) { vfo_clean(); radio_vfo(rf.hz); }
}


int p25_back(void)
{
	if (!p25_editing) return 0;
	p25_editing = 0;
	p25_draw(0);
	return 1;
}

void p25_key(int k)
{
	if (p25_editing) {			// typing the talk group
		if (k >= K_0 && k <= K_9 && p25_tg_edit < 6554) p25_tg_edit = p25_tg_edit * 10 + (uint32_t)(k - K_0);
		else if (k == K_OK || k == K_STAR) {
			if (p25_tg_edit >= 1 && p25_tg_edit <= 65535) {
				if (radio_ch_tg()) radio_chan_tg(p25_tg_edit);	// 1.7: a channel with its own talk group: on it, until you change channel
				else { radio_set_p25(radio_p25_nac(), (uint16_t)p25_tg_edit); p25_save_tx(); }
			}
			p25_editing = 0;
		}
		p25_draw(0);
		return;
	}
	if (k == K_STAR) { p25_editing = 1; p25_tg_edit = 0; p25_draw(0); return; }
	if (k == K_HASH) {			// NAC: the one heard on this frequency, the default 293, the next ones
		if (radio_p25_nac_own()) { ui_toast(ui_tr(TXT_P25_CHANNEL_NAC)); return; }	// 1.7
		uint16_t n = radio_p25_nac();
		uint16_t heard = p25.nac && p25.nac != 0xF7E ? p25.nac : 0x293;
		n = n != heard ? heard : n == 0x293 ? 0x001 : 0x293;
		radio_set_p25(n, radio_p25_tg()); p25_save_tx();
		ui_toast(n == heard && heard != 0x293 ? ui_tr(TXT_P25_NAC_RX) : ui_tr(TXT_P25_NAC_SET));
		p25_draw(1);
		return;
	}
	if (k == K_0 && rv.mode == 2) {	// trunking: this frequency is the control channel
		int now = !radio_trunking();
		radio_trunk(now);
		ui_toast(now ? ui_tr(TXT_P25_TRUNK_ON) : ui_tr(TXT_P25_TRUNK_OFF));
		p25_draw(1);
		return;
	}
	if (k == K_1 && rv.mode == 2) {	// every talk group / only the TX one / every one with the TX one first
		static int f;
		f = (f + 1) % 3;
		radio_trunk_filter(f == 1 ? radio_p25_tg() : 0);
		radio_trunk_priority(f == 2 ? radio_p25_tg() : 0);
		ui_toast(f == 1 ? ui_tr(TXT_P25_FILTER_OWN) : f == 2 ? ui_tr(TXT_P25_FILTER_PRIORITY) : ui_tr(TXT_P25_FILTER_ALL));
		p25_draw(0);
		return;
	}
	if (k == K_4 && rv.mode == 2) {	// skip the talk group playing now
		ui_toast(radio_trunk_lockout() ? ui_tr(TXT_P25_TG_SKIPPED) : ui_tr(TXT_P25_NOTHING_SKIP));
		p25_draw(0);
		return;
	}
	if (k == K_5 && rv.mode == 2) {	// hold: only the talk group playing now / back to all
		uint32_t thz; uint16_t ttg;
		if (radio_trunk_filter_tg()) { radio_trunk_filter(0); ui_toast(ui_tr(TXT_P25_FILTER_ALL)); }
		else if (radio_trunk_voice(&thz, &ttg) && ttg) { radio_trunk_filter(ttg); ui_toast(ui_tr(TXT_P25_HOLD_TG)); }
		else ui_toast(ui_tr(TXT_P25_NOTHING_HOLD));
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
		char t[80], *p = put_s(t, ui_tr(TXT_P25_SYSTEMS)); put_u(p, (uint32_t)n, 1, ' ');
		ui_toast(n ? t : ui_tr(TXT_P25_SYSTEM_CLEARED));
		p25_draw(0);
		return;
	}
	if (k == K_OK) { p25_set(rv.mode != 2); p25_draw(1); return; }
	if ((k == K_UP || k == K_DOWN) && rv.mode == 2) { radio_step(k == K_UP ? 1 : -1); p25_draw(0); return; }
}

void signals_key(int k)
{
	if (k == K_STAR) { an_clear(); signals_draw(1); }
}

void signals_refresh(void)
{
	{ static uint32_t sig_seen; if (ui_is_app(A_SIGNALS) && an_heard.seq != sig_seen) { sig_seen = an_heard.seq; signals_draw(0); } }
}
