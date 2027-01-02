// SPDX-License-Identifier: GPL-3.0-or-later
#include "home.h"
#include "analog.h"
#include "aprs.h"
#include "board.h"
#include "c7000.h"
#include "chans.h"
#include "chmode.h"
#include "chrome.h"
#include "codec.h"
#include "crypt.h"
#include "dmr.h"
#include "dpmr.h"
#include "draw.h"
#include "dstar.h"
#include "fm.h"
#include "fonts.h"
#include "format.h"
#include "geo.h"
#include "gps.h"
#include "icons.h"
#include "m17.h"
#include "mini.h"
#include "nxdn.h"
#include "p25.h"
#include "preferences.h"
#include "radio.h"
#include "rf.h"
#include "settings.h"
#include "t3.h"
#include "tetra_radio.h"
#include "ui.h"
#include "voice.h"
#include "ysf.h"

// ---- pills: home_pills (1.1.3: the row fits itself to the card) ----

// ---- home ----
#define HOME_Y	28
#define NAME_Y	(HOME_Y + 8)
#define FREQ_Y	(HOME_Y + 30)
#define CHIP_Y	(HOME_Y + 86)
#define METER_Y	(HOME_Y + 122)
#define INFO_Y	(HOME_Y + 142)
#define CARD_H	166
#define B_Y	(HOME_Y + CARD_H + 8)
#define G_Y	(B_Y + 72)

// issue #74: the home screen's parts are drawn in place, never cleared first (a clear and then the text shows on the
// panel as a blink). The cards themselves only on a full drawing
static int home_full;
// 1.8 (#212; PR #246, wvunderground): on a channel, the zone's name over the channel's, the name large and the frequency
// under it in the medium size (Settings > Display & sound > Zone name). The VFO, a number being typed and FM radio keep
// the other layout. In test1-5 the zone stood after the clock, where a long one was cut
static int zl_shown = -1, home_typing;	// the layout on the screen now (-1: none yet); digits being typed
static const ui_home_entry_t *home_ent;
static int home_zl(void) { return zone_card && rv.ch && !home_typing && !fm_playing(); }
static int other_shown(void) { return rv.dual == 2 && !rv.tx; }
static int home_layout(void)		// the layout changed: the whole card drawn again; 1: done
{
	int zl = home_zl();
	if (zl == zl_shown) return 0;
	int first = zl_shown < 0; zl_shown = zl;
	if (first || home_full || !home_ent) return 0;
	home_render(home_ent);
	return 1;
}
// (a function of its own: PR #246 saw csky GCC -Os reuse side_b_now()'s condition flag after another compare)
static __attribute__((noinline)) const char *side_letter(int other) { return side_b_now() ^ other ? "B" : "A"; }
static void home_zone_card(const char *name, const char *sh, const char *tn)
{
	char z[40], n[64], fq[24], sub[3] = "";
	strncpy(z, zone_name(radio_zone()), sizeof z - 1); z[sizeof z - 1] = 0; fit_dots(&f_small, z, 172);
	strncpy(n, name, sizeof n - 1); n[sizeof n - 1] = 0;
	const font_t *f = &f_big; int dy = 0;	// a long name: the medium size, then the small one cut with ".."
	if (gfx_text_w(f, n) > 178) { f = &f_med; dy = 4; if (gfx_text_w(f, n) > 178) { f = &f_small; dy = 7; fit_dots(f, n, 178); } }
	// the zone, and in the card's top right corner the side this card is (A or B)
	const char *sd = side_letter(other_shown() || (pttb_hold && rv.tx && radio_on_b()));
	gfx_item_t zr[2] = { { &f_small, 14, NAME_Y - 1, C_TEAL, z }, { &f_small, (int16_t)(205 - gfx_text_w(&f_small, sd)), NAME_Y - 1, C_DIM, sd } };
	gfx_text_panel(14, NAME_Y - 1, 192, 18, C_CARD, zr, 2);
	gfx_item_t it[1] = { { f, 14, (int16_t)(NAME_Y + 17 + dy), rv.tx ? C_RED : other_shown() ? C_ORANGE : C_TEXT, n } };
	gfx_text_panel(14, NAME_Y + 17, 180, 31, C_CARD, it, 1);
	gfx_round(194, NAME_Y + 26, 12, 12, 6, rv.tx ? C_RED : rv.rx ? C_GREEN : C_CARD, C_CARD);
	// the frequency, its 10 Hz digits or "MHz", and at the right the shift and the tone (as the name line has them)
	uint32_t hz = rv.tx ? rv.tx_hz : rv.hz;
	put_freq(fq, hz, 4);
	if (hz % 100) { sub[0] = (char)('0' + hz % 100 / 10); if (hz % 10) sub[1] = (char)('0' + hz % 10); }
	int x = 14 + gfx_text_w(&f_med, fq), fy = NAME_Y + 49;
	int tw = tn[0] ? gfx_text_w(&f_small, tn) : 0, sw = sh[0] ? gfx_text_w(&f_med, sh) + 6 : 0;
	gfx_item_t fi[4] = { { &f_med, 14, (int16_t)fy, rv.tx ? C_RED : C_TEXT, fq },
		{ &f_small, (int16_t)(x + (sub[0] ? 2 : 5)), (int16_t)(fy + 4), sub[0] ? C_TEXT : C_DIM, sub[0] ? sub : "MHz" },
		{ &f_small, (int16_t)(206 - tw), (int16_t)(fy + 4), C_CYAN, tn },
		{ &f_med, (int16_t)(206 - tw - sw), (int16_t)fy, sh[0] == '+' ? C_GREEN : C_ORANGE, sh } };
	gfx_text_panel(10, fy, 206, 24, C_CARD, fi, sh[0] ? 4 : tn[0] ? 3 : 2);
}
void home_name(void)
{
	char t[80];
	if (home_layout()) return;
	if (other_shown() && zl_shown == 1) put_s(t, rv.name);	// (its letter is in the corner)
	else if (rv.dual == 2 && !rv.tx) { char *p = put_s(t, side_b_now() ? "A: " : "B: "); put_s(p, rv.name); }	// (the other side on the receiver: its own state, so its own name)
	else if (fm_playing()) put_s(t, "FM RADIO ON");
	else put_s(t, rv.tx ? (pttb_hold ? "TX B" : rv.vox ? "VOX TX" : "TX") : rv.ch ? rv.name : side_b_now() ? "VFO-B" : "VFO-A");	// 1.2: VOX says it keyed (Discord); 1.7 (PR #180, EA7JRS): which VFO
	// 1.7: a name too long for the line in the small size, then cut with ".." (it was cut through a letter at the dot)
	const font_t *f = &f_med; int dy = 0;
	char name[64]; t[60] = 0; put_s(name, t);	// (uncut, for the zone card)
	if (gfx_text_w(f, t) > 178) { f = &f_small; dy = 3; fit_dots(f, t, 178); }
	// 1.7 (PR #180, EA7JRS): at the right of the name, the repeater shift (+ green, - orange) and, in FM, the tone in
	// use: T (sent), TSQ (sent and listened for), SQL (listened for), DCS. Left out when the name has no room for them
	// (a long name in the small size never has); the line under the meter still shows them in full. One panel: no blink
	const char *sh = !rv.tx && !fm_playing() && rv.tx_hz && rv.tx_hz != rv.hz ? (rv.tx_hz > rv.hz ? "+" : "-") : "";
	uint16_t txt = rv.tx_hz ? radio_tx_tone() : 0, rxt = rv.tone;
	const char *tn = fm_playing() || rv.mode || rv.am ? "" : (txt | rxt) & 0x8000 ? "DCS" : txt && rxt ? "TSQ" : txt ? "T" : rxt ? "SQL" : "";
	if (zl_shown == 1) { home_zone_card(name, sh, tn); return; }
	int tw = tn[0] ? gfx_text_w(&f_small, tn) : 0, sw = sh[0] ? gfx_text_w(&f_med, sh) + 6 : 0;
	gfx_item_t it[3] = { { f, 14, (int16_t)(NAME_Y + dy), rv.tx ? C_RED : rv.dual == 2 ? C_ORANGE : fm_playing() ? C_PINK : C_TEXT, t },
		{ &f_small, (int16_t)(186 - tw), NAME_Y + 4, C_CYAN, tn }, { &f_med, (int16_t)(186 - tw - sw), NAME_Y, sh[0] == '+' ? C_GREEN : C_ORANGE, sh } };
	int room = f == &f_med && 14 + gfx_text_w(f, t) + 8 <= 186 - tw - sw;
	gfx_text_panel(14, NAME_Y, 180, 22, C_CARD, it, room ? (sh[0] ? 3 : tn[0] ? 2 : 1) : 1);
	gfx_round(194, NAME_Y + 5, 12, 12, 6, rv.tx ? C_RED : rv.rx ? C_GREEN : C_CARD, C_CARD);
}

void home_draw_frequency(const ui_home_entry_t *entry)
{
	char t[80];
	home_ent = entry; home_typing = entry->channel[0] || entry->frequency[0];
	if (home_layout() || zl_shown == 1) return;	// (the zone card has its frequency with the name)
	if (entry->channel[0]) {
		int n = (int)strlen(entry->channel);
		for (int i = 0; i < 3; i++) t[i] = i < n ? entry->channel[i] : '-';
		t[3] = 0;
		int16_t label_x = (int16_t)(12 + gfx_text_w(&f_freq, t) + 8);
		gfx_item_t it[3] = {
			{ &f_freq, 12, FREQ_Y, C_CYAN, t },
			{ &f_tiny, label_x, FREQ_Y + 4, C_DIM, "Channel #" },
			{ &f_tiny, label_x, FREQ_Y + f_freq.asc - f_tiny.asc, C_DIM, "OK: Go / *: MHz" },
		};
		gfx_text_panel(10, FREQ_Y, 206, 46, C_CARD, it, 3);
		return;
	} else if (entry->frequency[0]) {		// typing: "146.5--" with dashes for the digits still to come
		char *p = t;
		int n = (int)strlen(entry->frequency);
		for (int i = 0; i < 7; i++) { if (i == (entry->wide ? 4 : 3)) *p++ = '.'; *p++ = i < n ? entry->frequency[i] : '-'; }
		*p = 0;
	} else put_freq(t, rv.tx ? rv.tx_hz : rv.hz, 4);
	// 1.7: the 10 Hz digits a 6.25 kHz channel has (446.10625, 446.103125) small after the fourth decimal, where "MHz"
	// goes: they were dropped, so 446.10625 read 446.1062. The digits are all one width (fonts.h), so "MHz" fits
	// after any frequency under 1000 MHz (it was left out after 446.0000 and 462.5625)
	char sub[3] = ""; uint32_t hz = rv.tx ? rv.tx_hz : rv.hz;
	if (!entry->frequency[0] && hz % 100) { sub[0] = (char)('0' + hz % 100 / 10); if (hz % 10) sub[1] = (char)('0' + hz % 10); }
	int x = 12 + gfx_text_w(&f_freq, t);
	color_t fc = rv.tx ? C_RED : entry->frequency[0] ? C_CYAN : C_TEXT;
	// 1.8: with the wider tabular digits (PR #205) "MHz" in the small type no longer fitted after 146.5200 and was left
	// out: the tiny type then, which fits
	const font_t *uf = x + 5 + gfx_text_w(&f_small, sub[0] ? sub : "MHz") <= 214 ? &f_small : &f_tiny;
	int uy = FREQ_Y + (uf == &f_small ? 18 : 22);
	gfx_item_t it[2] = { { &f_freq, 12, FREQ_Y, fc, t }, sub[0] ? (gfx_item_t){ uf, (int16_t)(x + 2), (int16_t)uy, fc, sub } : (gfx_item_t){ uf, (int16_t)(x + 3), (int16_t)uy, C_DIM, "MHz" } };
	gfx_text_panel(10, FREQ_Y, 206, 46, C_CARD, it, x + 3 + gfx_text_w(uf, sub[0] ? sub : "MHz") <= 214 ? 2 : 1);
}

int side_b_now(void) { return saved.x[150] & 1; }	// 1.8: bits 1-4 hold the other side's squelch	// 1.1.2: side B in use (A/B, see ab_swap)
// 1.1.3: the row fits the card whatever it shows (B, SCAN, MON, NXDN96, D-STAR...): the roomiest layout that fits,
// then less padding, the mode in the small font, every pill in it, tighter still, and last short names (NX96, DSTAR,
// SQ4). In test1 NXDN96 and D-STAR ran off the card's edge
static const char *mode_brief(const char *s) { return !strcmp(s, "NXDN96") ? "NX96" : !strcmp(s, "D-STAR") ? "DSTAR" : s; }
static int pill_w(const font_t *f, const char *s, int pad) { int w = gfx_text_w(f, s) + 2 * pad; return w < 28 ? 28 : w; }
static int pill_at(int x, const char *s, color_t c, const font_t *f, int pad)
{
	int w = pill_w(f, s, pad);
	gfx_item_t it = { f, (int16_t)(x + (w - gfx_text_w(f, s)) / 2), (int16_t)(CHIP_Y + (f == &f_pill ? 4 : 5)), ink_on(c), s };	// 1.5: black on the light pills (Discord)
	gfx_text_round(x, CHIP_Y, w, 28, 14, c, C_CARD, &it, 1);	// the pill and its word in one go (issue #74)
	return x + w;
}
void home_pills(void)
{
	char ch[80], sq[80], sq2[80], *p;
	// 1.1.3: the side in use always shows, in a red pill of its own ("A" from the start, not "CH" until * was used)
	if (rv.scan) put_s(ch, "SCAN");
	else if (rv.ch) put_u(ch, rv.ch, 3, '0'); else put_s(ch, "VFO");
	if (radio_monitoring()) { put_s(sq, "MON"); put_s(sq2, "MON"); }
	else { p = put_s(sq, "SQ "); put_u(p, (uint32_t)radio_sq_now(), 1, '0'); p = put_s(sq2, "SQ"); put_u(p, (uint32_t)radio_sq_now(), 1, '0'); }	// the channel's own squelch
	const char *lab[4] = { ((side_b_now() ^ (rv.dual == 2)) || (pttb_hold && rv.tx)) ? "B" : "A", ch, sq, rv.am ? "AM" : mode_name(rv.mode) };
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
	gfx_fill(10, CHIP_Y, 2, 28, C_CARD);		// issue #74: only the gaps between the pills are filled, not the whole row
	for (int i = 0; i < 4; i++) { x = pill_at(x, t[i], col[i], lay[k].small || (i == 3 && lay[k].mode_small) ? &f_small : &f_pill, lay[k].pad); gfx_fill(x, CHIP_Y, lay[k].gap, 28, C_CARD); x += lay[k].gap; }
	const font_t *fd = lay[k].small ? &f_small : &f_pill;
	if (rv.dual && x + pill_w(fd, "DW", lay[k].pad) <= RIGHT) x = pill_at(x, "DW", C_TEAL, fd, lay[k].pad);
	if (x < 214) gfx_fill(x, CHIP_Y, 214 - x, 28, C_CARD);
}

// APRS+: the S-meter of the APRS LoRa+ project: nine S segments and six above S9 (+10 to +60 dB, taller), each in its own
// colour from blue through green and yellow to red, a white tick at S9, the unlit ones faintly tinted so the scale shows,
// and the scale's numbers under it. S9 is -93 dBm (IARU, above 30 MHz), 6 dB a point.
static int s_seg_x(int i) { return 13 + i * 12 + (i >= 9 ? 10 : 0); }
static int mic_seg = -1;
static int8_t pk_lv; static uint16_t pk_ms;	// (EA7JRS, PR #218) the S-meter peak, held for 2 s
static int mic_seg_now(void)
{
	int v = rv.tx && rv.mode ? c7_mic_peak() : rf_mic_level();
	if (!rv.tx) c7_mic_peak();
	if (v < 0 || !rv.tx || (rv.mode && radio_sending_data())) return -1;
	int n = 0; while (v) { n++; v >>= 1; }
	return n > 15 ? 15 : n;
}
void home_meter(void)
{
	int lv = rv.tx ? (mic_seg >= 0 ? mic_seg : 5 + 5 * ui_setting(SET_POWER)->v) : rv.level;	// transmitting: the power level in red (FM: the mic, EA7JRS #76)
	// the peak held: the highest segment of the last 2 s stays lit after the signal drops (home_update_mic lets it go)
	if (rv.tx) pk_lv = 0; else if (lv >= pk_lv) { pk_lv = (int8_t)lv; pk_ms = 0; }
	if (home_full) gfx_fill(10, METER_Y - 2, 204, 21, C_CARD);	// the segments are drawn over what they were
	for (int i = 0; i < 15; i++) {
		color_t c = rv.tx ? (mic_seg >= 0 ? s_col[i] : C_RED) : rv.blocked ? C_DIM : s_col[i];	// 1.3: grey: a signal the tone or code keeps muted
		if (i >= lv && i != pk_lv - 1) c = gfx_blend(c, C_CARD, 2);
		int h = i < 9 ? 9 : 12;
		gfx_round(s_seg_x(i), METER_Y + 10 - h, 10, h, 2, c, C_CARD);
	}
	if (!home_full) return;			// the scale does not change
	gfx_fill(s_seg_x(9) - 6, METER_Y - 2, 2, 12, C_TEXT);		// the step from S9 to the dB above it
	static const char *const lab[8] = { "1", "3", "5", "7", "9", "+20", "+40", "+60" };
	static const uint8_t at[8] = { 0, 2, 4, 6, 8, 10, 12, 14 };
	for (int i = 0; i < 8; i++) tiny_num(s_seg_x(at[i]) + (i < 5 ? 3 : -1), METER_Y + 13, lab[i], i == 4 ? s_col[8] : C_DIM);
}

void home_info(void)
{
	char t[80], l[24], *p;		// 1.3: room for the longest line (24 was 2 short for "FM W  RX only  tx  T103.5": the radio crashed)
	int s = rv.level > 9 ? 9 : rv.level;
	if (rv.tx) {
		p = put_s(t, "TX "); p = put_s(p, v_pow[ui_setting(SET_POWER)->v]); p = put_s(p, "  "); p = put_u(p, radio_tx_seconds(), 1, ' '); p = put_s(p, " s");
		int rs = radio_rpt_state(); if (rs) put_s(p, rs == 2 ? "  RPT OK" : "  RPT ...");	// 1.7 (#168): the repeater answered (or not yet)
	}
	else {
		p = put_s(t, "S"); p = put_u(p, (uint32_t)s, 1, '0');
		if (rv.level > 9) { p = put_s(p, "+"); p = put_u(p, (uint32_t)(rv.level - 9) * 10, 2, '0'); }
	}
	strncpy(l, t, sizeof l - 1); l[sizeof l - 1] = 0;
	color_t lc = rv.tx ? C_RED : rv.blocked ? C_ORANGE : rv.level ? s_col[(rv.level > 15 ? 15 : rv.level) - 1] : C_DIM;	// APRS+: the reading in its segment's colour
	p = t;
	if (rv.mode == 1) { p = put_s(p, "TS"); p = put_u(p, rv.ts, 1, '0'); p = put_s(p, " CC"); put_u(p, rv.cc, 1, '0'); }
	else if (rv.mode == 2) { static const char hx[] = "0123456789ABCDEF"; int nac = rv.rx ? rv.nac : radio_p25_nac_now(); p = put_s(p, "NAC ");	// 1.7: idle, the one sent
		*p++ = hx[(nac >> 8) & 15]; *p++ = hx[(nac >> 4) & 15]; *p++ = hx[nac & 15]; *p = 0; }
	else if (rv.am) put_s(p, rv.hz < 30000000 ? "AM  CB, RX only" : rv.hz >= 108000000 && rv.hz < 137000000 ? "AM air band" : "AM  RX only");
	else if (rv.mode == 3) put_s(p, "NXDN 4800");
	else if (rv.mode == 4) put_s(p, "NXDN 9600");
	else if (rv.mode == 5) { p = put_s(p, "dPMR  CC "); put_u(p, (uint32_t)(rv.rx && dpmr.cc >= 0 ? dpmr.cc : radio_dpmr_cc_now()), 1, ' '); }	// 1.7: its colour code: the one sent, in a call the one heard (as P25's NAC)
	else if (rv.mode == 6) { p = put_s(p, "YSF  DG-ID "); put_u(p, rv.rx ? ysf.dgid : (uint32_t)radio_dgid_sent(0), 1, ' '); }	// 1.6: idle, the DG-ID sent (the channel's own, bug 46); heard, the one heard
	else if (rv.mode == 7) put_s(p, "M17 4800");
	else if (rv.mode == 8) put_s(p, "D-STAR DV");
	else if (rv.mode == 9) put_s(p, "SSB  RX only");
	else if (rv.mode == RV_TETRA) { tetra_view_t v; tetra_view(&v); if (v.direct) put_s(p, "RX only"); else if (v.cell) { p = put_s(p, "LA "); p = put_u(p, v.la, 1, ' '); put_s(p, v.air_enc ? "  enc" : ""); } else put_s(p, "RX only"); }
	else {
		if (rv.blocked) p = put_s(p, rv.tone & 0x8000 ? "no code" : "no tone");	// 1.3: a signal muted for want of this tone or code
		else {
			p = put_s(p, rv.wide ? "FM W" : "FM N");
			if (!rv.tx_hz) p = put_s(p, "  RX only"); else if (rv.tx_hz != rv.hz) p = put_s(p, rv.tx_hz > rv.hz ? " +" : " -");
		}
		// 1.2.1: what is listened for; with nothing to listen for (or while talking) what is sent, marked "tx"
		uint16_t tn = rv.tx || !rv.tone ? radio_tx_tone() : rv.tone;
		if (!rv.tx_hz && !rv.tone) tn = 0;	// 1.3: a receive-only channel sends nothing: its transmit tone is not shown
		if (tn && !rv.tx && !rv.tone) p = put_s(p, "  tx");
		if (tn & 0x8000) { p = put_s(p, "  D"); *p++ = (char)('0' + ((tn >> 6) & 7)); *p++ = (char)('0' + ((tn >> 3) & 7)); *p++ = (char)('0' + (tn & 7)); *p++ = tn & 0x4000 ? 'I' : 'N'; *p = 0; }
		else if (tn) { p = put_s(p, "  T"); p = put_fix(p, tn, 1); }
	}
	// 1.8 (Discord: "TX High 12 s RPT ..." ran into the details on the right): when the two don't fit side by side,
	// the details go to the tiny type, and if they still don't fit they are cut with ".."
	const font_t *rf_ = &f_small; int lw = gfx_text_w(&f_small, l), room = 206 - 14 - lw - 8;
	if (gfx_text_w(rf_, t) > room) { rf_ = &f_tiny; if (gfx_text_w(rf_, t) > room) fit_dots(rf_, t, room > 20 ? room : 20); }
	gfx_item_t it[2] = { { &f_small, 14, INFO_Y, lc, l }, { rf_, (int16_t)(206 - gfx_text_w(rf_, t)), (int16_t)(INFO_Y + (rf_ == &f_tiny ? 3 : 0)), C_DIM, t } };
	gfx_text_panel(10, INFO_Y, 204, 18, C_CARD, it, 2);	// both in one go (issue #74)
}

static char *put_dpmr(char *p, uint32_t id)	// 1.7: a dPMR ID as a dPMR radio shows it ("1234567"), and your name for it
{
	p = dpmr_id_put(p, id);
	const char *nm = id < DPMR_RAW ? chans_tg_name(TGN_DPMR, id) : 0;
	if (nm) { p = put_s(p, "  "); p = put_s(p, nm); }
	return p;
}

// text that must stay inside a card: a smaller font first (medium -> small), then cut with ".." at the right edge
// the same as an item for gfx_text_panel (issue #74): buf holds the text (64 bytes)
// 1.7 test2: a call heard that the channel keeps from the speaker: "MUTED  DG-ID 15" (another code: its DG-ID, NAC,
// RAN, colour code or CAN) or "MUTED  not for this channel" (a talk group, list or ID not its own), in grey. It showed
// as a call playing, green, so two YSF radios on DG-ID 12 and 15 seemed to hear each other (the owner's test)
static void mute_text(char *t, int why, const char *code, uint32_t v, int hex)
{
	char *p = put_s(t, "MUTED  ");
	if (why != 1 || !code) { put_s(p, "not for this channel"); return; }
	p = put_s(p, code); *p++ = ' ';
	if (hex) { static const char hx[] = "0123456789ABCDEF"; for (int i = 8; i >= 0; i -= 4) *p++ = hx[(v >> i) & 15]; *p = 0; }
	else put_u(p, v, code[0] == 'D' ? 2 : 1, '0');
}
void home_side_b(void)
{
	char t[80], *p;
	if (home_full) gfx_round(CARD_X, B_Y, CARD_W, 66, 14, C_CARD, C_BG);
	gfx_item_t it[4]; char bf[4][64]; int ni = 0;	// issue #74: the three lines (1.8: and the side letter) are drawn in one go at the end
#define SB_FIT(f_, x_, y_, s_, c_) do { if (ni < 3) { fit_item(&it[ni], bf[ni], f_, x_, y_, s_, c_, 206); ni++; } } while (0)
	int sm = rv.dual == 1 && !rv.rx && !rv.tx && rv.mode != RV_TETRA ? 0 : rv.mode;	// dual watch on and nothing heard: the other side's card, whatever the mode in use
	int mu = rv.rx && sm == rv.mode && voice_gated() ? radio_gate_why() : 0;	// 1.7 test2: muted by the channel (mute_text)
	if (sm == 2) {				// P25: the call from the link control (the vocoder is built in)
		static const char hx[] = "0123456789ABCDEF";
		if (mu) mute_text(t, mu, "NAC", (uint32_t)p25.nac, 1);
		else {
			p = put_s(t, rv.rx ? "P25 CALL   NAC " : "P25   NAC ");
			{ int nac = rv.rx ? p25.nac : radio_p25_nac_now(); for (int i = 8; i >= 0; i -= 4) *p++ = hx[(nac >> i) & 15]; }	// 1.7: idle, the one sent
			*p = 0;
		}
		SB_FIT(&f_small, 14, B_Y + 6, t, rv.rx && !mu ? C_GREEN : C_DIM);
		if (!p25.lc_ok) put_s(t, rv.rx ? "Voice" : "Listening");
		else if (p25.group) { p = put_s(t, "TG "); put_tg(p, TGN_P25, p25.tg); }
		else { p = put_s(t, "Private "); put_u(p, p25.dst, 1, ' '); }
		SB_FIT(&f_med, 14, B_Y + 24, t, rv.rx && !mu ? C_CYAN : C_TEXT);
		if (p25.es_ok && p25.alg != 0x80) { p = put_s(t, "Encrypted, algorithm "); *p++ = hx[p25.alg >> 4]; *p++ = hx[p25.alg & 15]; *p = 0; }
		else if (p25.prot) put_s(t, "Encrypted");	// 1.7 (GitHub #178): by the link control, before the algorithm comes
		else if (p25.lc_ok && p25.src) { p = put_s(t, "From "); put_u(p, p25.src, 1, ' '); }
		else put_s(t, "P25 app: calls and details");
		SB_FIT(&f_small, 14, B_Y + 46, t, p25_encrypted() ? C_ORANGE : rv.rx ? C_TEXT : C_DIM);
	} else if (sm == 6) {			// YSF: callsigns from the header / DN data channel
		if (mu) { mute_text(t, mu, "DG-ID", ysf.dgid, 0); SB_FIT(&f_small, 14, B_Y + 6, t, C_DIM); }
		else SB_FIT(&f_small, 14, B_Y + 6, rv.rx ? (ysf.dt == 3 ? "YSF CALL  VW" : "YSF CALL  DN") : radio_ysf_vw() ? "YSF   sends VW" : "YSF   sends DN", rv.rx ? C_GREEN : C_DIM);	// 1.7: idle, the voice sent
		SB_FIT(&f_med, 14, B_Y + 24, ysf.src[0] ? ysf.src : rv.rx ? "Voice" : "Listening", rv.rx && !mu ? C_CYAN : C_TEXT);
		if (ysf.dst[0]) { p = put_s(t, "To "); put_s(p, ysf.dst); } else if (!codec_ready()) put_s(t, "DN needs the voice codec"); else put_s(t, "DN and VW voice");
		if (ysf.src[0] && gps.fix)	// EA7JRS: as a Yaesu's real-time navigation: where the talker is, from its GPS
			for (int i = 0; i < nstations; i++) if (stations[i].kind == RXK_C4FM && stations[i].lat_e5 != 0x7FFFFFFF && call_is(stations[i].call, ysf.src)
			    && (uint16_t)(aprs_now_min() - stations[i].up_min) < 10) {
				int d = geo_bearing_e5(gps.lat_e5, gps.lon_e5, stations[i].lat_e5, stations[i].lon_e5);
				static const char *const c8[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
				p = put_dist10(t, miles10(stations[i].lat_e5, stations[i].lon_e5) * 1609 / 1000); p = put_s(p, "  "); p = put_u(p, (uint32_t)d, 1, ' '); p = put_s(p, " "); p = put_s(p, c8[((d + 22) % 360) / 45]); put_s(p, "  GPS");
				break;
			}
		SB_FIT(&f_small, 14, B_Y + 46, t, rv.rx ? C_TEXT : C_DIM);
	} else if (sm == 7) {			// M17: callsigns from the LSF (by the LICH)
		if (mu) mute_text(t, mu, "CAN", m17.can, 0);
		else { p = put_s(t, rv.rx ? "M17 CALL   CAN " : "M17   CAN "); put_u(p, rv.rx ? m17.can : (uint32_t)radio_m17_can_now(), 1, ' '); }	// 1.7: idle, the one sent
		SB_FIT(&f_small, 14, B_Y + 6, t, rv.rx && !mu ? C_GREEN : C_DIM);
		SB_FIT(&f_med, 14, B_Y + 24, m17.src[0] ? m17.src : rv.rx ? "Voice" : "Listening", rv.rx && !mu ? C_CYAN : C_TEXT);
		if (m17.dst[0]) { p = put_s(t, "To "); put_s(p, m17.dst); } else { p = put_s(t, "Codec 2, my call "); put_s(p, saved.call[0] ? saved.call : "not set"); }
		SB_FIT(&f_small, 14, B_Y + 46, t, rv.rx ? C_TEXT : C_DIM);
	} else if (sm == RV_TETRA) {		// TETRA: the network or direct mode, the talkgroup, who talks
		tetra_view_t v; int on = tetra_view(&v), call = v.ssi || v.individual || (v.direct && v.enc);
		p = put_s(t, v.cell && !v.direct && v.hz != rv.hz ? "" : "TETRA  ");	// (room for the frequency)
		if (!on) put_s(p, "starting");
		else if (v.direct) put_s(p, "direct mode");
		else if (v.cell) { p = put_u(p, v.mcc, 3, '0'); *p++ = '-'; p = put_u(p, v.mnc, 1, ' '); if (v.hz != rv.hz) put_freq(put_s(p, "  "), v.hz, 4); }	// (a stronger cell of the network, or a call elsewhere)
		else put_s(p, v.state == TETRA_LOST ? "no network here" : "listening");
		SB_FIT(&f_small, 14, B_Y + 6, t, v.playing || v.cell ? C_GREEN : C_DIM);
		if (v.ssi && !v.individual) put_u(put_s(t, "TG "), v.ssi, 1, ' ');
		else put_s(t, !call ? "Listening" : v.individual ? "Private call" : "Hidden call");
		SB_FIT(&f_med, 14, B_Y + 24, t, v.playing ? C_CYAN : call && v.enc ? C_ORANGE : C_TEXT);
		if (call && v.enc) put_s(t, "Encrypted: silent");
		else if (v.playing && v.party) put_u(put_s(t, "From "), v.party, 1, ' ');
		else if (v.playing) put_s(t, "Voice");
		else if (v.individual) put_s(t, "Not played");
		else if (call) put_s(t, v.data ? "Data: no voice" : v.held ? "Nobody talks now" : !v.voice ? "No speech tables" : "Not marked: silent");
		else if (v.last_ssi) put_u(put_s(t, "Last: TG "), v.last_ssi, 1, ' ');
		else put_s(t, "Calls: Digital > TETRA");
		SB_FIT(&f_small, 14, B_Y + 46, t, call && v.enc ? C_ORANGE : v.playing ? C_TEXT : C_DIM);
	} else if (sm == 8) {			// D-STAR: MY / UR from the slow data, the text message
		SB_FIT(&f_small, 14, B_Y + 6, rv.rx ? "D-STAR CALL" : "D-STAR", rv.rx ? C_GREEN : C_DIM);
		SB_FIT(&f_med, 14, B_Y + 24, dstar.my[0] ? dstar.my : rv.rx ? "Voice" : "Listening", rv.rx ? C_CYAN : C_TEXT);
		if (dstar.text[0]) put_s(t, dstar.text); else if (dstar.ur[0]) { p = put_s(t, "UR "); put_s(p, dstar.ur); } else { p = put_s(t, "My call "); put_s(p, saved.call[0] ? saved.call : "not set"); }
		SB_FIT(&f_small, 14, B_Y + 46, t, rv.rx ? C_TEXT : C_DIM);
	} else if (sm == 5) {			// dPMR (1.7: it transmits): IDs as a dPMR radio shows them, 7 digits (the 24 bits were shown)
		uint32_t me, to; radio_dpmr_ids(&me, &to);
		if (mu) mute_text(t, mu, "CC", (uint32_t)(dpmr.cc >= 0 ? dpmr.cc : 0), 0);
		else put_s(t, rv.rx ? "dPMR CALL" : "dPMR");	// (the colour code heard: the line above)
		SB_FIT(&f_small, 14, B_Y + 6, t, rv.rx && !mu ? C_GREEN : C_DIM);
		if (!rv.rx) { p = put_s(t, "To "); put_dpmr(p, to); }	// idle: what PTT calls, as DMR's card
		else if (dpmr.id) { p = put_s(t, "From "); put_dpmr(p, dpmr_id_of_air(dpmr.id)); } else put_s(t, "Voice");
		SB_FIT(&f_med, 14, B_Y + 24, t, rv.rx && !mu ? C_CYAN : C_TEXT);
		if (!codec_ready()) put_s(t, "No voice codec installed");	// 1.5 (#83): the called ID too, once both halves are in
		else if (rv.rx && dpmr.to) { p = put_s(t, "To "); put_dpmr(p, dpmr_id_of_air(dpmr.to)); }
		else { p = put_s(t, "My ID "); if (me) dpmr_id_put(p, me); else put_s(p, "not set"); }
		SB_FIT(&f_small, 14, B_Y + 46, t, rv.rx ? C_TEXT : C_DIM);
	} else if (sm == 3 || sm == 4) {	// NXDN: the caller from the VCALL
		if (mu) mute_text(t, mu, "RAN", nxdn.ran, 0);
		else { p = put_s(t, rv.rx ? "NXDN CALL   RAN " : "NXDN   RAN "); put_u(p, rv.rx ? nxdn.ran : (uint32_t)radio_nxdn_ran_now(), 1, ' '); }	// 1.7: idle, the one sent
		SB_FIT(&f_small, 14, B_Y + 6, t, rv.rx && !mu ? C_GREEN : C_DIM);
		if (nxdn.ids) { p = put_s(t, nxdn.group ? "TG " : "To "); if (nxdn.group) put_tg(p, TGN_NXDN, nxdn.dst); else put_u(p, nxdn.dst, 1, ' '); }
		else put_s(t, rv.rx ? "Voice" : "Listening");
		SB_FIT(&f_med, 14, B_Y + 24, t, rv.rx && !mu ? C_CYAN : C_TEXT);
		if (nxdn.ids) { p = put_s(t, "From "); put_u(p, nxdn.src, 1, ' '); }
		else if (!codec_ready()) put_s(t, "No voice codec installed");
		else { p = put_s(t, "My NXDN ID "); put_u(p, saved.nxdn_id ? saved.nxdn_id : 1, 1, ' '); }
		SB_FIT(&f_small, 14, B_Y + 46, t, rv.rx ? C_TEXT : C_DIM);
	} else if (sm == 1) {
		if (t3.state != T3_OFF && !rv.rx) {
			char tt[80], *q = put_s(tt, t3.state == T3_FOLLOW ? "TIER III  CALL" : t3.state == T3_CAMPED ? "TIER III  CONTROL" : "TIER III  SEARCHING");
			if (t3.unmapped_n) { q = put_s(q, "  ch "); put_u(q, t3.unmapped, 1, ' '); q = put_s(q + strlen(q), "?"); }
			SB_FIT(&f_small, 14, B_Y + 6, tt, C_ORANGE);
		} else
		{ int cs = rv.rx ? crypt_rx_state() : 0;
		  SB_FIT(&f_small, 14, B_Y + 6, cs == 2 ? "ENCRYPTED  (no key)" : cs == 1 ? "IN CALL  (decrypting)" : rv.rx ? "IN CALL" : crypt_tx_on() ? "TX ENCRYPTED" : radio_roam_kept() ? "TALK GROUP  (roaming)" :
			   radio_dst_active() ? (radio_dst_group() ? "TALK GROUP  (Contacts)" : "PRIVATE CALL  (Contacts)") :
			   radio_dst_group() ? "TALK GROUP" : "PRIVATE CALL",	// 1.7: two words, as everywhere on the radio (PR #151: a contact in use)
			   cs == 2 ? C_RED : rv.rx ? C_GREEN : C_DIM); }
		p = put_s(t, (rv.rx ? rv.group : radio_dst_group()) ? "TG " : "Private "); p = put_u(p, rv.tg, 1, ' ');
		const char *nm = tg_name(rv.tg);
		if (nm) { p = put_s(p, "  "); put_s(p, nm); }
		SB_FIT(&f_med, 14, B_Y + 24, t, C_CYAN);
		if (rv.rx && dmr_call.emergency) { p = put_s(t, "EMERGENCY  "); put_u(p, rv.src, 1, ' '); }
		else if (rv.rx && dmr_call.alias[0] && !iddb_has(rv.src)) { p = put_s(t, dmr_call.alias); const dmr_pos_t *ps = dmr_pos_of(rv.src); if (ps) { char w[80]; char *q = put_caller(w, rv.src, 1); (void)q; char *d = w; while (*d && !(d[0] == ' ' && d[1] == ' ' && d[2] >= '0' && d[2] <= '9')) d++; if (*d) put_s(p, d); } }
		else if (rv.rx && rv.src) { p = put_s(t, "From "); put_caller(p, rv.src, 1); }
		else if (!codec_ready()) put_s(t, "No voice codec installed");
		else { uint32_t me = radio_dmr_id_now(); p = put_s(t, "My ID "); if (me) put_u(p, me, 1, ' '); else put_s(p, "not set"); }
		SB_FIT(&f_small, 14, B_Y + 46, t, rv.rx && dmr_call.emergency ? C_RED : rv.rx ? C_TEXT : C_DIM);
	} else {
		// the side not on the receiver: while dual watch has the other side on it, the side it will come back to; its
		// mode and what it listens for (tone or code; DMR colour code, slot, talk group)
		int heard = rv.dual == 2 || (pttb_hold && rv.tx && radio_on_b()), b = side_b_now() ^ heard;	// (b: this card is side A)
		// 1.8 (PR #246; Zone name on): the other side's zone (or VFO) where "SIDE B" was, and its letter in the corner
		const char *oz = zone_card && saved.x[140] == 0xB1 ? (saved.x[141] ? "VFO" : zone_name(saved.x[142])) : 0;
		color_t lc = heard ? C_ORANGE : rv.dual ? C_TEAL : C_DIM;
		{ char lb[80], *q = lb;
		  if (oz) {
			strncpy(lb, oz, 24); lb[24] = 0; q = lb + strlen(lb);
			put_s(q, heard ? "  (back after)" : rv.dual ? "  (dual watch)" : "  (* swaps)");	// (shorter: the zone takes room)
			fit_item(&it[ni], bf[ni], &f_small, 14, B_Y + 6, lb, lc, 190); ni++;
		  } else {
			q = put_s(q, b ? "SIDE A" : "SIDE B");
			put_s(q, heard ? "  (back after)" : rv.dual ? "  (dual watch on)" : "  (* swaps)");
			SB_FIT(&f_small, 14, B_Y + 6, lb, lc);
		  } }
		p = put_freq(t, rv.b_hz, 3); p = put_s(p, "  "); put_s(p, rv.b_name);
		SB_FIT(&f_med, 14, B_Y + 24, t, C_TEXT);
		p = put_s(t, mode_name(rv.b_mode));
		if (rv.b_mode == 1) { p = put_s(p, "  CC"); p = put_u(p, rv.b_cc, 1, ' '); p = put_s(p, " TS"); p = put_u(p, rv.b_ts, 1, ' '); p = put_s(p, " TG "); put_u(p, rv.b_tg, 1, ' '); }
		else if (rv.b_tone && (rv.b_mode == 0 || rv.b_mode == 10)) { p = put_s(p, rv.b_tone & 0x8000 ? "  code " : "  tone "); put_tone(p, rv.b_tone); }
		SB_FIT(&f_small, 14, B_Y + 46, t, mode_color(rv.b_mode));
		if (oz) { const char *sd = side_letter(!heard); it[ni++] = (gfx_item_t){ &f_small, (int16_t)(205 - gfx_text_w(&f_small, sd)), B_Y + 6, C_DIM, sd }; }
	}
	gfx_text_panel(13, B_Y + 5, 194, 60, C_CARD, it, ni);
#undef SB_FIT
}

void home_gps(void)		// the small card at the bottom: GPS and battery
{
	char t[80], b[24], *p = b;
	if (home_full) gfx_round(CARD_X, G_Y, CARD_W, 32, 12, C_CARD, C_BG);
	gfx_icon(14, G_Y + 6, icons_small[IC_GPS], ICON_SMALL, gps.fix ? C_GREEN : C_DIM, C_CARD);
	// the battery on the right first; the GPS words get the room that is left (shorter words if they don't fit)
	if (rv.battery_mv) { p = put_fix(p, rv.battery_mv / 10, 2); p = put_s(p, " V  "); p = put_u(p, rv.battery, 1, ' '); put_s(p, "%"); }
	else put_s(p, "--");
	int room = 206 - gfx_text_w(&f_small, b) - 10 - 40;
	p = t;
	if (!ui_gps_on()) put_s(p, "GPS off");
	else if (gps.fix) { p = put_u(p, gps.used, 1, ' '); put_s(p, " sats, fix"); if (gfx_text_w(&f_small, t) > room) { p = put_u(t, gps.used, 1, ' '); put_s(p, " sats"); } }
	else if (gps.sentences) { p = put_s(t, "No fix, "); p = put_u(p, gps.in_view, 1, ' '); put_s(p, " sats"); if (gfx_text_w(&f_small, t) > room) put_s(t, "No fix"); }
	else { put_s(p, "GPS starting"); if (gfx_text_w(&f_small, t) > room) put_s(t, "GPS..."); }
	gfx_item_t it[2] = { { &f_small, 40, G_Y + 7, gps.fix ? C_TEXT : C_DIM, t }, { &f_small, (int16_t)(206 - gfx_text_w(&f_small, b)), G_Y + 7, !rv.battery_mv || rv.battery > 20 ? C_DIM : C_RED, b } };
	gfx_text_panel(36, G_Y + 7, 171, 19, C_CARD, it, 2);	// in one go: the card is not cleared each second (issue #74)
}

void home_render(const ui_home_entry_t *entry)
{
	home_ent = entry; home_typing = entry->channel[0] || entry->frequency[0];
	gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG);
	status_bar();
	gfx_round2(CARD_X, HOME_Y, CARD_W, CARD_H, 16, C_CARD, C_BG, C_BG);
	home_full = 1;
	home_name(); home_draw_frequency(entry); home_pills(); home_meter(); home_info();
	home_side_b();
	home_gps();
	home_full = 0;
}


void home_update_mic(int visible)	// 10 times a second
{
	if (pk_lv > rv.level && (pk_ms += 100) >= 2000) { pk_lv = 0; if (visible) home_meter(); }	// (PR #218) the peak let go
	int m = mic_seg_now();
	if (m != mic_seg) {
		mic_seg = m;
		if (visible) home_meter();
	}
}

void home_tetra_refresh(void)			// what the lower card says about TETRA changed
{
	static uint32_t sig;
	tetra_view_t v; int on = tetra_view(&v);
	uint32_t s = v.ssi ^ v.party << 5 ^ v.last_ssi << 9 ^ (uint32_t)v.playing << 31 ^ (uint32_t)v.enc << 30 ^ (uint32_t)v.cell << 29 ^ (uint32_t)v.individual << 28 ^ (uint32_t)v.held << 27 ^ (uint32_t)v.mnc << 11 ^ (uint32_t)v.state << 1 ^ (uint32_t)on ^ (uint32_t)v.direct << 26 ^ v.hz;
	if (s != sig) { sig = s; home_side_b(); home_info(); }
}
void home_digital_refresh(int visible)
{
	uint32_t gmu = visible && rv.rx && voice_gated() ? (uint32_t)radio_gate_why() << 29 : 0;	// 1.7 test2: muted or playing redraws the card
	if (visible && rv.mode == 6) {
		static uint32_t ysig;
		uint32_t s = ysf.ids ^ (rv.rx ? 0x80000000u : 0) ^ ((uint32_t)ysf.dt << 24) ^ ((uint32_t)ysf.dgid << 16) ^ gmu;
		if (s != ysig) { ysig = s; home_side_b(); home_info(); }
	}
	if (visible && (rv.mode == 3 || rv.mode == 4)) {
		static uint32_t nsig;
		uint32_t s = nxdn.src ^ ((uint32_t)nxdn.dst << 16) ^ nxdn.ids ^ (rv.rx ? 0x80000000u : 0) ^ ((uint32_t)nxdn.ran << 24) ^ gmu;
		if (s != nsig) { nsig = s; home_side_b(); }
	}
	if (visible && (rv.mode == 5 || rv.mode == 7 || rv.mode == 8)) {	// dPMR, M17, D-STAR
		static uint32_t osig;
		uint32_t h = 5381;
		const char *ss = rv.mode == 7 ? m17.src : rv.mode == 8 ? dstar.my : "";
		for (; *ss; ss++) h = h * 33 + (uint8_t)*ss;
		if (rv.mode == 8) for (ss = dstar.text; *ss; ss++) h = h * 33 + (uint8_t)*ss;
		uint32_t s2 = h ^ (rv.rx ? 0x80000000u : 0) ^ (rv.mode == 5 ? dpmr.id ^ dpmr.to << 8 ^ (uint32_t)(uint8_t)dpmr.cc << 20 : 0) ^ (rv.mode == 7 ? (uint32_t)m17.can << 24 : 0) ^ (uint32_t)rv.mode << 28 ^ gmu;
		if (s2 != osig) { osig = s2; home_side_b(); }
	}
	if (visible && rv.mode == 2) {
		static uint32_t sig;
		uint32_t s = p25.tg ^ (p25.src << 3) ^ ((uint32_t)p25.nac << 20) ^ ((uint32_t)p25.alg << 12) ^ ((uint32_t)p25.prot << 9) ^ (rv.rx ? 0x80000000u : 0) ^ p25.lc_ok ^ gmu;
		if (s != sig) { sig = s; home_side_b(); }
	}
}
