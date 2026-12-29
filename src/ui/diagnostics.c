// SPDX-License-Identifier: GPL-3.0-or-later
#include "phy.h"		// 1.7: phy_stats (TX late)
#include "diagnostics.h"
#include "board.h"
#include "cal.h"
#include "c7000.h"
#include "chrome.h"
#include "codec.h"
#include "dmr.h"
#include "draw.h"
#include "language.h"
#include "flash.h"
#include "fm.h"
#include "fonts.h"
#include "format.h"
#include "gps.h"
#include "iddb.h"
#include "mini.h"
#include "overlay.h"
#include "p25.h"
#include "port.h"
#include "preferences.h"
#include "radio.h"
#include "rf.h"
#include "settings.h"
#include "ui.h"
#include "voice.h"

static int dcs_decode(uint32_t w, int own, int *inv)
{
	for (int pass = own ? 0 : 1; pass < 2; pass++)
		for (int pol = 0; pol < 2; pol++, w ^= 0x7FFFFF)
			for (int r = 0; r < 23; r++, w = (w >> 1) | ((w & 1) << 22))
				if (((w >> 9) & 7) == 4 && (pass || (int)(w & 0x1FF) == own)) {
					uint32_t data = w & 0xFFF, rem = data << 11;
					for (int b = 22; b >= 11; b--) if (rem & (1u << b)) rem ^= 0xC75u << (b - 11);
					if ((rem << 12 | data) != w) continue;
					for (int i = 0; i < 104; i++) if (dcs_codes[i] == (w & 0x1FF)) { *inv = pol; return (int)dcs_codes[i]; }
				}
	return 0;
}
// ---- tools > radio check: what the chips report, for photos ----
// Keep the codec driver's status strings intact; translate known statuses for display.
static const char *codec_status_display(void)
{
    const char *status = codec_status();
    static const ui_text_id_t ids[] = {
        TXT_DIAG_CODEC_NOT_LOADED,
        TXT_DIAG_CODEC_NOT_INSTALLED,
        TXT_DIAG_CODEC_DAMAGED,
        TXT_DIAG_CODEC_SIGNATURE,
        TXT_DIAG_CODEC_INSTALLED,
        TXT_DIAG_CODEC_READY,
        TXT_DIAG_CODEC_FAILED,
        TXT_DIAG_CODEC_SIM,
    };
    for (unsigned i = 0; i < sizeof ids / sizeof ids[0]; i++)
        if (!strcmp(status, ui_tr_english(ids[i]))) return ui_tr(ids[i]);
    return status;
}
void radiochk_draw(int full)
{
	char t[96], *p;		// 1.3: 32 was too short for several of these lines (the last one with "Stack", a weak signal, big cable counts)
	if (full) { app_title(ui_tr(TXT_TOOLS_RADIO_CHECK)); gfx_round(CARD_X, 48, CARD_W, 262, 14, C_CARD, C_BG); }
	// issue #74: the lines are gathered and the card's inside is drawn once (gfx_text_panel): no clear, no blink each second
	gfx_item_t it[12]; char bf[12][96]; int ni = 0;
#define RC_ADD(f_, x_, y_, s_, c_) do { strncpy(bf[ni], s_, 95); bf[ni][95] = 0; it[ni] = (gfx_item_t){ f_, (int16_t)(x_), (int16_t)(y_), c_, bf[ni] }; ni++; } while (0)
// Preserve the original English layout; longer localized counters can use the tiny
    // font before ellipsizing, so the actual diagnostic readings remain visible.
#define RC_FIT(f_, x_, y_, s_, c_, r_) do { \
        const font_t *font_ = (f_); int line_y_ = (y_); \
        if (ui_language_get() != UI_LANG_EN && font_ == &f_small && (x_) + gfx_text_w(font_, s_) > (r_)) { \
            font_ = &f_tiny; line_y_ += 2; \
        } \
        fit_item(&it[ni], bf[ni], font_, x_, line_y_, s_, c_, r_); ni++; \
    } while (0)
	int y = 52;
	p = put_s(t, ui_tr(TXT_DIAG_RF_SECTION));
	put_s(p, rf.section == 'A' ? "A  FD6818" : rf.section == 'B' ? "B  FD6818B" : ui_tr(TXT_DIAG_RF_UNLOCKED));
	if (rf.chip_id && rf.chip_id != 0x4819 && rf.chip_id != 0x4829) {	// an ID neither chip gives: shown for a report
		static const char hx[] = "0123456789ABCDEF"; char *q = t + strlen(t);
		q = put_s(q, "  ID "); for (int k = 12; k >= 0; k -= 4) *q++ = hx[(rf.chip_id >> k) & 15]; *q = 0;
	}
	RC_ADD(&f_small, 16, y, t, rf.section == '-' ? C_RED : C_TEXT); y += 24;
	p = put_s(t, ui_tr(TXT_DIAG_SIGNAL)); p = put_s(p, rf.dbm < 0 ? "-" : ""); p = put_u(p, (uint32_t)(rf.dbm < 0 ? -rf.dbm : rf.dbm), 1, ' ');
	p = put_s(p, ui_tr(TXT_DIAG_QUIET)); p = put_s(p, rf.quiet < 0 ? "-" : ""); p = put_u(p, (uint32_t)(rf.quiet < 0 ? -rf.quiet : rf.quiet), 1, ' ');	// 1.1.3
	p = put_s(p, ui_tr(TXT_DIAG_RAW)); put_u(p, rf.rssi_raw, 1, ' ');
	RC_FIT(&f_small, 16, y, t, C_TEXT, 206); y += 24;
	static const char hx[] = "0123456789ABCDEF";
	if (radio_tone() && !rv.am) {		// 1.2.1: a receive tone or code: the chip's status word, and of the looks with a
		// carrier since the channel was tuned, how many had "found" (F) and the other station's "tail" (T)
		p = put_s(t, ui_tr(TXT_DIAG_NZ)); p = put_u(p, rf.noise, 1, ' '); p = put_s(p, rf.open ? ui_tr(TXT_DIAG_OPEN_SHORT) : ui_tr(TXT_DIAG_SHUT_SHORT));
		for (int k = 12; k >= 0; k -= 4) *p++ = hx[(rf.sub >> k) & 15];
		p = put_s(p, " F"); p = put_u(p, rf.sub_found, 1, ' '); *p++ = '/'; p = put_u(p, rf.sub_n, 1, ' ');
		p = put_s(p, " T"); p = put_u(p, rf.sub_tail, 1, ' '); *p = 0;
	} else { p = put_s(t, ui_tr(TXT_DIAG_NOISE)); p = put_u(p, rf.noise, 1, ' '); p = put_s(p, rf.open ? ui_tr(TXT_DIAG_OPEN) : ui_tr(TXT_DIAG_CLOSED)); p = put_s(p, ui_tr(TXT_DIAG_TAILS)); put_u(p, rf.ste_n, 1, ' '); }	// 1.7 test2: the squelch tail (rf.c)
	{ int sm = radio_tone() && !rv.am;	// (the longer line in the small type)
	  RC_FIT(sm ? &f_tiny : &f_small, sm ? 10 : 16, y + (sm ? 3 : 0), t, rf.open ? C_GREEN : C_TEXT, 214); y += 24; }
	uint32_t id = flash_id();
	p = put_s(t, "Flash ");
	for (int i = 20; i >= 0; i -= 4) *p++ = hx[(id >> i) & 15];
	p = put_s(p, ui_tr(TXT_DIAG_IDS_PREFIX)); p = put_u(p, iddb_count(), 1, ' ');	// the DMR ID database
	*p = 0;
	RC_ADD(&f_small, 16, y, t, id ? C_TEXT : C_RED); y += 24;
	p = put_s(t, "Z"); p = put_u(p, (uint32_t)codeplug_found(), 1, ' ');
	if (cal_page()) { static const char hx[] = "0123456789ABCDEF"; p = put_s(p, ui_tr(TXT_DIAG_CAL)); for (int i = 16; i >= 0; i -= 4) *p++ = hx[(cal_page() >> i) & 15]; p = put_s(p, " rx"); p = put_u(p, cal_rx_adjust(), 1, ' '); *p++ = '/'; put_u(p, cal_tx_center() + 384u, 1, ' '); }	// 1.1.2: stored / old guess
	else put_s(p, ui_tr(TXT_DIAG_NO_CAL));
	RC_FIT(&f_small, 16, y, t, cal_page() ? C_TEXT : C_RED, 206); y += 24;
	if (radio_tone() && !rv.am && !rv.tx) {	// 1.2.1: with a receive tone or code, what the chip measures on the
		// signal: the tone's frequency word (0x68, bit 15 = none) and the code word it reads (0x69 high, 0x6A low; bit 15 of 0x69 = none)
		uint16_t v[3] = { rf_reg(0x68), rf_reg(0x69), rf_reg(0x6A) };
		p = t;
		for (int i = 0; i < 3; i++) { *p++ = "89A"[i]; *p++ = ' '; for (int k = 12; k >= 0; k -= 4) *p++ = hx[(v[i] >> k) & 15]; *p++ = ' '; }
		int inv = 0, c = v[1] & 0x8000 ? 0 : dcs_decode(((uint32_t)(v[1] & 0x7FF) << 12) | (v[2] & 0xFFF), radio_tone() & 0x8000 ? radio_tone() & 0x1FF : 0, &inv);
		if (c) { *p++ = 'D'; *p++ = (char)('0' + (c >> 6)); *p++ = (char)('0' + ((c >> 3) & 7)); *p++ = (char)('0' + (c & 7)); *p++ = inv ? 'I' : 'N'; }
		else if (!(v[0] & 0x8000)) { uint32_t hz10 = ((uint32_t)(v[0] & 0x1FFF) * 4843u + 5000u) / 10000u; p = put_u(p, hz10 / 10, 1, ' '); *p++ = '.'; *p++ = (char)('0' + hz10 % 10); p = put_s(p, "Hz"); }
		*p = 0;
	} else {
		p = put_s(t, "PA L/M/H "); p = put_u(p, cal_drive(rf.hz, 0), 1, ' '); *p++ = '/'; p = put_u(p, cal_drive(rf.hz, 1), 1, ' '); *p++ = '/';
		put_u(p, cal_drive(rf.hz, 2), 1, ' ');
	}
	RC_ADD(&f_tiny, 16, y + 2, t, C_TEXT); y += 20;
	p = put_s(t, "FM ");
	p = put_s(p, fm_chip_status() < 0 ? "-" : fm_chip_status() ? "ok" : ui_tr(TXT_DIAG_NONE));
	p = put_s(p, ui_tr(TXT_DIAG_CABLE)); p = put_u(p, port_rx_count(), 1, ' ');	// 1.1.1: bytes heard on the cable
	p = put_s(p, " ok"); p = put_u(p, port_frames_ok(), 1, ' ');	// 1.1.2: PC frames taken, and errors (bad checksums,
	if (port_errors()) { p = put_s(p, ui_tr(TXT_DIAG_ERR)); p = put_u(p, port_errors(), 1, ' '); }	// overruns, framing, breaks)
	if (board_uart_div != 45) { p = put_s(p, " "); p = put_u(p, board_sys_mhz, 1, ' '); p = put_s(p, "/"); p = put_u(p, board_uart_div, 1, ' '); }	// the clock / divisor, when odd
	*p = 0;
	RC_FIT(&f_small, 16, y, t, fm_chip_status() == 0 ? C_RED : board_uart_div != 45 || port_errors() ? C_ORANGE : C_TEXT, 206); y += 24;
	if (rv.mode == 2 && dsp_load) {		// EA7JRS: P25: the DSP time by part (demodulator, codes, vocoder)
		p = put_s(t, "DSP "); p = put_u(p, dsp_load, 1, ' '); p = put_s(p, "%  dem "); p = put_u(p, p25_load[0], 1, ' ');
		p = put_s(p, " fec "); p = put_u(p, p25_load[1], 1, ' '); p = put_s(p, " voc "); put_u(p, p25_load[2], 1, ' ');
	} else {
		p = put_s(t, ui_tr(TXT_DIAG_BAT_ADC)); p = put_u(p, (uint32_t)(rv.battery_raw < 0 ? 0 : rv.battery_raw), 1, ' ');
		p = put_s(p, "  DSP "); p = put_u(p, dsp_load, 1, ' '); put_s(p, "%  ");
	}
	RC_ADD(&f_small, 16, y, t, C_TEXT); y += 24;
	p = put_s(t, ui_tr(TXT_DIAG_FREQ)); p = put_freq(p, rf.hz, 4); p = put_s(p, ui_tr(TXT_DIAG_NO_LOCK)); p = put_u(p, rf.pll_fail, 1, ' ');
	// 1.7 test2 (GitHub #175, D-STAR heard broken live but clean in a repeater's echo): the last digital transmission's
	// slots the modem found nothing queued for (it sent idle bytes there: a break in the stream), of those it sent
	if (phy_stats.chunks) { p = put_s(p, ui_tr(TXT_DIAG_TX_LATE)); p = put_u(p, phy_stats.underruns, 1, ' '); *p++ = '/'; p = put_u(p, phy_stats.chunks, 1, ' '); }
	if (radio_dstar_dev(-1) != 1000) { p = put_s(p, "  DS "); put_u(p, (uint32_t)radio_dstar_dev(-1), 1, ' '); }	// (#175: a trimmed D-STAR deviation shows)
	RC_FIT(&f_small, 16, y, t, phy_stats.underruns ? C_ORANGE : C_TEXT, 206); y += 24;
	{ char ct[128]; p = put_s(ct, ui_tr(TXT_DIAG_CODEC)); const char *status = codec_status_display();
	  int n = utf8_prefix_len(status, 100); memcpy(p, status, (size_t)n); p[n] = 0;
	  RC_FIT(&f_tiny, 16, y + 2, ct, codec_ready() ? C_GREEN : C_ORANGE, 206); }
	uint32_t ns; int st = settings_state(&ns);
	p = put_s(t, ui_tr(TXT_DIAG_SETTINGS));
	if (crash_log.magic == CRASH_MAGIC && crash_log.count) {	// 1.1: the last crash, for a report
		static const char hx[] = "0123456789ABCDEF";
		p = put_s(t, ui_tr(TXT_DIAG_CRASH)); p = put_u(p, crash_log.count, 1, ' '); p = put_s(p, "x  v"); p = put_u(p, crash_log.vec, 1, ' '); p = put_s(p, ui_tr(TXT_DIAG_AT));
		for (int i = 28; i >= 0; i -= 4) *p++ = hx[(crash_log.pc >> i) & 15];
		*p = 0; st = 0;
	} else if (st < 0) put_s(p, ui_tr(TXT_DIAG_NOT_SAVED));
	else { p = put_s(p, st ? ui_tr(TXT_DIAG_SAVED) : ui_tr(TXT_DIAG_SAVE_FAIL)); p = put_u(p, ns, 1, ' '); p = put_s(p, ")"); }
	if (crash_log.magic == CRASH_MAGIC && crash_log.stack_low < STACK_WARN) {	// EA7JRS: the stack came near its end (main.c)
		p = t + strlen(t); p = put_s(p, ui_tr(TXT_DIAG_STACK_LOW)); p = put_u(p, crash_log.stack_low, 1, ' '); put_s(p, " B"); st = 0;
	} else if (!(crash_log.magic == CRASH_MAGIC && crash_log.count) && board_stack_free()) {	// 1.3: the spare stack, for a report
		p = t + strlen(t); p = put_s(p, ui_tr(TXT_DIAG_STACK)); p = put_u(p, board_stack_free() / 1024, 1, ' '); *p++ = '.'; p = put_u(p, board_stack_free() % 1024 * 10 / 1024, 1, '0'); put_s(p, "k");
	}
	RC_ADD(&f_tiny, 16, y + 22, t, st == 0 ? C_RED : C_DIM);
	gfx_text_panel(10, 52, 204, y + 22 + f_tiny.h - 52, C_CARD, it, ni);
#undef RC_ADD
#undef RC_FIT
}

// ---- tools > DMR check (1.3 test5): what this radio's DMR modem received and sent, for photos. Radios side by side,
// one keys up, and each screen says what it sent or what it made of it. The "this over" counts start again when
// bursts come after 1.5 s without any, and at each key-up; the last lines count from power-on. Keys: 5 which color
// codes are received (kept), 9 the newer RF section's receive set-up (kept; dmr.c at dmr_bset), 1 / 3 the modem's AF
// gain and 7 its receive polarity (bench tests: until the next tune) ----
typedef struct { uint32_t def, use, voice, lc, term, fec; } dck_rx_t;
typedef struct { uint32_t tick, sent, rf, pa; } dck_tx_t;
static dck_rx_t dck_rx0, dck_rxp;
static dck_tx_t dck_tx0;
static uint32_t dck_quiet = 60000, dck_acc;
static uint8_t dck_was_tx;
static void dck_rx_now(dck_rx_t *r) { r->def = dmr_diag.deframes; r->use = dmr_diag.usable; r->voice = dmr_stats.bursts; r->lc = dmr_stats.lcs; r->term = dmr_stats.terms; r->fec = dmr_stats.bad_frames; }
static void dck_tx_now(dck_tx_t *t) { t->tick = dmr_diag.tx_ticks; t->sent = dmr_stats.tx_bursts; t->rf = dmr_rftx_n; t->pa = rf.pa_keys; }
static void dmrchk_track(uint32_t ms)	// every UI tick, the screen open or not: an over is counted from its start
{
	dck_rx_t n; dck_rx_now(&n);
	if (n.def != dck_rxp.def) { if (dck_quiet >= 1500) dck_rx0 = dck_rxp; dck_quiet = 0; }
	else if (dck_quiet < 60000) dck_quiet += ms;
	dck_rxp = n;
	if (rv.tx && !dck_was_tx) dck_tx_now(&dck_tx0);
	dck_was_tx = rv.tx;
}
static char *put_phase(char *p, uint32_t ph)	// PHASE_OUT: the AF phase's largest (b29:16) and smallest (b13:0), 14 bits signed
{
	int hi = (int)((ph >> 16) & 0x3FFF), lo = (int)(ph & 0x3FFF);
	if (hi & 0x2000) hi -= 0x4000;
	if (lo & 0x2000) lo -= 0x4000;
	*p++ = hi < 0 ? '-' : '+'; p = put_u(p, (uint32_t)(hi < 0 ? -hi : hi), 1, ' ');
	*p++ = ' '; *p++ = lo < 0 ? '-' : '+'; p = put_u(p, (uint32_t)(lo < 0 ? -lo : lo), 1, ' ');
	return p;
}
static char *put_hex(char *p, uint32_t v, int digits) { static const char hx[] = "0123456789ABCDEF"; for (int i = 4 * (digits - 1); i >= 0; i -= 4) *p++ = hx[(v >> i) & 15]; *p = 0; return p; }
static void dck_line(int *y, const char *t, color_t c, int tiny)
{
	gfx_item_t it; char b[64];		// the line and its background in one go (issue #74)
	if (tiny || 16 + gfx_text_w(&f_small, t) > 210) fit_item(&it, b, &f_tiny, 12, *y + (tiny ? 1 : 3), t, c, 212);
	else fit_item(&it, b, &f_small, 16, *y, t, c, 999);
	gfx_text_panel(8, *y, 204, tiny ? 18 : 22, C_CARD, &it, 1);
	*y += tiny ? 19 : 23;
}
// 1.6 (GitHub #75): page 2 (key 0): the last data packet and the last control messages (CSBKs) as they came (dmr.c's
// dmr_cap), in hex: a photo of it after another make's radio sends a text, a radio check or a call alert shows how it
// sends them. It only records what is received
static uint8_t dck_page;
static char *put_hexb(char *p, const uint8_t *b, int n) { for (int i = 0; i < n; i++) p = put_hex(p, b[i], 2); *p = 0; return p; }
static void dmrcap_draw(void)
{
	char t[96], *p; int y = 52;
	const dmr_cap_t *c = &dmr_cap;
	const char *st = c->shown ? ui_tr(TXT_DIAG_DATA_READ) : c->crc_bad ? ui_tr(TXT_DIAG_CRC_BAD) : c->n ? ui_tr(TXT_DIAG_NOT_READ) : ui_tr(TXT_DIAG_NO_BLOCKS);
	int have = c->hdr[0] || c->hdr[1] || c->hdr[2] || c->hdr[5];
	if (have) {
		p = put_s(t, ui_tr(TXT_DIAG_DATA_DPF)); p = put_u(p, c->hdr[0] & 0x0F, 1, ' '); p = put_s(p, " SAP "); p = put_u(p, c->hdr[1] >> 4, 1, ' ');
		p = put_s(p, ui_tr(TXT_DIAG_BLOCK)); p = put_u(p, c->hdr[8] & 0x7F, 1, ' '); p = put_s(p, "  "); put_s(p, st);
	} else put_s(t, ui_tr(TXT_DIAG_NO_DATA));
	dck_line(&y, t, !have ? C_DIM : c->shown ? C_GREEN : C_ORANGE, 0);
	if (have) {
		p = put_s(t, (c->hdr[0] & 0x80) ? "TG " : ui_tr(TXT_DIAG_TO)); p = put_u(p, (uint32_t)c->hdr[2] << 16 | c->hdr[3] << 8 | c->hdr[4], 1, ' ');
		p = put_s(p, ui_tr(TXT_DIAG_FROM)); p = put_u(p, (uint32_t)c->hdr[5] << 16 | c->hdr[6] << 8 | c->hdr[7], 1, ' ');
		p = put_s(p, ui_tr(TXT_DIAG_LEN)); put_u(p, c->n, 1, ' ');
	} else t[0] = 0;
	dck_line(&y, t, C_TEXT, 0);
	p = put_s(t, "H  "); if (have) put_hexb(p, c->hdr, 10); else *p = 0;
	dck_line(&y, have ? t : "", C_TEXT, 1);
	for (int off = 0; off < 48; off += 10) {	// the packet's first 48 octets, 10 a line
		int k = c->n > off ? (c->n - off < 10 ? c->n - off : 10) : 0;
		if (off + k > 48) k = 48 - off;
		if (k) { p = put_u(t, (uint32_t)off, 2, '0'); p = put_s(p, " "); put_hexb(p, c->pkt + off, k); } else t[0] = 0;
		dck_line(&y, t, C_TEXT, 1);
	}
	for (int i = 0; i < 3; i++) {			// the last three CSBKs, newest first
		if (i < c->ncsbk) { p = put_s(t, "C"); p = put_u(p, (uint32_t)i + 1, 1, ' '); p = put_s(p, " "); put_hexb(p, c->csbk[i], 10); } else t[0] = 0;
		dck_line(&y, t, C_TEXT, 1);
	}
}
void dmrchk_draw(int full)
{
	char t[96], *p;
	if (full) { app_title(ui_tr(TXT_TOOLS_DMR_CHECK)); gfx_round(CARD_X, 48, CARD_W, 262, 14, C_CARD, C_BG); }
	if (dck_page) { dmrcap_draw(); if (full) gfx_text_c(&f_tiny, SAFE_W / 2, 291, ui_tr(TXT_DIAG_RAW_HINT), C_DIM, C_CARD); return; }
	int y = 52, on = dmr_active();
	dck_rx_t r; dck_tx_t x; dck_rx_now(&r); dck_tx_now(&x);
	p = put_s(t, "RF "); *p++ = rf.section; *p = 0;
	if (on) {
		p = put_s(p, "  CC"); p = put_u(p, rv.cc, 1, ' '); p = put_s(p, " TS"); p = put_u(p, rv.ts, 1, ' ');
		p = put_s(p, dmr_diag.any ? ui_tr(TXT_DIAG_ANY_CC) : ui_tr(TXT_DIAG_CC_MATCH)); if (!dmr_cc_mode) put_s(p, " (auto)");
	} else put_s(p, ui_tr(TXT_DIAG_NO_DMR));
	dck_line(&y, t, on ? C_TEXT : C_ORANGE, 0);
	uint32_t def = r.def - dck_rx0.def, use = r.use - dck_rx0.use;
	p = put_s(t, ui_tr(TXT_DIAG_RX_SLOTS)); p = put_u(p, def, 1, ' '); p = put_s(p, ui_tr(TXT_DIAG_GOOD)); put_u(p, use, 1, ' ');
	dck_line(&y, t, use ? C_GREEN : def ? C_RED : C_TEXT, 0);
	p = put_s(t, ui_tr(TXT_DIAG_VOICE)); p = put_u(p, r.voice - dck_rx0.voice, 1, ' '); p = put_s(p, "  LC "); p = put_u(p, r.lc - dck_rx0.lc, 1, ' ');
	p = put_s(p, ui_tr(TXT_DIAG_END)); p = put_u(p, r.term - dck_rx0.term, 1, ' '); p = put_s(p, "  fec "); put_u(p, r.fec - dck_rx0.fec, 1, ' ');
	dck_line(&y, t, C_TEXT, 0);
	p = put_s(t, ui_tr(TXT_DIAG_FROM_START)); p = put_u(p, dmr_call.src, 1, ' '); p = put_s(p, dmr_call.group ? " > TG " : " > ID "); p = put_u(p, dmr_call.dst, 1, ' ');
	p = put_s(p, "  cc"); put_u(p, dmr_call.cc, 1, ' ');
	dck_line(&y, t, dmr_call.active ? C_GREEN : C_DIM, 0);
	p = put_s(t, ui_tr(TXT_DIAG_AF_BURST)); p = put_phase(p, dmr_diag.phase); p = put_s(p, ui_tr(TXT_DIAG_BAD)); p = put_phase(p, dmr_diag.phase_bad); *p = 0;
	dck_line(&y, t, C_TEXT, 1);
	{ uint32_t m = c7_rf_mode();
	  p = put_s(t, ui_tr(TXT_DIAG_AF_NOW)); p = put_phase(p, on ? dmr_phase_now() : 0); p = put_s(p, " g"); p = put_hex(p, (m >> 16) & 0xFF, 2);
	  // the newer RF section: its receive set-up (1..4; a: finding one, k: the one kept or chosen) and the level now
	  if (on && dmr_diag.bset) { p = put_s(p, " s"); *p++ = (char)('0' + dmr_diag.bset); *p++ = dmr_bset ? 'k' : 'a'; *p = 0; }
	  if (on && dmr_diag.bset) { int l = dmr_diag.lvl; *p++ = ' '; if (l < 0) { *p++ = '-'; l = -l; } p = put_u(p, (uint32_t)l, 1, ' '); *p = 0; } }
	dck_line(&y, t, C_TEXT, 1);
	// the chip's own words for the last usable burst and the last unusable slot (RX_TYPE_INFO), and its error counts for
	// the last usable burst (RECV_INFO_COUNT: wrong sync symbols / FSK error)
	p = put_hex(t, dmr_diag.info, 8); *p++ = ' '; p = put_hex(p, dmr_diag.info_bad, 8); p = put_s(p, ui_tr(TXT_DIAG_ERRORS)); p = put_u(p, dmr_diag.err >> 24, 1, ' '); *p++ = '/'; put_u(p, dmr_diag.err & 0xFF, 1, ' ');
	dck_line(&y, t, C_TEXT, 1);
	uint32_t sent = x.sent - dck_tx0.sent, rfn = x.rf - dck_tx0.rf, pa = x.pa - dck_tx0.pa, tk = x.tick - dck_tx0.tick;
	p = put_s(t, ui_tr(TXT_DIAG_TX_SLOTS)); p = put_u(p, tk, 1, ' '); p = put_s(p, ui_tr(TXT_DIAG_SENT)); put_u(p, sent, 1, ' ');
	dck_line(&y, t, rv.tx && !tk ? C_RED : rv.tx ? C_ORANGE : C_TEXT, 0);
	p = put_s(t, "rf "); p = put_u(p, rfn, 1, ' '); p = put_s(p, "  pa "); p = put_u(p, pa, 1, ' '); p = put_s(p, ui_tr(TXT_DIAG_NO_LOCK)); put_u(p, rf.pll_fail, 1, ' ');
	dck_line(&y, t, sent && (!rfn || !pa) ? C_RED : C_TEXT, 0);
	p = put_s(t, ui_tr(TXT_DIAG_RST)); p = put_u(p, dmr_stats.restarts, 1, ' '); p = put_s(p, ui_tr(TXT_DIAG_STALL)); p = put_u(p, dmr_diag.stalls, 1, ' ');
	p = put_s(p, ui_tr(TXT_DIAG_LOST)); p = put_u(p, dmr_diag.stuck, 1, ' '); p = put_s(p, ui_tr(TXT_DIAG_STALE)); p = put_u(p, dmr_diag.stale, 1, ' ');
	// (the newer RF section: strong signals that gave nothing for 0.8 s / set-ups changed for it)
	if (dmr_diag.bset) { p = put_s(p, " ns "); p = put_u(p, dmr_diag.nosync, 1, ' '); *p++ = '/'; put_u(p, dmr_diag.moves, 1, ' '); }
	dck_line(&y, t, dmr_diag.stalls || dmr_diag.stuck ? C_ORANGE : C_TEXT, 1);
	p = put_s(t, ui_tr(TXT_DIAG_INTS)); p = put_u(p, dmr_diag.sys_ints, 1, ' '); p = put_s(p, ui_tr(TXT_DIAG_SLOTS)); p = put_u(p, dmr_diag.ticks, 1, ' '); p = put_s(p, " m "); put_hex(p, c7_rf_mode(), 8);
	dck_line(&y, t, C_TEXT, 1);
	if (full) gfx_text_c(&f_tiny, SAFE_W / 2, 291, ui_tr(TXT_DIAG_HINT), C_DIM, C_CARD);
}
void dmrchk_key(int k)
{
	static const ui_text_id_t mode[3] = { TXT_DIAG_CC_TYPE, TXT_DIAG_CC_CH, TXT_DIAG_CC_ANY };
	if (k == K_0) { dck_page ^= 1; dmrchk_draw(1); return; }	// 1.6 (GitHub #75): the raw page and back
	if (dck_page) { if (k == K_OK) { memset(&dmr_cap, 0, sizeof dmr_cap); dmrchk_draw(0); } return; }
	if (k == K_OK) { dck_rx_now(&dck_rx0); dck_tx_now(&dck_tx0); dmrchk_draw(0); return; }
	if (k == K_5) { int m = (radio_dmr_cc_mode(-1) + 1) % 3; radio_dmr_cc_mode(m); dmrchk_draw(0); ui_toast(ui_tr(mode[m])); return; }
	if (!dmr_active() || rv.tx) return;
	if (k == K_1 || k == K_3) {
		int g = (int)((c7_rf_mode() >> 16) & 0xFF) + (k == K_3 ? 2 : -2);
		c7_rf_mode_gain(g < 0x08 ? 0x08 : g > 0x7E ? 0x7E : g);
	} else if (k == K_7) c7_rf_mode_flip();
	else if (k == K_9) {		// the newer RF section's receive set-up: auto, 1, 2, 3, 4 (kept)
		static const ui_text_id_t bs[5] = { TXT_DIAG_SETUP_AUTO, TXT_DIAG_SETUP_1, TXT_DIAG_SETUP_2, TXT_DIAG_SETUP_3, TXT_DIAG_SETUP_4 };
		if (rf.section != 'B') { ui_toast(ui_tr(TXT_DIAG_NEED_RFB)); return; }
		int b = (radio_dmr_bset(-1) + 1) % 5; radio_dmr_bset(b); dmrchk_draw(0); ui_toast(ui_tr(bs[b])); return;
	}
	else return;
	dmrchk_draw(0);
}

void dmrchk_tick(uint32_t ms, int visible)
{
	dmrchk_track(ms);
	if (visible && (dck_acc += ms) >= 250) { dck_acc = 0; dmrchk_draw(0); }
}

void radiochk_key(int key)
{
	if (key == K_8) {		// 1.8 (GitHub #175): the D-STAR transmit deviation, for tests against a hotspot's BER
		static char m[40]; char *p = put_s(m, ui_tr(TXT_DIAG_DS_DEV)); p = put_u(p, (uint32_t)radio_dstar_dev(1), 1, ' '); put_s(p, " Hz");
		ui_toast(m); radiochk_draw(1); return;
	}
	if (key != K_OK || !codec_ready()) return;
	ui_toast(ui_tr(TXT_DIAG_CODEC_TEST));
	codec_selftest();
	ui_overlay_hold(0);
	radiochk_draw(1);
}
