// SPDX-License-Identifier: GPL-3.0-or-later
#include "call_view.h"
#include "board.h"
#include "boot.h"
#include "chrome.h"
#include "contacts.h"
#include "dmr.h"
#include "draw.h"
#include "fm.h"
#include "fonts.h"
#include "format.h"
#include "gfx.h"
#include "icons.h"
#include "iddb.h"
#include "mini.h"
#include "overlay.h"
#include "preferences.h"
#include "radio.h"
#include "rf.h"
#include "route.h"
#include "settings.h"
#include "ui.h"
#include "language.h"
#include "voice.h"

// WaveX DM-32: the Call app. A phone-style private DMR call to another WaveX radio by its DMR ID:
// a keypad to type the number, Recents, a ringing screen on both sides and an in-call screen with a timer.
// The ring, answer, decline and end go as short private DMR texts ("#WXC R/A/D/E"); 1.7 (GitHub #161): only the first
// ring goes as a text, the others as the standard call alert (another make showed each text as a message of strange
// characters, ten or twenty a call; a call alert rings there too, and a WaveX radio takes it as the ring going on); the
// voice of the other make answering ends the ringing as an answer would. The voice is a private call to
// that ID only, encrypted when a privacy key is on and the frequency is not a ham band (never there: FCC 97.113).
enum { CL_DIAL, CL_OUT, CL_IN, CL_TALK, CL_END };
static int cl_state, cl_tab, cl_hl = -1, cl_mute, cl_pend, cl_rings, cl_ring_ms;
static int cl_hf;			// 1.5: this transmission was started by P2 (hands-free): it ends by itself after a while
static uint32_t cl_peer, cl_ms, cl_hl_ms, cl_sig_seq, cl_num, cl_ring_at;
static ui_text_id_t cl_why = TXT_UI_EMPTY;
#define CL_NREC 8
static struct { uint32_t id, secs; uint8_t kind; } cl_rec[CL_NREC];	// kind 0 out, 1 in, 2 missed
static int cl_nrec;
static void cl_recent(uint32_t id, uint8_t kind, uint32_t secs)
{
	if (cl_nrec == CL_NREC) { memmove(&cl_rec[0], &cl_rec[1], sizeof cl_rec[0] * (CL_NREC - 1)); cl_nrec--; }
	cl_rec[cl_nrec].id = id; cl_rec[cl_nrec].kind = kind; cl_rec[cl_nrec].secs = secs; cl_nrec++;
}
static int cl_tuned, cl_old_mode, cl_old_cc, cl_old_ts;	// the radio moved to the call channel by the app (put back on leaving)
static uint32_t cl_check_id, cl_check_ms;	// a radio check waiting for its answer
static uint32_t cl_end_to; static uint32_t cl_end_ms;	// 1.8 test6: the end of the call goes out a second time (to whom, in how long)
static uint32_t cl_quiet;	// how long nobody has talked
static int in_call(void) { return cl_state == CL_OUT || cl_state == CL_IN || cl_state == CL_TALK; }

// The bottom bar: one button over each key under the screen (OK, P1, P2, Back, left to right), the key's name under it
static const int bar_x[4] = { 30, 82, 138, 190 };
enum { B_OK, B_P1, B_P2, B_BACK };
static void bar_round(int i, color_t c, const uint8_t *icon)	// a round button (call, end, accept, decline)
{
	circle(bar_x[i], 271, 40, c, C_BG);
	gfx_icon(bar_x[i] - 15, 256, icon, ICON_SIZE, C_WHITE, c);
}
static void bar_pill(int i, const char *label, int on)		// a labelled button; on: lit
{
	color_t c = on ? C_TEXT : C_GROUP;
	gfx_round(bar_x[i] - 25, 257, 50, 28, 14, c, C_BG);
	gfx_text_c(&f_tiny, bar_x[i], 263, label, on ? C_BG : C_TEXT, c);
}
static void bar_keys(int mask)		// the key names under the buttons used
{
	static const char *const kn[3] = { "OK", "P1", "P2" };
	gfx_fill(0, 296, SAFE_W, 14, C_BG);
	for (int i = 0; i < 4; i++) if (mask & (1 << i)) gfx_text_c(&f_tiny, bar_x[i], 297, i == B_BACK ? ui_tr(TXT_UI_BACK_KEY) : kn[i], C_SEP, C_BG);
}
static void bar_clear(void) { gfx_fill(0, 249, SAFE_W, SAFE_H - 249, C_BG); }
static char *put_mmss(char *p, uint32_t s) { p = put_u(p, s / 60, 2, '0'); *p++ = ':'; return put_u(p, s % 60, 2, '0'); }

// ---- the keypad ----
#define KP_D 36
static const int kp_x[3] = { SAFE_W / 2 - 62, SAFE_W / 2, SAFE_W / 2 + 62 };
static int kp_y(int r) { return 113 + r * 39; }		// row centres
static const char kp_ch[12] = { '1', '2', '3', '4', '5', '6', '7', '8', '9', '*', '0', '#' };
static void kp_button(int i)
{
	int cx = kp_x[i % 3], cy = kp_y(i / 3);
	color_t c = i == cl_hl ? C_DIM : C_GROUP;
	char t[2] = { kp_ch[i], 0 };
	circle(cx, cy, KP_D, c, C_BG);
	gfx_text_c(&f_med, cx, cy - 12, t, C_TEXT, c);
}
static void cl_number(void)
{
	char t[80];
	gfx_fill(0, 30, SAFE_W, 64, C_BG);
	if (cl_num) {
		put_u(t, cl_num, 1, ' ');
		if (gfx_text_w(&f_freq, t) <= SAFE_W - 8) gfx_text_c(&f_freq, SAFE_W / 2, 32, t, C_TEXT, C_BG);
		else gfx_text_c(&f_big, SAFE_W / 2, 40, t, C_TEXT, C_BG);
		char w[80]; const char *cn = dmr_country(cl_num);
		if (iddb_has(cl_num) || contacts_find(cl_num, 0) >= 0) put_caller(w, cl_num, 0); else put_s(w, cn ? cn : "DMR ID");
		gfx_text_c(&f_tiny, SAFE_W / 2, 77, w, C_DIM, C_BG);
	} else {
		gfx_text_c(&f_med, SAFE_W / 2, 44, ui_tr(TXT_CALL_ENTER_ID), C_SEP, C_BG);
		// 1.5 (GitHub #75): this calls another WaveX radio, direct on the call channel (not through a hotspot or a network)
		char *p = put_s(t, saved.dmr_id ? ui_tr(TXT_CALL_DIRECT_PREFIX) : ui_tr(TXT_CALL_SET_ID_HINT));
		if (saved.dmr_id) put_s(p, ui_setting_value(SET_CALLCH, ui_setting(SET_CALLCH)->v));
		gfx_text_c(&f_tiny, SAFE_W / 2, 77, t, saved.dmr_id ? C_DIM : C_ORANGE, C_BG);
	}
}
static void cl_dial_draw(void)
{
	gfx_fill(0, 22, SAFE_W, SAFE_H - 22, C_BG);
	status_bar();
	cl_number();
	for (int i = 0; i < 12; i++) kp_button(i);
	bar_clear();
	bar_round(B_OK, C_GREEN, icons[IC_PHONE]);
	bar_pill(B_P1, cl_num ? ui_tr(TXT_QV_GROUP) : ui_tr(TXT_CALL_RECENT_BUTTON), 0);	// 1.1: a typed number can also be a talk group
	bar_pill(B_P2, cl_num ? ui_tr(TXT_CH_PRIVATE) : ui_tr(TXT_CALL_REDIAL_BUTTON), 0);	// 1.6: a typed ID called privately on the DMR channel in use (bug 44)
	bar_pill(B_BACK, cl_num ? ui_tr(TXT_UI_DELETE_BUTTON) : ui_tr(TXT_UI_EXIT_BUTTON), 0);
	bar_keys(15);
}

// ---- Contacts (1.5 local): your private contacts (Contacts app, contacts.h), by name; OK calls one ----
static int cl_ctop;			// the first one shown
static int cl_ct_n(void) { contact_t c; int n = 0; for (int i = 0; i < contacts_count(); i++) if (contacts_get(i, &c) && c.priv) n++; return n; }
static int cl_ct_get(int j, contact_t *c) { for (int i = 0; i < contacts_count(); i++) if (contacts_get(i, c) && c->priv && !j--) return 1; return 0; }
static void cl_ct_rows(int n)		// the four rows shown and "3/7", each row painted line by line once (no blink on scrolling)
{
	char t[24], b[12];
	contact_t c;
	if (cl_hl < 0) cl_hl = 0;
	if (cl_hl >= n) cl_hl = n - 1;
	if (cl_hl < cl_ctop) cl_ctop = cl_hl;
	if (cl_hl >= cl_ctop + 4) cl_ctop = cl_hl - 3;
	int rows = n - cl_ctop < 4 ? n - cl_ctop : 4;
	for (int r = 0; r < rows; r++) {
		int i = cl_ctop + r, y = 52 + r * 44, sel = i == cl_hl, last = r + 1 >= rows;
		if (!cl_ct_get(i, &c)) break;
		if (c.name[0]) put_s(t, c.name); else put_u(t, c.id, 1, ' ');
		put_u(b, c.id, 1, ' ');
		gfx_item_t it[2] = { { &f_med, 14, (int16_t)(y + 4), SEL_TX(C_TEXT, sel), t }, { &f_tiny, 14, (int16_t)(y + 27), SEL_TX(C_DIM, sel), b } };
		color_t row[208];
		for (int line = 0; line < 44; line++) {
			menu_line(row, line, 44, !r, last, sel);
			gfx_text_row(row, 6, y + line, 208, it, 2);
			if (line == 43 && !sel && !last && i + 1 != cl_hl) for (int px = 16; px < 206; px++) row[px - 6] = C_SEP;
			gfx_row(6, y + line, row, 208);
		}
	}
	if (n > 4) { char *p = put_u(t, (uint32_t)(cl_hl + 1), 1, ' '); *p++ = '/'; put_u(p, (uint32_t)n, 1, ' '); line_c(&f_tiny, 228, 18, 232, t, C_DIM); }
}
static void cl_contacts_draw(void)
{
	int n = cl_ct_n();
	app_title(ui_tr(TXT_UI_CONTACTS_TITLE));
	if (!n) { gfx_text_c(&f_small, SAFE_W / 2, 130, ui_tr(TXT_CALL_NO_CONTACTS), C_DIM, C_BG); gfx_text_c(&f_tiny, SAFE_W / 2, 152, ui_tr(TXT_CALL_ADD_CONTACTS), C_DIM, C_BG); }
	else cl_ct_rows(n);
	bar_clear();
	if (n) bar_round(B_OK, C_GREEN, icons[IC_PHONE]);
	bar_pill(B_P1, ui_tr(TXT_CALL_KEYPAD_BUTTON), 0);
	bar_pill(B_BACK, ui_tr(TXT_UI_EXIT_BUTTON), 0);
	bar_keys(n ? 1 | 2 | 8 : 2 | 8);
}

// ---- Recents ----
static void cl_recents_draw(void)
{
	char t[80], *p;
	app_title(ui_tr(TXT_CALL_RECENTS_TITLE));
	gfx_fill(0, 50, SAFE_W, SAFE_H - 50, C_BG);
	if (!cl_nrec) { gfx_text_c(&f_small, SAFE_W / 2, 140, ui_tr(TXT_CALL_NO_CALLS), C_DIM, C_BG); }
	else {
		int n = cl_nrec < 4 ? cl_nrec : 4;
		gfx_round(CARD_X, 52, CARD_W, n * 44, 14, C_CARD, C_BG);
		for (int r = 0; r < n; r++) {
			int i = cl_nrec - 1 - r, y = 52 + r * 44;
			int sel = r == cl_hl;
			color_t bg = sel ? C_SELBG : C_CARD;
			if (sel) gfx_round(CARD_X + 2, y + 2, CARD_W - 4, 40, 12, C_SELBG, C_CARD);
			put_who(t, cl_rec[i].id);	// a contact's name, the callsign or the ID
			gfx_text(&f_med, 14, y + 4, t, SEL_TX(cl_rec[i].kind == 2 ? C_RED : C_TEXT, sel), bg);
			p = put_s(t, cl_rec[i].kind == 0 ? ui_tr(TXT_CALL_OUTGOING) : cl_rec[i].kind == 1 ? ui_tr(TXT_CALL_INCOMING) : ui_tr(TXT_CALL_MISSED));
			if (cl_rec[i].secs) { p = put_s(p, "  "); put_mmss(p, cl_rec[i].secs); }
			gfx_text(&f_tiny, 14, y + 27, t, SEL_TX(C_DIM, sel), bg);
			if (r + 1 < n && r != cl_hl && r + 1 != cl_hl) gfx_fill(14, y + 43, CARD_W - 20, 1, C_SEP);
		}
	}
	bar_clear();
	if (cl_nrec) bar_round(B_OK, C_GREEN, icons[IC_PHONE]);
	bar_pill(B_P1, ui_tr(TXT_CALL_CONTACTS_BUTTON), 0);
	bar_pill(B_BACK, ui_tr(TXT_UI_EXIT_BUTTON), 0);
	bar_keys(cl_nrec ? 1 | 2 | 8 : 2 | 8);
}

// ---- the call screens: the other radio big in the middle, the state under it, the buttons at the bottom ----
static void cl_status(void)
{
	char t[80], *p = t;
	gfx_fill(0, 148, SAFE_W, 42, C_BG);
	if (cl_state == CL_TALK) {
		p = put_mmss(t, cl_ms / 1000);
		if (rv.tx) put_s(p, ui_tr(TXT_CALL_TALKING_SUFFIX));
		else if (rv.rx) put_s(p, ui_tr(TXT_CALL_LISTENING_SUFFIX));
	} else if (cl_state == CL_OUT) put_s(t, cl_rings ? ui_tr(TXT_CALL_NO_ANSWER_YET) : ui_tr(TXT_CALL_CALLING));	// 1.5: the ring tone here is not theirs (GitHub #75)
	else if (cl_state == CL_IN) put_s(t, ui_tr(TXT_CALL_WAVEX_CALL));
	else put_s(t, ui_tr(cl_why));
	gfx_text_c(&f_small, SAFE_W / 2, 150, t, cl_state == CL_TALK && rv.tx ? C_RED : C_DIM, C_BG);
	if (cl_state == CL_END) { if (cl_why == TXT_CALL_NO_ANSWER) gfx_text_c(&f_tiny, SAFE_W / 2, 172, ui_tr(TXT_CALL_NEEDS_WAVEX), C_DIM, C_BG); return; }
	int sec = radio_call_secure();
	gfx_text_c(&f_tiny, SAFE_W / 2, 172, sec ? ui_tr(TXT_UI_ENCRYPTED) : radio_call_ready() ? ui_tr(TXT_CALL_NOT_ENCRYPTED) : ui_tr(TXT_CALL_DMR_OFF), sec ? C_GREEN : C_DIM, C_BG);
}
static void cl_bar(void)		// the call screens' buttons: accept / decline; end, mute, talk
{
	bar_clear(); gfx_fill(0, 226, SAFE_W, 28, C_BG);
	if (cl_state == CL_IN) {
		bar_round(B_OK, C_GREEN, icons[IC_PHONE]);
		bar_round(B_BACK, C_RED, icons[IC_PHONE]);
		gfx_text_c(&f_tiny, bar_x[B_OK], 297, ui_tr(TXT_CALL_ACCEPT), C_GREEN, C_BG);
		gfx_text_c(&f_tiny, bar_x[B_BACK], 297, ui_tr(TXT_CALL_DECLINE), C_RED, C_BG);
		return;
	}
	if (cl_state == CL_END) return;
	bar_round(B_OK, C_RED, icons[IC_PHONE]);
	bar_pill(B_P1, cl_mute ? ui_tr(TXT_CALL_MUTED_BUTTON) : ui_tr(TXT_CALL_MUTE_BUTTON), cl_mute);
	if (cl_state == CL_TALK) bar_pill(B_P2, rv.tx ? ui_tr(TXT_CALL_ON_AIR_BUTTON) : ui_tr(TXT_CALL_TALK_BUTTON), rv.tx);
	bar_pill(B_BACK, ui_tr(TXT_CALL_END_BUTTON), 0);
	bar_keys(cl_state == CL_TALK ? 15 : 1 | 2 | 8);
	if (cl_state == CL_TALK) gfx_text_c(&f_tiny, SAFE_W / 2, 230, rv.tx ? (cl_hf ? ui_tr(TXT_CALL_HF_LISTEN_HINT) : ui_tr(TXT_CALL_RELEASE_PTT)) : ui_tr(TXT_CALL_HOLD_PTT), C_DIM, C_BG);
}
static void cl_call_draw(void)
{
	char t[80];
	gfx_fill(0, 22, SAFE_W, SAFE_H - 22, C_BG);
	status_bar();
	{ char w[80], *q = w; if (cl_state == CL_IN) q = put_s(q, ui_tr(TXT_CALL_INCOMING_PREFIX)); put_caller(q, cl_peer, 1); if (gfx_text_w(&f_small, w) <= SAFE_W - 12) gfx_text_c(&f_small, SAFE_W / 2, 24, w, C_DIM, C_BG); else text_fit(&f_small, 6, 24, w, C_DIM, C_BG, SAFE_W - 6); }
	circle(SAFE_W / 2, 80, 64, C_GRAY, C_BG);
	gfx_icon(SAFE_W / 2 - 15, 65, icons[IC_CONTACTS], ICON_SIZE, C_WHITE, C_GRAY);
	{ char c8[8], n16[16]; contact_t cc;	// your name for them big, else the callsign, when known
	  if (contacts_find(cl_peer, &cc) >= 0 && cc.name[0]) put_s(t, cc.name);
	  else if (iddb_find(cl_peer, c8, n16)) { memcpy(t, c8, 8); } else put_u(t, cl_peer, 1, ' '); }
	gfx_text_c(&f_big, SAFE_W / 2, 116, t, C_TEXT, C_BG);
	cl_status();
	cl_bar();
}
void call_open(void);
static void call_draw(void)
{
	if (in_call() || cl_state == CL_END) cl_call_draw();
	else if (cl_tab == 2) cl_contacts_draw();
	else if (cl_tab) cl_recents_draw();
	else cl_dial_draw();
}

// ---- the call itself ----
static void cl_send(char kind)		// busy transmitting: it goes when the transmission ends
{
	if (rv.tx) { cl_pend = kind; return; }
	cl_pend = 0;
	if (!radio_call_signal(cl_peer, kind)) ui_toast(ui_tr_radio_notice(radio_tx_why()));
}
static void cl_finish(ui_text_id_t why, int kind_rec)
{
	if (kind_rec >= 0) cl_recent(cl_peer, (uint8_t)kind_rec, cl_state == CL_TALK ? cl_ms / 1000 : 0);
	radio_call_target(0);
	if (cl_mute) { cl_mute = 0; rf_mute(0); }
	cl_state = CL_END; cl_why = why; cl_ms = 0;
	if (ui_is_app(A_CALL)) cl_call_draw();
}
// Opening the app sets the radio up for calls: the call channel (Settings > DMR > Call channel), DMR, color code 1,
// timeslot 1. Leaving it puts back whatever the radio was on. Nothing is saved: a restart comes back as before
// 1.7 (GitHub #183, Belgium): the call channel inside the region's 70 cm band. Region 1's is 430-440 MHz, so 441.000
// (the default) and 446.075 / 446.500 (PMR446 there) would transmit outside it: there the app uses 433.450, Region 1's
// digital voice calling frequency (Settings > DMR & digital > Call freq)
static uint32_t cl_hz(void)
{
	uint32_t hz = callch_hz[ui_setting(SET_CALLCH)->v < 4 ? ui_setting(SET_CALLCH)->v : 0];
	return ui_region() == 1 && (hz < 430000000u || hz > 440000000u) ? 433450000u : hz;
}
static void cl_tune(void)
{
	if (cl_tuned) return;
	cl_old_mode = ui_setting(SET_MODE)->v; cl_old_cc = ui_setting(SET_CC)->v; cl_old_ts = ui_setting(SET_TS)->v;
	radio_call_channel(cl_hz(), 1, 1, 99);
	ui_setting(SET_MODE)->v = 1; ui_setting(SET_CC)->v = 1; ui_setting(SET_TS)->v = 0;	// (what Settings shows meanwhile)
	cl_tuned = 1;
}
static void cl_untune(void)
{
	if (!cl_tuned) return;
	radio_call_restore();
	ui_setting(SET_MODE)->v = (uint8_t)cl_old_mode; ui_setting(SET_CC)->v = (uint8_t)cl_old_cc; ui_setting(SET_TS)->v = (uint8_t)cl_old_ts;
	cl_tuned = 0;
}
static void cl_leave(void) { cl_pend = 0; cl_end_to = 0; cl_untune(); ui_leave_app(); }	// (nothing left to send after leaving)
static int cl_dmr_on(void)		// the radio ready for a call
{
	if (!saved.dmr_id) { ui_toast(ui_tr(TXT_RADIO_SET_DMR_ID)); return 0; }
	if (!radio_call_ready()) cl_tune();
	return 1;
}
static void call_tg11(uint32_t tg)	// 1.1: the DMR VFO on any talk group (kept as Settings > Talkgroup = Custom)
{
	if (radio_chan_dmr()) {		// (bug 29) on a DMR channel, the channel stays: the talk group is called on it
		radio_chan_tg(tg); cl_num = 0; ui_open_home();
		{ char t[80], *p = put_s(t, ui_tr(TXT_CT_TG_PREFIX)); p = put_u(p, tg, 1, ' '); put_s(p, ui_tr(TXT_CALL_TG_CHANNEL_SUFFIX)); ui_toast(t); }
		return;
	}
	memcpy(&saved.x[130], &tg, 4);
	ui_setting(SET_TG)->v = TG_CUSTOM; ui_setting(SET_MODE)->v = 1;
	saved.v[SET_TG] = TG_CUSTOM; saved.v[SET_MODE] = 1; settings_dirty();
	if (!radio_is_vfo()) { vfo_clean(); radio_toggle_vfo(); }	// (1.3: the VFO comes up clean)
	radio_set_dmr(1, ui_setting(SET_CC)->v, ui_setting(SET_TS)->v + 1, tg);
	cl_num = 0; ui_open_home();
	{ char t[80], *p = put_s(t, ui_tr(TXT_CT_TG_PREFIX)); put_u(p, tg, 1, ' '); ui_toast(t); }
}
static void cl_dial(uint32_t id)
{
	if (!id) { ui_toast(ui_tr(TXT_CALL_TYPE_ID)); return; }
	if (id == saved.dmr_id) { ui_toast(ui_tr(TXT_CALL_OWN_ID)); return; }
	if (!cl_dmr_on()) return;
	cl_end_to = 0;
	cl_peer = id; cl_state = CL_OUT; cl_ms = 0; cl_rings = 0; cl_ring_at = 0; cl_ring_ms = 0;
	radio_call_target(id);
	cl_send('R');
	cl_call_draw();
}
static void ring_sound(int out)
{
	if (out) { beep_tone(440, 380); beep_done(); return; }		// what the caller hears
	beep_tone(1046, 140); beep_tone(0, 50); beep_tone(1318, 140); beep_tone(0, 50); beep_tone(1046, 140); beep_tone(0, 50); beep_tone(1318, 140);
	beep_done();
}
int call_state(void) { return cl_state; }	// (tests: 0 none, 1 calling, 2 rings, 3 talking, 4 ended)
void call_open(void)
{
	if (cl_state == CL_END) cl_state = CL_DIAL;
	if (!in_call() && saved.dmr_id) cl_tune();
	cl_hl = -1;
	call_draw();
}
void call_key(int k)
{
	if (cl_state == CL_IN) {
		if (k == K_OK) { cl_dmr_on(); radio_call_target(cl_peer); cl_send('A'); cl_state = CL_TALK; cl_ms = 0; cl_call_draw(); }
		else if (k == K_BACK) { cl_send('D'); cl_finish(TXT_CALL_DECLINED, 2); }
		return;
	}
	if (cl_state == CL_OUT || cl_state == CL_TALK) {
		if (k == K_BACK || k == K_OK) { if (rv.tx) radio_ptt(0); cl_hf = 0; cl_send('E'); cl_end_to = cl_peer; cl_end_ms = 1500; cl_finish(TXT_CALL_ENDED, cl_state == CL_TALK ? 0 : 0); }	// (1.5: talking stops first)
		else if (k == K_P1) { cl_mute = !cl_mute; rf_mute(cl_mute); cl_bar(); }
		else if (k == K_P2 && cl_state == CL_TALK) {	// hands-free talk
			if (rv.tx) { radio_ptt(0); cl_hf = 0; }
			else if (!radio_ptt(1)) ui_toast(ui_tr_radio_notice(radio_tx_why()));
			else cl_hf = 1;			// (call_tick lights the button and says "Talking" when rv.tx changes)
		}
		return;
	}
	if (cl_state == CL_END) { cl_state = CL_DIAL; call_draw(); if (k != K_BACK) return; return; }
	// 1.7 (GitHub #183): the talk group (P1) and the private call (P2) go on what the radio was on before the app
	// opened: the app had moved it to its call channel (the VFO on 441.000), so P1 on a DMR channel landed on that VFO
	// instead of the channel (bug 29's branch never ran), and leaving left the radio there
	if (!cl_tab && k == K_P1 && cl_num) {			// 1.1: talk on the typed talk group (on a DMR channel: the channel)
		uint32_t tg = cl_num; cl_untune(); call_tg11(tg); return;
	}
	if (!cl_tab && k == K_P2 && cl_num) {			// 1.6 (GitHub bug 44): a standard DMR private call to the ID typed
		if (cl_num == saved.dmr_id) { ui_toast(ui_tr(TXT_CALL_OWN_ID)); return; }
		cl_untune();
		if (!radio_dmr_in_use()) { ui_toast(ui_tr(TXT_CALL_PRIVATE_DMR_HINT)); return; }
		uint32_t id = cl_num; radio_chan_call(id, 0); cl_recent(id, 0, 0); cl_num = 0; ui_open_home();
		{ char w[80], *q = put_s(w, ui_tr(TXT_CT_PRIVATE_TO_PREFIX)); q = put_caller(q, id, 0); put_s(q, ui_tr(TXT_CALL_PTT_TALK_SUFFIX)); ui_toast(w); }
		return;
	}
	if (!cl_tab && k == K_P2) {				// redial: the last call's number
		if (!cl_nrec) { ui_toast(ui_tr(TXT_CALL_NO_CALLS)); return; }
		cl_num = cl_rec[cl_nrec - 1].id; cl_dial(cl_num); return;
	}
	// P1: Keypad -> Recents -> Contacts -> Keypad; P2 back to the keypad
	if (k == K_P2 || k == K_P1) { cl_tab = k == K_P2 ? 0 : (cl_tab + 1) % 3; cl_ctop = 0; cl_hl = (cl_tab == 1 && cl_nrec) || cl_tab == 2 ? 0 : -1; call_draw(); return; }
	if (cl_tab == 2) {					// Contacts
		int n = cl_ct_n();
		contact_t c;
		if (k == K_BACK) { cl_leave(); return; }
		if (!n) return;
		if (k == K_DOWN) cl_hl = (cl_hl + 1) % n;
		else if (k == K_UP) cl_hl = (cl_hl + n - 1) % n;
		else if (k == K_OK && cl_ct_get(cl_hl, &c)) { cl_num = c.id; cl_tab = 0; cl_dial(cl_num); return; }
		else return;
		cl_ct_rows(n);		// (only the rows: no blink)
		return;
	}
	if (cl_tab) {						// Recents
		int n = cl_nrec < 4 ? cl_nrec : 4;
		if (k == K_BACK) { cl_leave(); return; }
		if (!n) return;
		if (k == K_DOWN) cl_hl = (cl_hl + 1) % n;
		else if (k == K_UP) cl_hl = (cl_hl + n - 1) % n;
		else if (k == K_OK && cl_hl >= 0) { cl_num = cl_rec[cl_nrec - 1 - cl_hl].id; cl_tab = 0; cl_dial(cl_num); return; }
		cl_recents_draw();
		return;
	}
	if (k >= K_0 && k <= K_9) {
		if (cl_num * 10 + (uint32_t)(k - K_0) > CT_ID_MAX) { ui_toast(ui_tr(TXT_CT_DMR_ID_LIMIT)); return; }	// (24 bits)
		cl_num = cl_num * 10 + (uint32_t)(k - K_0);
		int i = k == K_0 ? 10 : k - K_1;
		int old = cl_hl; cl_hl = i; cl_hl_ms = 0; if (old >= 0) kp_button(old); kp_button(i);
		cl_number(); bar_pill(B_BACK, ui_tr(TXT_UI_DELETE_BUTTON), 0); bar_pill(B_P1, ui_tr(TXT_QV_GROUP), 0); bar_pill(B_P2, ui_tr(TXT_CH_PRIVATE), 0);
		return;
	}
	if (k == K_STAR || k == K_HASH) {		// * radio check, # call alert, to the number typed
		if (!cl_num) { ui_toast(k == K_STAR ? ui_tr(TXT_CALL_CHECK_ID_HINT) : ui_tr(TXT_CALL_ALERT_ID_HINT)); return; }
		if (!cl_dmr_on()) return;
		if (!radio_call_signal(cl_num, k == K_STAR ? 'P' : 'L')) { ui_toast(ui_tr_radio_notice(radio_tx_why())); return; }
		if (k == K_STAR) { cl_check_id = cl_num; cl_check_ms = 0; ui_toast(ui_tr(TXT_CALL_CHECK_SENT)); } else ui_toast(ui_tr(TXT_CALL_ALERT_SENT));
		return;
	}
	if (k == K_BACK) { if (cl_num) { cl_num /= 10; cl_number(); bar_pill(B_BACK, cl_num ? ui_tr(TXT_UI_DELETE_BUTTON) : ui_tr(TXT_UI_EXIT_BUTTON), 0); bar_pill(B_P1, cl_num ? ui_tr(TXT_QV_GROUP) : ui_tr(TXT_CALL_RECENT_BUTTON), 0); bar_pill(B_P2, cl_num ? ui_tr(TXT_CH_PRIVATE) : ui_tr(TXT_CALL_REDIAL_BUTTON), 0); } else cl_leave(); return; }
	if (k == K_OK) { cl_dial(cl_num); return; }
}
// every tick (wherever the radio is): the other radio's signals, the rings, the timer
void call_tick(uint32_t ms)
{
	int here = ui_is_app(A_CALL);
	if (cl_hl_ms < 1000) { cl_hl_ms += ms; if (cl_hl_ms >= 150 && cl_hl >= 0 && here && !cl_tab && cl_state == CL_DIAL) { int o = cl_hl; cl_hl = -1; kp_button(o); } }
	if (cl_pend && !rv.tx) cl_send((char)cl_pend);
	// 1.8 test6: the end of the call once more, 1.5 s after the first is out: lost, the other radio stayed in the call
	else if (cl_end_to && !rv.tx && !rv.rx) { if (in_call() || !radio_call_ready()) cl_end_to = 0; else if (cl_end_ms > ms) cl_end_ms -= ms; else { radio_call_signal(cl_end_to, 'E'); cl_end_to = 0; } }
	radio_call_hold(in_call() || cl_end_to != 0);
	// 1.5: hands-free talk (P2) ends by itself after 3 minutes when Settings has no TX limit (the PTT latch needs one
	// too); with a limit, the radio's own timeout ends it
	if (!rv.tx) cl_hf = 0;
	else if (cl_hf && !tot_s[ui_setting(SET_TOT)->v] && radio_tx_seconds() >= 180) { radio_ptt(0); cl_hf = 0; ui_toast(ui_tr(TXT_CALL_HF_ENDED)); }
	{	// 1.5 (GitHub #75): the standard ones (dmr.c csbk_rx): a call alert and our check's answer as WaveX's own below
		static uint32_t ev_seq;
		if (dmr_ev.seq != ev_seq) {
			ev_seq = dmr_ev.seq;
			uint32_t from = dmr_ev.from; char w[80], *q;
			int on = ui_setting(SET_DREPLY)->v == 0;
			switch (dmr_ev.kind) {
			case 'L': case 'Q': dmr_sig.src = from; dmr_sig.dst = radio_dmr_id_now(); dmr_sig.kind = dmr_ev.kind; dmr_sig.seq++; break;
			case 'K': q = put_caller(w, from, 0); put_s(q, ui_tr(TXT_CALL_ALERT_ACK_SUFFIX)); ui_toast(w); break;
			case 'C': case 'P':			// answered by itself (DMR replies on), else what would answer it
				if (!on) { q = put_caller(w, from, 0); put_s(q, dmr_ev.kind == 'C' ? ui_tr(TXT_CALL_PRIVATE_REPLY_SUFFIX) : ui_tr(TXT_CALL_CHECK_REPLY_SUFFIX)); ui_toast(w); }
				break;
			}
		}
	}
	if (dmr_sig.seq != cl_sig_seq) {
		cl_sig_seq = dmr_sig.seq;
		if (dmr_sig.dst && dmr_sig.dst == radio_dmr_id_now()) {
			uint32_t from = dmr_sig.src;
			switch (dmr_sig.kind) {
			case 'R':
				if (cl_state == CL_IN && from == cl_peer) cl_ring_at = 0;		// still ringing: keep ringing
				else if (cl_state == CL_OUT && from == cl_peer) { cl_send('A'); cl_state = CL_TALK; cl_ms = 0; if (here) cl_call_draw(); }	// 1.8: both called each other: that is an answer
				else if (in_call() && from != cl_peer) { uint32_t p = cl_peer; cl_peer = from; radio_call_signal(from, 'D'); cl_peer = p; }	// busy
				else if (ui_screen_current() != S_PIN) {
					// (1.8 test6: or still "in a call" with this same station: they hung up, that signal was lost, and
					// now they call again. It was ignored: no call from them got through until a restart)
					if (cl_state == CL_TALK) { if (rv.tx) radio_ptt(0); cl_hf = 0; cl_finish(TXT_CALL_ENDED, 1); }
					ui_prepare_call_interrupt();
					cl_peer = from; cl_state = CL_IN; cl_ms = 0; cl_ring_at = 0; cl_ring_ms = 1000000;
					if (fm_playing()) fm_toggle();
					backlight(1);
					ui_enter_app_view(A_CALL); cl_call_draw();
					here = 1;
				}
				break;
			case 'P': if (!rv.tx && ui_setting(SET_DREPLY)->v == 0) radio_call_signal(from, 'Q'); break;	// a radio check (WaveX 1.4's): answered by itself, quietly (1.5: if DMR replies is on)
			case 'Q':
				if (from == cl_check_id) { char w[80], *q = put_caller(w, from, 0); put_s(q, ui_tr(TXT_CALL_ANSWERED_SUFFIX)); ui_toast(w); cl_check_id = 0; }
				break;
			case 'L': {					// a call alert: a banner and the ring, like a missed call
				if (cl_state == CL_IN && from == cl_peer) { cl_ring_at = 0; break; }	// 1.7: a WaveX call's ring going on
				char w[80]; put_caller(w, from, 0);
				backlight(1);
				gfx_round(2, 2, SAFE_W - 4, 60, 16, C_GROUP, C_BG);
				gfx_round(12, 10, 26, 26, 7, C_GREEN, C_GROUP);
				gfx_icon(15, 13, icons_small[IC_PHONE], ICON_SMALL, C_WHITE, C_GREEN);
				gfx_text(&f_tiny, 46, 15, ui_tr(TXT_CALL_ALERT_BANNER), C_DIM, C_GROUP);
				text_fit(&f_small, 14, 38, w, C_TEXT, C_GROUP, SAFE_W - 14);
				ui_overlay_hold(5000);
				cl_recent(from, 2, 0);
				ring_sound(0);
				break;
			}
			case 'A': if (cl_state == CL_OUT && from == cl_peer) { cl_state = CL_TALK; cl_ms = 0; if (here) cl_call_draw(); } break;
			case 'D': if (cl_state == CL_OUT && from == cl_peer) cl_finish(TXT_CALL_DECLINED, 0); break;
			case 'E':
				if (from != cl_peer) break;
				if (cl_state == CL_IN) cl_finish(TXT_CALL_MISSED_CALL, 2);
				else if (cl_state == CL_TALK || cl_state == CL_OUT) cl_finish(TXT_CALL_ENDED, cl_state == CL_TALK ? 1 : 0);
				break;
			}
		}
	}
	if (cl_check_id && (cl_check_ms += ms) > 6000) { char w[80], *q = put_caller(w, cl_check_id, 0); put_s(q, ui_tr(TXT_CALL_NO_ANSWER_SUFFIX)); ui_toast(w); cl_check_id = 0; }
	if (!in_call() && cl_state != CL_END) return;
	cl_ms += ms; cl_ring_ms += (int)ms;
	if (cl_state == CL_END) { if (cl_ms > 1500) { cl_state = CL_DIAL; if (here) call_draw(); } return; }
	if (cl_state == CL_OUT) {
		cl_ring_at += ms;
		if (cl_ring_at >= 4000 && !rv.tx) { cl_ring_at = 0; cl_rings++; radio_call_signal(cl_peer, 'L'); if (here) cl_status(); }
		if (cl_rings && cl_ring_ms >= 3000) { cl_ring_ms = 0; ring_sound(1); }
		if (rv.rx && rv.src == cl_peer) { cl_state = CL_TALK; cl_ms = 0; if (here) cl_call_draw(); }	// they talk: answered (another make)
		else if (cl_ms > 32000) cl_finish(TXT_CALL_NO_ANSWER, 0);	// (a WaveX radio stops ringing by itself 9 s after the last ring)
	} else if (cl_state == CL_IN) {
		cl_ring_at += ms;
		if (cl_ring_ms >= 3000) { cl_ring_ms = 0; ring_sound(0); }
		if (cl_ring_at > 9000) cl_finish(TXT_CALL_MISSED_CALL, 2);		// the rings stopped coming
	}
	if (cl_state != CL_TALK || rv.rx || rv.tx) cl_quiet = 0;
	else if ((cl_quiet += ms) > 180000) { cl_finish(TXT_CALL_ENDED, 1); return; }	// 1.8 test6: 3 minutes with nobody talking
	if (cl_state == CL_TALK && here) {
		static uint32_t last_s; static int last_tx, last_rx;
		if (rv.tx != last_tx) { last_tx = rv.tx; cl_bar(); cl_status(); }		// the talk button lights, "Talking" at once
		if (cl_ms / 1000 != last_s || rv.rx != last_rx) { last_s = cl_ms / 1000; last_rx = rv.rx; cl_status(); }
	}
}

void call_dial_recent(uint32_t id) { open_app(A_CALL); cl_num = id; cl_dial(id); }
void call_log_missed(uint32_t id) { cl_recent(id, 2, 0); }
