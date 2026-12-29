// SPDX-License-Identifier: GPL-3.0-or-later
#include "sstv_view.h"
#include "board.h"
#include "boot.h"
#include "c7000.h"
#include "chrome.h"
#include "draw.h"
#include "fm.h"
#include "fonts.h"
#include "format.h"
#include "gfx.h"
#include "mini.h"
#include "morse.h"
#include "net.h"
#include "preferences.h"
#include "radio.h"
#include "rf.h"
#include "route.h"
#include "settings.h"
#include "sstv.h"
#include "sstvtx.h"
#include "ui.h"
#include "language.h"

// ---- SSTV. The picture (sstv.c) is drawn line by line as it comes, 220 x 176 below the title; it isn't kept
// in RAM (there is no room), so it stays only while this app is open. Its frequency is kept in saved.x[60..63]
// (u32 Hz, 0: the default 145.800, the ISS). Digits type another one ("4340" or "434*0" = 434.000), OK keeps it.
// 1.5: # opens the send page : a picture sent on this frequency
#define SSTV_Y 52
static char sstv_buf[12]; static int sstv_typing, sstv_fresh;
static uint8_t sx_on;			// 1.5: the send page is up
static void sx_open(void); static int sx_key(int k); static void sx_draw(int full);
static uint32_t sstv_hz(void)
{
	uint32_t v; memcpy(&v, &saved.x[60], 4);
	return v >= 16000000 && v <= rf_rx_max() ? v : 145800000u;
}
void sstv_row(const uint16_t *px, int y0, int y1)	// (sstv.c) rows of the picture, straight to the panel
{
	if (y0 >= 0 && y1 <= SSTV_H) net_sstv_row(px, y0, y1);	// the computer's page too (Network on the cable)
	if (!ui_is_app(A_SSTV) || sx_on || y0 < 0 || y1 > SSTV_H) return;
	disp_window(SAFE_X, SAFE_Y + SSTV_Y + y0, SSTV_W, y1 - y0);
	for (int y = y0; y < y1; y++) disp_push(px, SSTV_W);
}
void sstv_status(void)		// below the picture: the mode and progress, the frequency or the typing
{
	char t[80], *p;
	if (sx_on) return;			// (1.5: the send page has that place)
	gfx_fill(0, SSTV_Y + SSTV_H, SAFE_W, 277 - SSTV_Y - SSTV_H, C_BG);
	if (sstv_typing) {
		p = put_s(t, sstv_buf); put_s(p, "_ MHz");
		gfx_text_c(&f_med, SAFE_W / 2, 236, t, C_TEXT, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 262, ui_tr(TXT_SSTV_FREQ_HINT), C_DIM, C_BG);
		return;
	}
	if (sstv_busy()) { p = put_s(t, sstv_mode()); p = put_s(p, "  "); p = put_u(p, (uint32_t)sstv_pct(), 1, ' '); put_s(p, "%"); }
	else if (sstv_mode()[0]) { p = put_s(t, sstv_mode()); p = put_s(p, ui_tr(TXT_SSTV_PICTURES)); put_u(p, sstv_count(), 1, ' '); }
	else put_s(t, ui_tr(TXT_SSTV_WAIT));
	gfx_text_c(&f_small, SAFE_W / 2, 236, t, sstv_busy() ? C_GREEN : C_TEXT, C_BG);
	p = put_freq(t, rv.hz, 4); put_s(p, ui_tr(TXT_SSTV_FREQ_MHZ));
	gfx_text_c(&f_tiny, SAFE_W / 2, 262, t, C_DIM, C_BG);
}
void sstv_draw(void)
{
	if (sx_on) { sx_draw(0); return; }	// 1.5
	if (sstv_fresh) {			// on opening: the whole page (the picture area too)
		sstv_fresh = 0;
		app_title("SSTV");
		gfx_fill(0, SSTV_Y, SSTV_W, SSTV_H, RGB(0, 0, 0));
		gfx_text_c(&f_small, SAFE_W / 2, SSTV_Y + 70, ui_tr(TXT_SSTV_EMPTY), C_DIM, RGB(0, 0, 0));
		gfx_text_c(&f_tiny, SAFE_W / 2, SSTV_Y + 96, "Martin, Scottie, PD, Robot, SC2, B&W", C_DIM, RGB(0, 0, 0));
	} else {				// later (a toast gone): all but the picture
		gfx_fill(0, 0, SAFE_W, SSTV_Y, C_BG); status_bar();
		gfx_text_c(&f_big, SAFE_W / 2, 19, "SSTV", C_TEXT, C_BG);
		gfx_fill(0, 277, SAFE_W, SAFE_H - 277, C_BG);
	}
	gfx_text_c(&f_tiny, SAFE_W / 2, 282, ui_tr(TXT_SSTV_SEND_HINT), C_DIM, C_BG);	// 1.5
	sstv_status();
}
static uint8_t st_moved, st_pv; static int st_pz, st_pi; static uint32_t st_ph;	// (bug 29) where the radio was
static void sstv_restore(void)	// leaving SSTV: back to the channel or VFO it was on (it stayed on the VFO at 145.800)
{
	if (!st_moved) return;
	st_moved = 0;
	if (rf.hz != sstv_hz()) return;	// tuned elsewhere meanwhile: left there
	if (st_pv) radio_vfo(st_ph); else radio_select(st_pz, st_pi);
}
void sstv_open(void)
{
	sstv_typing = 0; sstv_fresh = 1; sx_on = 0;
	if (!st_moved) { st_moved = 1; st_pv = (uint8_t)radio_is_vfo(); st_pz = radio_zone(); st_pi = radio_index(); st_ph = rv.hz; }
	vfo_clean();
	radio_vfo(sstv_hz());
	radio_force_fm(1);			// (EA7JRS: FM whatever the VFO's mode, no dual watch or scan)
	sstv_reset();
	radio_decoders(DEC_SSTV);
}
int sstv_key(int k)		// 1: the key was taken (the typed frequency)
{
	int n = (int)strlen(sstv_buf);
	if (sx_on) return sx_key(k);		// 1.5: the send page
	if (!sstv_typing) {
		if (k == K_HASH) { sx_open(); return 1; }	// 1.5
		if (k < K_0 || k > K_9) return 0;
		sstv_typing = 1; sstv_buf[0] = 0; n = 0;
	}
	if (k >= K_0 && k <= K_9) { if (n < 10) { sstv_buf[n] = (char)('0' + k - K_0); sstv_buf[n + 1] = 0; } }
	else if (k == K_STAR) { int dot = 0; for (int i = 0; i < n; i++) dot |= sstv_buf[i] == '.'; if (!dot && n && n < 10) { sstv_buf[n] = '.'; sstv_buf[n + 1] = 0; } }
	else if (k == K_BACK) { if (n) sstv_buf[n - 1] = 0; else sstv_typing = 0; }
	else if (k == K_OK) {
		uint32_t hz = n ? ui_parse_mhz(sstv_buf) : 0;
		if (n && (hz < 16000000 || hz > rf_rx_max())) { ui_toast(ui_tr(TXT_SSTV_RANGE)); return 1; }
		sstv_typing = 0;
		memcpy(&saved.x[60], &hz, 4); settings_dirty();
		vfo_clean();
		radio_vfo(sstv_hz());
		sstv_status();
		ui_toast(n ? ui_tr(TXT_SSTV_FREQ_SAVED) : ui_tr(TXT_SSTV_FREQ_RESET));
		return 1;
	}
	else return 1;
	sstv_status();
	return 1;
}

// WaveX DM-32: the SSTV app's send page (1.5). # on the receive page opens it: the frame as it will go (the start-up
// picture whole or filling the frame, or the test card; your callsign in a bar along the bottom), the mode (Up / Down)
// and the picture (*); OK or # sends it on the app's frequency, then your callsign in Morse ("DE N0CALL", at the Morse
// app's speed). Any key stops it. It goes out only when asked, only on FM, only on a ham band (and not in the
// satellite sub-bands, 145.8-146.0 and 435-438 MHz: the app starts on the ISS's 145.800), only with a callsign set,
// within the TX limit, and only through radio_ptt (listen-only installs, receive-only channels, a busy channel...).
// The tones (sstvtx.c) start on the 84 MHz timer at their times from the first (whole ticks, the rest carried), so
// the lines keep their length whatever the work between; inside each sync pulse a line of the picture is read from
// the data flash, the keys are read, the watchdog is fed and, when the pulse leaves time for it, the progress drawn.
// The receive decoder is off on this page until Back returns to receive.

static uint8_t sx_mode, sx_pic, sx_drawn = 0xFF;	// the mode and picture chosen (until power off); the frame the preview shows
static uint8_t sx_last;		// how the last one went
#define SX_BAR_Y 233			// the progress bar while sending
static int sx_picture(void) { return sx_pic != SSTVTX_CARD && !sstvtx_have_picture() ? SSTVTX_CARD : sx_pic; }
static uint8_t sx_frame(void) { return (uint8_t)((sstvtx_lines(sx_mode) == 240) << 2 | sx_picture()); }	// (the picture, its height)
static void sx_setup(void) { sstvtx_setup(sx_mode, sx_picture(), saved.call, &f_med, &f_big); }
static uint32_t sx_id_ms(void)		// the Morse ID's time: "DE " and the callsign at the Morse app's speed (cwb_key's spacing)
{
	char t[24]; uint32_t units = 0;
	cwb_expand(t, sizeof t, "DE {CALL}");
	for (const char *s = t; *s; s++) {
		if (*s == ' ') { units += 4; continue; }
		const char *c = cwb_code(*s);
		if (!c) continue;
		for (; *c; c++) units += *c == '-' ? 4u : 2u;
		units += 2;
	}
	return 500u + units * (1200u / (uint32_t)morse_wpm());
}
static const char *sx_why(void)		// why it can't be sent here ("" it can)
{
	static const ui_text_id_t reg[4] = { TXT_CW_HAM_ONLY, TXT_CW_REGION_1, TXT_CW_REGION_2, TXT_CW_REGION_3 };
	uint32_t hz = radio_tx_hz(), lim = tot_s[ui_setting(SET_TOT)->v];
	if (!saved.call[0]) return ui_tr(TXT_RADIO_SET_CALLSIGN_FIRST);
	if (radio_digital()) return ui_tr(TXT_SSTV_FM);
	if (!radio_ham_tx()) return ui_tr(reg[radio_region() & 3]);
	if ((hz >= 145800000u && hz <= 146000000u) || (hz >= 435000000u && hz <= 438000000u)) return ui_tr(TXT_SSTV_SAT_BAND);
	if (lim && (sstvtx_ms(sx_mode) + sx_id_ms()) / 1000u + 1u > lim) return ui_tr(TXT_SSTV_TX_LIMIT);
	return "";
}
static void sx_preview(void)		// the frame as it will go, 220 wide in the picture's place
{
	int h = sstvtx_lines(sx_mode), rows = h * SSTV_W / SSTVTX_W;	// 176 (256 lines), 165 (240)
	sx_setup();
	for (int r = 0; r < rows; r++) {
		const uint16_t *px = sstvtx_row_w(r * h / rows, SSTV_W);
		disp_window(SAFE_X, SAFE_Y + SSTV_Y + r, SSTV_W, 1);
		disp_push(px, SSTV_W);
	}
	if (rows < SSTV_H) gfx_fill(0, SSTV_Y + rows, SSTV_W, SSTV_H - rows, RGB(0, 0, 0));
	sx_drawn = sx_frame();
}
static void sx_draw(int full)
{
	char t[80], *p;
	if (full || sx_drawn != sx_frame()) { app_title(ui_tr(TXT_SSTV_SEND)); sx_preview(); }
	else { gfx_fill(0, 0, SAFE_W, SSTV_Y, C_BG); status_bar(); gfx_text_c(&f_big, SAFE_W / 2, 19, ui_tr(TXT_SSTV_SEND), C_TEXT, C_BG); }
	gfx_fill(0, SSTV_Y + SSTV_H, SAFE_W, SAFE_H - SSTV_Y - SSTV_H, C_BG);
	gfx_text(&f_small, 8, 231, sstvtx_name(sx_mode), C_TEXT, C_BG);
	p = put_u(t, (sstvtx_ms(sx_mode) + 999u) / 1000u, 1, ' '); put_s(p, " s");
	gfx_text_r(&f_small, SAFE_W - 8, 231, t, C_DIM, C_BG);
	int pic = sx_picture();
	const char *pn = pic == SSTVTX_WHOLE ? ui_tr(TXT_SSTV_BOOT_WHOLE) : pic == SSTVTX_FILL ? ui_tr(TXT_SSTV_BOOT_FILL) : ui_tr(TXT_SSTV_TEST_CARD);
	int x = gfx_text(&f_small, 8, 250, pn, C_TEXT, C_BG);
	{ char c[10]; int n = 0; while (n < 9 && saved.call[n]) { c[n] = saved.call[n]; n++; } c[n] = 0;	// (your callsign, when it fits)
	  if (x + 8 + gfx_text_w(&f_small, c) <= SAFE_W - 8) gfx_text_r(&f_small, SAFE_W - 8, 250, c, C_DIM, C_BG); }
	const char *w = sx_why();
	if (w[0]) text_fit(&f_tiny, 8, 271, w, C_ORANGE, C_BG, SAFE_W - 8);
	else if (sx_last) text_fit(&f_tiny, 8, 271, ui_tr(sx_last == 1 ? TXT_MSG_SENT : TXT_SSTV_STOPPED), C_TEXT, C_BG, SAFE_W - 8);
	else { p = put_freq(t, radio_tx_hz(), 4); put_s(p, " MHz"); text_fit(&f_tiny, 8, 271, t, C_TEXT, C_BG, SAFE_W - 8); }
	gfx_text_c(&f_tiny, SAFE_W / 2, 289, ui_tr(TXT_SSTV_TX_HINT), C_DIM, C_BG);
}
static void sx_open(void)
{
	sx_on = 1; sx_last = 0;
	radio_decoders(0);			// (the receiver would draw over the preview)
	sx_draw(1);
}
static void sx_progress(int line, uint32_t el_ms, uint32_t total_ms, int *bar)	// while sending: the bar, the line, the time left
{
	char t[48], *p;
	int w = (int)(204u * (el_ms < total_ms ? el_ms : total_ms) / total_ms);
	if (w > *bar) { gfx_fill(8 + *bar, SX_BAR_Y, w - *bar, 8, C_GREEN); *bar = w; }
	uint32_t left = total_ms > el_ms ? (total_ms - el_ms + 999u) / 1000u : 0;
	if (line < 0) p = put_s(t, ui_tr(TXT_SSTV_VIS));
	else { p = put_s(t, ui_tr(TXT_SSTV_LINE)); p = put_u(p, (uint32_t)line + 1u, 1, ' '); p = put_s(p, ui_tr(TXT_SSTV_OF)); p = put_u(p, (uint32_t)sstvtx_lines(sx_mode), 1, ' '); }
	p = put_s(p, "   "); p = put_u(p, left / 60u, 1, ' '); *p++ = ':'; p = put_u(p, left % 60u, 2, '0'); put_s(p, ui_tr(TXT_SSTV_LEFT));
	int x = gfx_text(&f_small, 8, 246, t, C_TEXT, C_BG);	// (then the rest of the line cleared: no flicker)
	if (x < SAFE_W - 8) gfx_fill(x, 246, SAFE_W - 8 - x, f_small.h, C_BG);
}
static int sx_air(void)			// the picture's tones on the air (the radio transmitting): 1 sent, 0 a key stopped it
{
	sstvtx_tone_t t, nx;
	uint32_t at, rem = 0, el_us = 0, total = sstvtx_ms(sx_mode), cost = 3u * TICK_MS;
	int more, shown = -2, bar = 0;
	sstvtx_start();
	if (!sstvtx_next(&t)) return 1;
	c7_tone(t.hz);
	at = board_ticks();
	for (;;) {
		at += sstvtx_ticks(t.ns, &rem);		// this tone's end
		el_us += t.ns / 1000u;
		more = sstvtx_next(&nx);		// (after a sync pulse's tone: the next line made now, inside the pulse)
		if (t.sync || t.line < 0) {		// a sync pulse or the VIS code's long tones: the keys, the watchdog, the screen
			wd_feed();
			if (keys_scan() != K_NONE) return 0;
			int32_t room = (int32_t)(at - board_ticks());
			if (t.line != shown && room > (int32_t)(cost + TICK_MS / 2)) {	// drawn only if it fits before the next tone
				uint32_t d0 = board_ticks(), d;
				sx_progress(t.line, el_us / 1000u, total, &bar);
				d = board_ticks() - d0;
				cost = d > cost ? d : cost - (cost - d) / 8;	// what drawing takes (the longest lately)
				shown = t.line;
			}
		}
		int32_t late = (int32_t)(board_ticks() - at);	// then this tone's end: the next one starts
		if (late <= 0) { uint32_t spin = 0, w0 = board_ticks(); while ((int32_t)(board_ticks() - at) < 0) if (++spin > 64 && board_ticks() == w0) break; }	// (the simulator's clock stands still)
		if (!more) return 1;
		c7_tone_freq(nx.hz);
		t = nx;
	}
}
static void sx_send(void)
{
	char t[80], *p;
	const char *w = sx_why();
	if (w[0]) { ui_toast(w); return; }
	while (keys_scan() != K_NONE) { delay_ms(10); wd_feed(); }	// (the key that asked for it, let go first)
	if (fm_playing()) fm_toggle();			// broadcast FM pauses, as for PTT
	sx_setup();
	if (!radio_ptt(1)) { ui_toast(ui_tr_radio_notice(radio_tx_why())); return; }
	gfx_fill(0, SSTV_Y + SSTV_H, SAFE_W, SAFE_H - SSTV_Y - SSTV_H, C_BG);
	gfx_fill(8, SX_BAR_Y, 204, 8, C_GROUP);
	p = put_s(t, ui_tr(TXT_SSTV_SENDING)); p = put_s(p, sstvtx_name(sx_mode)); p = put_s(p, ui_tr(TXT_SSTV_ON)); put_freq(p, radio_tx_hz(), 4);
	text_fit(&f_tiny, 8, 271, t, C_TEXT, C_BG, SAFE_W - 8);
	gfx_text_c(&f_tiny, SAFE_W / 2, 289, ui_tr(TXT_SSTV_STOP_HINT), C_ORANGE, C_BG);
	int ok = sx_air();
	c7_tone(0);
	if (ok) {				// who sent it: the callsign in Morse
		char id[24];
		cwb_expand(id, sizeof id, "DE {CALL}");
		p = put_s(t, ui_tr(TXT_SSTV_ID)); put_s(p, id);
		gfx_fill(0, 246, SAFE_W, f_small.h, C_BG); gfx_text(&f_small, 8, 246, t, C_TEXT, C_BG);
		ok = cwb_wait(300) && cwb_key(id) && cwb_wait(200);
		c7_tone(0);
	}
	radio_ptt(0);
	while (keys_scan() != K_NONE) { delay_ms(10); wd_feed(); }	// (the key that stopped it: not taken by the page as well)
	sstv_reset();
	sx_last = ok ? 1 : 2;
	sx_draw(0);
	ui_toast(ok ? ui_tr(TXT_MSG_SENT) : ui_tr(TXT_CW_STOPPED));
}
static int sx_key(int k)		// 1: taken (every key is, on this page)
{
	if (k == K_BACK) {			// the receive page again, the decoder listening
		sx_on = 0;
		sstv_reset(); radio_decoders(DEC_SSTV);
		sstv_fresh = 1; sstv_draw();
		return 1;
	}
	if (k == K_UP || k == K_DOWN) { sx_mode = (uint8_t)((sx_mode + (k == K_DOWN ? 1 : SSTVTX_NMODES - 1)) % SSTVTX_NMODES); sx_last = 0; sx_draw(0); return 1; }
	if (k == K_STAR) {
		if (!sstvtx_have_picture()) { ui_toast(ui_tr(TXT_SSTV_NO_BOOT)); return 1; }
		sx_pic = (uint8_t)((sx_pic + 1) % SSTVTX_NPICS); sx_last = 0; sx_draw(0);
		return 1;
	}
	if (k == K_OK || k == K_HASH) sx_send();
	return 1;
}

void sstv_leave(void) { radio_force_fm(0); sstv_restore(); }
