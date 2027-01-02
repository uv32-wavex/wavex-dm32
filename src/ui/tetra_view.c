// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 PD2EMC
// TETRA (Digital list): the networks on the air. A band is measured, its strong carriers are tried, and every cell
// found is listed: frequency, network (country and network code), level, and whether it has encryption. OK stays on
// one and shows its calls: the talkgroup, who talks, and the talkgroups heard, which can be marked to hear only those.
// * there: the cell in detail, and * again: the text and status messages heard. Digits type a frequency; # after them, or 0 on the calls, is direct mode: radios that
// talk to each other without a network, on the same page. P1 on the calls saves it as a channel, and on the list every
// cell found at once, in a zone for each band. It opens on the last
// cell heard, or on the TETRA channel the radio is on. Receive only; encrypted calls
// stay silent, and clear ones play when the speech tables are in the image (tetra_radio.h)
#include "support_tools.h"
#include "board.h"
#include "chans.h"
#include "channel_views.h"
#include "chmode.h"
#include "chrome.h"
#include "draw.h"
#include "fonts.h"
#include "format.h"
#include "mini.h"
#include "radio.h"
#include "overlay.h"
#include "route.h"
#include "settings.h"
#include "tetra_radio.h"
#include "ui.h"

#define ROWS	5
#define ROW_Y	92
#define ROW_H	38
#define LINES	9			// the detail page's
#define LINE_Y	122
#define LINE_H	17
#define GROUPS	5			// the calls page's talkgroups
#define GROUP_Y	170
#define GROUP_H	22
#define MSG_ROWS 3			// the messages page's
#define MSG_Y	56
#define MSG_H	74
#define TETRA_LO 380000000u		// what can be typed
#define TETRA_HI 470000000u

enum { LIST, CALLS, DETAIL, MSGS };
static uint8_t detail, failed, typing;	// detail: the page
static uint8_t ask;			// on the list: P1's question is up
static char typed[10];
static uint32_t chosen;			// listened to since OK, a typed frequency or 0; 0: kept already
// The bands in the order # goes through them (tetra_bands[] has halves of some too)
static const uint8_t order[8] = { 7, 2, 3, 4, 10, 8, 9, 5 };

// What is kept over power-off, in the 8 bytes of the third point of WaveX 1.6 (waypts.c brought those over in 1.7):
// x[246] the band + 1, x[249] 0x7F, x[250..253] the last cell's frequency. The 0x7F makes it no valid latitude
#define KEEP 246
static int kept(void) { return saved.x[KEEP + 3] == 0x7F; }
static uint32_t kept_hz(void)
{
	uint32_t hz = 0;
	if (kept()) memcpy(&hz, &saved.x[KEEP + 4], 4);
	return hz >= TETRA_LO && hz <= TETRA_HI ? hz : 0;
}
static void keep(uint32_t hz)			// hz 0: only the band
{
	uint8_t b[8] = { (uint8_t)(tetra_band() + 1), kept() ? saved.x[KEEP + 1] : 0, kept() ? saved.x[KEEP + 2] : 0, 0x7F };
	if (!hz) hz = kept_hz();
	memcpy(b + 4, &hz, 4);
	if (memcmp(b, &saved.x[KEEP], 8)) { memcpy(&saved.x[KEEP], b, 8); settings_dirty(); }
}
static uint32_t group;				// the talkgroup selected on the calls page
static int8_t gtop, gsel, groups_n;
static uint8_t slow;
static int8_t mtop, news;			// the messages page's first row; the new ones the footer says (-1: draw it)
// Direct mode in x[247..248] of the block above: its last frequency in steps of 6.25 kHz from 380 MHz, plus one (0 none),
// and 0x8000 when TETRA was last in direct mode
#define KEEPD 247
static uint32_t direct_kept(void) { return kept() ? (uint32_t)saved.x[KEEPD] | (uint32_t)saved.x[KEEPD + 1] << 8 : 0; }
static uint32_t direct_hz(void)
{
	uint32_t n = direct_kept() & 0x7FFFu, hz = TETRA_LO + (n - 1u) * 6250u;
	return n && hz <= TETRA_HI ? hz : 0;
}
static void keep_direct(uint32_t hz)		// hz 0: a network again
{
	uint32_t n = hz ? ((hz - TETRA_LO + 3125u) / 6250u + 1u) | 0x8000u : direct_kept() & 0x7FFFu;
	if (!kept()) { if (!hz) return; keep(0); }
	if (n == direct_kept()) return;
	saved.x[KEEPD] = (uint8_t)n; saved.x[KEEPD + 1] = (uint8_t)(n >> 8);
	settings_dirty();
}
static int8_t sel, top, shown_n;
static uint32_t since;

static char *put_dbm(char *p, int d) { if (d < 0) { *p++ = '-'; d = -d; } p = put_u(p, (uint32_t)d, 1, ' '); return put_s(p, " dBm"); }
static char *put_net(char *p, int mcc, int mnc) { p = put_u(p, (uint32_t)mcc, 3, '0'); *p++ = '-'; return put_u(p, (uint32_t)mnc, 1, ' '); }
static char *put_band(char *p)
{
	const tetra_band_t *b = &tetra_bands[tetra_band()];
	p = put_u(p, b->lo_hz / 1000000u, 1, ' '); *p++ = '-';
	p = put_u(p, b->hi_hz / 1000000u, 1, ' ');
	return put_s(p, " MHz");
}
static void centre(const font_t *f, int y, int h, const char *s, color_t fg, color_t bg)	// in a card's width, painted once
{
	gfx_text_box(f, CARD_X + 6, y, CARD_W - 12, h, (CARD_W - 12 - gfx_text_w(f, s)) / 2, 0, s, fg, bg);
}

static void row_draw(int i)			// one cell: two lines
{
	char t[48], *p;
	tetra_scan_cell_t c;
	int y = ROW_Y + (i - top) * ROW_H, on = i == sel;
	if (!tetra_found(i, &c)) { gfx_fill(0, y, SAFE_W, ROW_H, C_BG); return; }
	color_t bg = on ? C_SELBG : C_CARD, fg = on ? C_SELTX : C_TEXT, dim = on && SEL_ON ? C_SELTX : C_DIM;
	gfx_round(CARD_X, y, CARD_W, ROW_H - 3, 8, bg, C_BG);
	put_freq(t, c.hz, 4);
	gfx_text(&f_small, CARD_X + 8, y + 2, t, fg, bg);
	put_net(t, c.mcc, c.mnc);
	gfx_text_r(&f_small, CARD_X + CARD_W - 8, y + 2, t, fg, bg);
	p = put_dbm(t, c.dbm); if (c.sysinfo) { p = put_s(p, "  LA "); put_u(p, c.la, 1, ' '); }
	gfx_text(&f_tiny, CARD_X + 8, y + 19, t, dim, bg);
	gfx_text_r(&f_tiny, CARD_X + CARD_W - 8, y + 19, !c.sysinfo ? "not known" : c.air_enc ? "encryption" : "clear", on && SEL_ON ? C_SELTX : !c.sysinfo ? C_DIM : c.air_enc ? C_ORANGE : C_GREEN, bg);
}
static void rows_draw(void)
{
	int n = 0; tetra_scan_cell_t c;
	while (tetra_found(n, &c)) n++;
	shown_n = (int8_t)n;
	if (sel >= n) sel = (int8_t)(n ? n - 1 : 0);
	if (sel < top) top = sel;
	if (sel >= top + ROWS) top = (int8_t)(sel - ROWS + 1);
	for (int i = 0; i < ROWS; i++) row_draw(top + i);
	scroll_bar(ROW_Y, ROWS * ROW_H - 3, top, ROWS, n);
}
static void list_head(void)			// what the search does now
{
	char t[48], *p;
	tetra_view_t v; tetra_view(&v);
	int pc = v.scan_percent;
	if (v.scan == TETRA_SCAN_LEVELS) { p = put_s(t, "Measuring  "); p = put_u(p, (uint32_t)pc, 1, ' '); put_s(p, " %"); }
	else if (v.scan == TETRA_SCAN_TRYING) { p = put_s(t, "Trying "); p = put_freq(p, v.hz, 4); p = put_s(p, "  "); p = put_u(p, (uint32_t)pc, 1, ' '); put_s(p, " %"); }
	else if (v.scan == TETRA_SCAN_DONE) { if (shown_n) { p = put_u(t, (uint32_t)shown_n, 1, ' '); put_s(p, shown_n == 1 ? " cell found" : " cells found"); } else put_s(t, "No cell found"); }
	else put_s(t, shown_n ? "Search stopped" : "*: search this band");
	centre(&f_small, 56, 18, t, C_TEXT, C_BG);
	int w = v.scan == TETRA_SCAN_LEVELS || v.scan == TETRA_SCAN_TRYING ? CARD_W * pc / 100 : 0;
	gfx_fill(CARD_X, 80, w, 4, C_BLUE);
	gfx_fill(CARD_X + w, 80, CARD_W - w, 4, C_CARD);
}

static char *put_ago(char *p, uint32_t ms)	// "now", "12 s", "3 min", "2 h"
{
	uint32_t t = ms / 1000u;
	if (t < 3) return put_s(p, "now");
	if (t < 100) return put_s(put_u(p, t, 1, ' '), " s");
	if (t < 6000) return put_s(put_u(p, t / 60u, 1, ' '), " min");
	return put_s(put_u(p, t / 3600u, 1, ' '), " h");
}
static void two(const font_t *f, int y, int h, const char *l, color_t lc, const char *r, color_t rc, color_t bg)	// left and right, painted once
{
	gfx_item_t it[2] = { { f, CARD_X + 8, (int16_t)y, lc, l }, { f, (int16_t)(CARD_X + CARD_W - 8 - gfx_text_w(f, r)), (int16_t)y, rc, r } };
	gfx_text_panel(CARD_X + 6, y, CARD_W - 12, h, bg, it, 2);
}
static void call_draw(void)			// the cell in two lines, then the call
{
	char t[48], r[24], *p;
	tetra_view_t v; tetra_view(&v);
	uint32_t now = millis();
	color_t c = C_DIM;
	if (v.cell) put_net(t, v.mcc, v.mnc); else put_s(t, v.direct ? "Direct mode" : v.state == TETRA_LOST ? "No TETRA here" : "Listening...");
	put_freq(r, v.hz, 4);
	two(&f_small, 58, 20, t, v.cell ? C_GREEN : C_DIM, r, C_TEXT, C_CARD);
	p = put_dbm(t, v.rssi_dbm);
	if (v.quality != 0xFF) { p = put_s(p, "  "); p = put_u(p, v.quality, 1, ' '); put_s(p, " %"); }
	r[0] = 0;
	if (!v.voice) put_s(r, "no sound");
	else if (v.direct && v.comm && v.calls) put_u(put_s(r, v.comm == 1 ? "repeater " : "gateway "), v.relay, 1, ' ');
	two(&f_tiny, 79, 16, t, C_DIM, r, v.voice ? C_DIM : C_ORANGE, C_CARD);
	t[0] = 0;
	if (v.direct && v.enc && !v.ssi && !v.individual) put_s(t, "Hidden call");	// (its addresses are encrypted too)
	else if (v.individual) put_s(t, "Private call");
	else if (v.ssi) { p = put_s(t, "TG "); put_u(p, v.ssi, 1, ' '); }
	else put_s(t, v.cell || v.direct ? "No call" : "-");
	if (v.playing) c = C_GREEN;
	else if (v.enc) c = C_ORANGE;
	else if (v.ssi || v.individual) c = C_TEXT;
	const font_t *f = gfx_text_w(&f_big, t) <= CARD_W - 16 ? &f_big : &f_med;
	centre(f, 98, 34, t, c, C_CARD);
	p = t; t[0] = 0;
	if (v.playing) {
		if (v.party) { p = put_u(p, v.party, 1, ' '); p = put_s(p, " talks  "); }
		uint32_t s = (now - v.call_ms) / 1000u;
		p = put_u(p, s / 60u, 1, ' '); *p++ = ':'; put_u(p, s % 60u, 2, '0');
	}
	else if (v.enc) put_s(p, "Encrypted: silent");
	else if (v.asked) { p = put_s(p, "Gateway, from "); put_u(p, v.party, 1, ' '); }
	else if (v.network) put_s(p, "A network, 0: hear it");
	else if (v.individual) put_s(p, "Not played");
	else if (v.data && v.ssi) put_s(p, "Data: no voice");
	else if (v.held && v.ssi) put_s(p, "Nobody talks now");
	else if (v.ssi) put_s(p, "Not marked: silent");
	else if (v.last_ssi) { p = put_s(p, "Last: TG "); p = put_u(p, v.last_ssi, 1, ' '); p = put_s(p, ", "); p = put_ago(p, now - v.last_ms); }
	centre(gfx_text_w(&f_small, t) <= CARD_W - 16 ? &f_small : &f_tiny, 132, 18, t, v.playing ? C_TEXT : C_DIM, C_CARD);
}
static int is_direct(void) { tetra_view_t v; return tetra_view(&v) && v.direct; }
static void group_draw(int i)
{
	char t[24], r[32], *p = r;
	tetra_heard_t g;
	int y = GROUP_Y + (i - gtop) * GROUP_H;
	if (!tetra_group(i, &g)) { gfx_fill(0, y, SAFE_W, GROUP_H, C_BG); return; }
	int on = i == gsel;
	color_t bg = on ? C_SELBG : C_BG, dim = on && SEL_ON ? C_SELTX : C_DIM;
	put_u(t, g.ssi, 1, ' ');
	if (!g.heard) put_s(p, "not heard yet");
	else {
		if (g.enc) p = put_s(p, "encrypted  ");
		else if (g.party) { p = put_u(p, g.party, 1, ' '); p = put_s(p, "  "); }
		put_ago(p, millis() - g.ms);
		if (CARD_X + 24 + gfx_text_w(&f_small, t) + 8 + gfx_text_w(&f_tiny, r) > CARD_X + CARD_W - 8) put_ago(r, millis() - g.ms);	// (long numbers: only when)
	}
	gfx_item_t it[3] = { { &f_small, CARD_X + 24, (int16_t)(y + 1), on ? C_SELTX : C_TEXT, t },
		{ &f_tiny, (int16_t)(CARD_X + CARD_W - 8 - gfx_text_w(&f_tiny, r)), (int16_t)(y + 4), g.enc && !(on && SEL_ON) ? C_ORANGE : dim, r },
		{ &f_small, CARD_X + 8, (int16_t)(y + 2), on && SEL_ON ? C_SELTX : C_GREEN, "*" } };
	gfx_text_panel(CARD_X, y, CARD_W, GROUP_H, bg, it, g.mark ? 3 : 2);
}
static void calls_foot(void)			// the keys, or that a message came
{
	char t[48], *p;
	int n = tetra_msgs_new();
	if (n == news) return;
	news = (int8_t)n;
	p = put_u(t, (uint32_t)n, 1, ' '); put_s(p, n == 1 ? " new message:  * twice" : " new messages:  * twice");
	const char *s = n ? t : "OK: mark   #: all   *: more   P1: save";
	gfx_text_box(&f_tiny, 0, 283, SAFE_W, 15, (SAFE_W - gfx_text_w(&f_tiny, s)) / 2, 0, s, n ? C_GREEN : C_DIM, C_BG);
}
static char *put_ssi(char *p, uint32_t ssi, const char *none) { return ssi == 0xFFFFFFu ? put_s(p, "all") : ssi ? put_u(p, ssi, 1, ' ') : put_s(p, none); }
static void msgs_draw(void)
{
	int n = tetra_msgs();
	if (mtop > n - MSG_ROWS) mtop = (int8_t)(n > MSG_ROWS ? n - MSG_ROWS : 0);
	if (!n) {
		gfx_fill(0, MSG_Y, SAFE_W, MSG_ROWS * MSG_H, C_BG);
		gfx_text_c(&f_small, SAFE_W / 2, 130, "No messages yet", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 154, "Texts and statuses sent in clear", C_DIM, C_BG);
		return;
	}
	for (int i = 0; i < MSG_ROWS; i++) {
		const tetra_msg_t *m = tetra_msg(mtop + i);
		int y = MSG_Y + i * MSG_H, k = 2;
		char h[32], ago[12], st[32], ln[3][52], *p;
		if (!m) { gfx_fill(0, y, SAFE_W, MSG_H, C_BG); continue; }
		p = put_ssi(h, m->from, "?"); p = put_s(p, " to "); put_ssi(p, m->to, "outside");
		put_ago(ago, millis() - m->ms);
		gfx_item_t it[5] = { { &f_tiny, CARD_X + 10, (int16_t)(y + 4), C_GREEN, h },
			{ &f_tiny, (int16_t)(CARD_X + CARD_W - 10 - gfx_text_w(&f_tiny, ago)), (int16_t)(y + 4), C_DIM, ago } };
		if (m->kind == TETRA_SDS_STATUS) {	// 0 is the only one the standard gives a meaning
			if (!m->status) put_s(st, "EMERGENCY (status 0)"); else put_u(put_s(st, "Status "), m->status, 1, ' ');
			it[k++] = (gfx_item_t){ &f_small, CARD_X + 10, (int16_t)(y + 26), m->status ? C_TEXT : C_ORANGE, st };
		} else if (gfx_text_w(&f_small, m->text) <= CARD_W - 20) it[k++] = (gfx_item_t){ &f_small, CARD_X + 10, (int16_t)(y + 26), C_TEXT, m->text };
		else {
			int lines = text_wrap(m->text, ln);
			for (int l = 0; l < lines; l++) it[k++] = (gfx_item_t){ &f_tiny, CARD_X + 10, (int16_t)(y + 21 + 15 * l), C_TEXT, ln[l] };
		}
		gfx_text_round(CARD_X, y, CARD_W, MSG_H - 4, 10, C_CARD, C_BG, it, k);
	}
	scroll_bar(MSG_Y, MSG_ROWS * MSG_H - 4, mtop, MSG_ROWS, n);
	if (!mtop) tetra_msgs_read();		// (one that comes while you read older ones stays new)
}
static void groups_draw(void)
{
	char t[32];
	int n = 0; tetra_heard_t g;
	gsel = 0;
	while (tetra_group(n, &g)) { if (g.ssi == group) gsel = (int8_t)n; n++; }	// the list moves, the choice stays on its talkgroup
	groups_n = (int8_t)n;
	if (gsel < gtop) gtop = gsel;
	if (gsel >= gtop + GROUPS) gtop = (int8_t)(gsel - GROUPS + 1);
	if (gtop > 0 && gtop + GROUPS > n) gtop = (int8_t)(n > GROUPS ? n - GROUPS : 0);
	put_s(put_u(t, (uint32_t)n, 1, ' '), n == 1 ? " talkgroup" : " talkgroups");
	two(&f_tiny, 153, 15, n ? t : "No talkgroups yet", C_DIM, tetra_only(-1) ? "only marked *" : "hearing all", tetra_only(-1) ? C_GREEN : C_DIM, C_BG);
	for (int i = 0; i < GROUPS; i++) group_draw(gtop + i);
	scroll_bar(GROUP_Y, GROUPS * GROUP_H, gtop, GROUPS, n);
	calls_foot();
	if (!n) gfx_text_c(&f_tiny, SAFE_W / 2, GROUP_Y + 40, is_direct() ? "0: back to the network" : "0: direct mode (no network)", C_DIM, C_BG);
}

static void detail_line(int i, const char *name, const char *value, color_t c)
{
	int y = LINE_Y + i * LINE_H;
	gfx_text_box(&f_tiny, CARD_X + 8, y, 84, LINE_H, 0, 1, name, C_DIM, C_CARD);
	int w = CARD_W - 16 - 84;
	gfx_text_box(&f_tiny, CARD_X + 92, y, w, LINE_H, w - gfx_text_w(&f_tiny, value), 1, value, c, C_CARD);
}
static void line_level(const tetra_view_t *v)		// the first two lines, the same in both modes
{
	char t[24], *p;
	put_dbm(t, v->rssi_dbm); detail_line(0, "Signal", t, C_TEXT);
	if (v->quality == 0xFF) put_s(t, "-"); else { p = put_u(t, v->quality, 1, ' '); put_s(p, " %"); }
	detail_line(1, "Quality", t, v->quality == 0xFF ? C_DIM : v->quality >= 80 ? C_GREEN : C_ORANGE);
}
static void line_offset(int hz)
{
	char t[24], *p = t;
	if (hz < 0) { *p++ = '-'; hz = -hz; }
	p = put_u(p, (uint32_t)hz, 1, ' '); put_s(p, " Hz");
	detail_line(6, "Offset", t, C_TEXT);
}
static void line_decoder(const tetra_view_t *v)		// and the last two
{
	char t[48], *p;
	p = put_u(t, (uint32_t)tetra_load(), 1, ' '); p = put_s(p, " %, lost "); p = put_u(p, tetra_lost(), 1, ' '); if (tetra_flip(0)) put_s(p, ", flip");
	detail_line(7, "Decoder", t, C_DIM);
	int rate = tetra_tone_rate();
	if (rate) put_s(put_u(t, (uint32_t)rate, 1, ' '), " a second"); else if (v->voice) put_s(put_u(t, tetra_heard(), 1, ' '), " frames"); else put_s(t, "no speech tables");
	detail_line(8, "Sound", t, rate && (rate < 7800 || rate > 8200) ? C_ORANGE : C_DIM);
}
static void direct_draw(const tetra_view_t *v)
{
	char t[32], *p;
	uint32_t n, good, bad;
	tetra_bursts(&n, &good, &bad);
	line_level(v);
	detail_line(2, "Encryption", v->enc ? "yes" : v->calls ? "no" : "-", v->enc ? C_ORANGE : v->calls ? C_GREEN : C_DIM);
	p = put_s(t, !v->comm ? "none" : v->comm == 1 ? "repeater " : "gateway "); if (v->comm) put_u(p, v->relay, 1, ' ');
	detail_line(3, "Through", t, C_TEXT);
	put_u(t, n, 1, ' '); detail_line(4, "Bursts", t, C_TEXT);
	p = put_u(t, good, 1, ' '); p = put_s(p, " good, "); p = put_u(p, bad, 1, ' '); put_s(p, " bad");
	detail_line(5, "Blocks", t, C_TEXT);
	line_offset(v->off_hz);
	line_decoder(v);
}
static void detail_draw(void)
{
	char t[48], *p;
	tetra_view_t v; tetra_view(&v);
	if (v.cell) put_net(t, v.mcc, v.mnc); else put_s(t, v.direct ? "Direct mode" : v.state == TETRA_LOST ? "No TETRA here" : "Listening...");
	centre(v.cell ? &f_big : &f_med, 60, 34, t, v.cell ? C_GREEN : C_DIM, C_CARD);
	p = put_freq(t, v.hz, 4); put_s(p, " MHz");
	centre(&f_small, 98, 20, t, C_TEXT, C_CARD);
	if (v.direct) { direct_draw(&v); return; }
	line_level(&v);
	detail_line(2, "Encryption", !v.sysinfo ? "not known" : v.air_enc ? "yes" : "no", !v.sysinfo ? C_DIM : v.air_enc ? C_ORANGE : C_GREEN);
	if (v.sysinfo) p = put_u(t, v.la, 1, ' '); else p = put_s(t, "-");
	p = put_s(p, ", "); if (v.cell) put_u(p, v.cc, 1, ' '); else put_s(p, "-");
	detail_line(3, "Area, colour", t, C_TEXT);
	uint32_t signals, data;
	tetra_signals(&signals, &data);
	p = put_u(t, signals, 1, ' '); p = put_s(p, ", "); p = put_u(p, data, 1, ' '); put_s(p, " data");
	detail_line(4, "Signaling", t, C_TEXT);
	if (v.sysinfo) put_freq(t, v.main_hz, 4); else put_s(t, "-");
	detail_line(5, "Main carrier", t, C_TEXT);
	line_offset(v.off_hz);
	line_decoder(&v);
}

static int has_dot(void) { for (int i = 0; typed[i]; i++) if (typed[i] == '.') return 1; return 0; }
static void typing_draw(int full)
{
	char t[16]; int dot = has_dot(), n = 0;
	if (full) {
		app_title("TETRA frequency");
		gfx_round(CARD_X, 90, CARD_W, 90, 14, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 152, "380 to 470 MHz", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "OK: network    #: direct mode", C_DIM, C_BG);
	}
	for (int i = 0; typed[i]; i++) { if (i == 3 && !dot) t[n++] = '.'; t[n++] = typed[i]; }	// (three digits of MHz)
	t[n] = 0;
	centre(&f_big, 108, 34, t, C_TEXT, C_CARD);
}
static int clear_cells(void)		// those without encryption
{
	tetra_scan_cell_t c; int n = 0;
	for (int i = 0; tetra_found(i, &c); i++) n += c.sysinfo && !c.air_enc;
	return n;
}
static void list_keys(void)		// the two lines under the list: the keys, or P1's question
{
	char t[48], *p;
	if (ask) {
		p = put_s(t, "Save "); p = put_u(p, (uint32_t)shown_n, 1, ' '); put_s(p, shown_n == 1 ? " cell as a channel?" : " cells as channels?");
		centre(&f_tiny, 281, 13, t, C_ORANGE, C_BG);
		p = put_s(t, "OK: all   #: "); p = put_u(p, (uint32_t)clear_cells(), 1, ' '); put_s(p, " clear   Back: no");
		centre(&f_tiny, 294, 13, t, C_ORANGE, C_BG);
		return;
	}
	centre(&f_tiny, 281, 13, "*: again   #: band   0: this channel", C_DIM, C_BG);
	centre(&f_tiny, 294, 13, "P1: save all   Or type a frequency", C_DIM, C_BG);
}
static void page_draw(void)
{
	char t[32], *p;
	if (failed) {
		app_title("TETRA");
		empty_card_at(110, 0, C_ORANGE, "Can't start", "The receiver is busy", "or not as expected");
		return;
	}
	if (typing) { typing_draw(1); return; }
	if (detail == CALLS) {
		app_title(is_direct() ? "TETRA direct" : "TETRA calls");
		gfx_round(CARD_X, 54, CARD_W, 98, 14, C_CARD, C_BG);
		news = -1;
		call_draw(); groups_draw();
		return;
	}
	if (detail == MSGS) {
		app_title("TETRA messages");
		gfx_text_c(&f_tiny, SAFE_W / 2, 284, tetra_msgs() ? "Up/Down   #: clear   Back or *: calls" : "Back or *: calls", C_DIM, C_BG);
		msgs_draw();
		return;
	}
	if (detail) {
		app_title(is_direct() ? "TETRA direct" : "TETRA cell");
		gfx_round(CARD_X, 54, CARD_W, LINE_Y + LINES * LINE_H + 4 - 54, 14, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "OK: tone   *: messages   Back: calls", C_DIM, C_BG);
		detail_draw();
		return;
	}
	p = put_s(t, "TETRA "); put_band(p);
	app_title(t);
	rows_draw();
	list_keys();
	list_head();
}

void tetra_draw(void) { page_draw(); }

static void find(void) { detail = typing = ask = 0; chosen = 0; sel = top = 0; tetra_find(); page_draw(); }
static void calls_page(void) { detail = CALLS; typing = 0; group = 0; gtop = 0; page_draw(); }
static void listen(uint32_t hz) { tetra_listen(hz); chosen = hz; keep_direct(0); calls_page(); }
static void listen_direct(uint32_t hz) { tetra_direct(hz); chosen = 0; keep_direct(hz); calls_page(); }
void tetra_open(void)			// (the screen is drawn by the caller)
{
	uint32_t hz = kept_hz();
	detail = typing = ask = 0; since = 0; sel = top = 0; chosen = 0; group = 0; gtop = 0;
	if (kept()) tetra_set_band(saved.x[KEEP] - 1);
	else {					// nothing kept yet: the band the channel is in, but not 70 cm (a DMR channel)
		uint32_t at = radio_tetra_vfo();
		for (unsigned i = 0; i < sizeof order; i++) {
			const tetra_band_t *b = &tetra_bands[order[i]];
			if (order[i] != 10 && at >= b->lo_hz && at < b->hi_hz) { tetra_set_band(order[i]); break; }
		}
	}
	int d;
	failed = !radio_tetra(1);
	if (failed) return;
	if (radio_tetra_channel(&hz, &d)) {	// on a TETRA channel: that one, going on as it was
		if (!tetra_stays(hz, d)) { if (d) tetra_direct(hz); else tetra_listen(hz); }
		detail = CALLS;
		return;
	}
	if (direct_kept() & 0x8000u && direct_hz()) { tetra_direct(direct_hz()); detail = CALLS; }
	else if (hz) { tetra_listen(hz); detail = CALLS; }
	else tetra_find();
}
void tetra_leave(void) { radio_tetra(0); }
int tetra_back(void)				// 1: a digit less, from the details to the calls, or from a cell to the list
{
	if (failed) return 0;
	if (typing) {
		size_t n = strlen(typed);
		if (n > 1) { typed[n - 1] = 0; typing_draw(0); } else { typing = 0; page_draw(); }
		return 1;
	}
	if (ask) { ask = 0; list_keys(); return 1; }
	if (!detail) return 0;
	detail = detail == CALLS ? LIST : CALLS; page_draw();
	return 1;
}

static void typing_key(int k)
{
	size_t n = strlen(typed);
	if (k >= K_0 && k <= K_9 && n < sizeof typed - 1) { typed[n] = (char)('0' + k - K_0); typed[n + 1] = 0; }
	else if (k == K_STAR && n < sizeof typed - 1 && !has_dot()) { typed[n] = '.'; typed[n + 1] = 0; }
	else if (k == K_OK || k == K_HASH) {
		uint32_t hz = ui_parse_mhz(typed);
		if (hz < TETRA_LO || hz > TETRA_HI) { ui_toast("TETRA: 380 to 470 MHz"); return; }
		if (k == K_OK) listen(hz); else listen_direct(hz);
		return;
	}
	typing_draw(0);
}
static void save_channel(void)		// what it listens to, in the channel editor: name and zone, then Back saves
{
	chan_t c;
	tetra_view_t v; tetra_view(&v);
	memset(&c, 0, sizeof c);
	c.rx = v.hz; c.digital = CHM_TETRA; c.cc = 1; c.ts = 1; c.group = 1;
	chm_set_tetra_direct(&c, v.direct);
	if (v.cell && !v.direct) put_net(c.name, v.mcc, v.mnc); else put_freq(put_s(c.name, v.direct ? "Direct " : "TETRA "), v.hz, 3);
	ched_new_tetra(&c);
}
// Every cell of the list as a channel (P1 there): each in the zone of its band, "6359 421.2125" (network code without the
// country, frequency: 14 letters at most). Those already in one of your zones are left out
static uint8_t pick[TETRA_SCAN_FOUND];		// the cells of one zone
static const chan_t *pick_get(int i)
{
	static chan_t c;
	tetra_scan_cell_t s;
	char t[24], *p;
	if (!tetra_found(pick[i], &s)) return 0;
	memset(&c, 0, sizeof c);
	c.rx = s.hz; c.digital = CHM_TETRA; c.cc = 1; c.ts = 1; c.group = 1;
	chm_set_tetra_direct(&c, 0);
	p = put_u(t, s.mnc, 1, ' '); *p++ = ' '; put_freq(p, s.hz, 4);
	t[14] = 0; strcpy(c.name, t);
	return &c;
}
static uint32_t cells_there(void)		// the cells that are a channel already, a bit each
{
	uint32_t is = 0;
	tetra_scan_cell_t s;
	for (int z = 0; z < chans_zones(); z++)
		for (int i = 0, n = chans_zone_len(z); i < n; i++) {
			const chan_t *c = chans_get(z, i);
			if (c->digital != CHM_TETRA || chm_tetra_direct(c)) continue;
			for (int k = 0; tetra_found(k, &s); k++) if (s.hz == c->rx) is |= 1u << k;
		}
	return is;
}
_Static_assert(TETRA_SCAN_FOUND <= 32, "a bit for each cell");
static void save_cells(int clear)		// clear: only those without encryption
{
	tetra_scan_cell_t s;
	char t[64], nm[20], zn[20], *p;
	uint32_t left = 0, there = cells_there();
	int had = 0, saved_n = 0, zones = 0, ok = 1;
	for (int k = 0; tetra_found(k, &s); k++) {
		if (clear && (!s.sysinfo || s.air_enc)) continue;
		if (there & 1u << k) had++; else left |= 1u << k;
	}
	while (left && ok) {			// a zone at a time: that of the first cell left
		int n = 0, done, z;
		nm[0] = 0;
		for (int k = 0; tetra_found(k, &s); k++) {
			if (!(left & 1u << k)) continue;
			tetra_zone_name(zn, s.hz);
			if (!nm[0]) strcpy(nm, zn);
			if (!strcmp(nm, zn)) { pick[n++] = (uint8_t)k; left &= ~(1u << k); }
		}
		if (!n) break;
		tetra_found(pick[0], &s);
		if ((z = tetra_zone(s.hz)) < 0) z = radio_new_zone(nm);
		if (z < 0) { ok = 0; break; }
		done = chans_append(z, pick_get, n);	// at once, when the zone is the last one; else one by one
		while (done < n && chans_add(z, -1, pick_get(done))) done++;
		saved_n += done; zones++;
		ok = done == n;
	}
	if (!ok) { p = put_s(t, "Only "); p = put_u(p, (uint32_t)saved_n, 1, ' '); put_s(p, " saved:\nno more room"); }
	else if (!saved_n) put_s(t, had ? "All saved already" : "No clear cells");
	else {
		p = put_u(t, (uint32_t)saved_n, 1, ' '); p = put_s(p, " saved");
		if (had) { p = put_s(p, ", "); p = put_u(p, (uint32_t)had, 1, ' '); p = put_s(p, " there already"); }
		p = put_s(p, "\n"); put_s(p, zones == 1 ? nm : "in the TETRA zones");
	}
	ui_toast(t);
}
static void ask_key(int k)			// (P1 itself does nothing: held, it repeats)
{
	if (k == K_P1) return;
	ask = 0; list_keys();
	if (k == K_OK || k == K_HASH) save_cells(k == K_HASH);
}
static void calls_key(int k)
{
	tetra_heard_t g;
	if (k == K_P1) { save_channel(); return; }
	if ((k == K_UP || k == K_DOWN) && groups_n) {
		if (tetra_group((gsel + (k == K_DOWN ? 1 : groups_n - 1)) % groups_n, &g)) group = g.ssi;
	}
	else if (k == K_OK && tetra_group(gsel, &g)) {
		group = g.ssi;
		if (!tetra_mark(g.ssi, !g.mark)) { ui_toast("16 talkgroups are marked:\nunmark one first"); return; }
		tetra_marks_keep();
	}
	else if (k == K_HASH) {
		if (!tetra_marks(0, 0)) { ui_toast("Mark a talkgroup first\n(OK in the list)"); return; }
		(void)tetra_only(!tetra_only(-1));
		tetra_marks_keep();
	}
	else return;
	call_draw(); groups_draw();
}
void tetra_key(int k)
{
	tetra_scan_cell_t c;
	if (failed) return;
	if (typing) { typing_key(k); return; }
	if (ask) { ask_key(k); return; }
	if (k >= K_1 && k <= K_9) { typed[0] = (char)('0' + k - K_0); typed[1] = 0; typing = 1; page_draw(); return; }
	if (k == K_0 && detail) {		// direct mode and back, each on its own last frequency
		tetra_view_t v; tetra_view(&v);
		if (!v.direct) listen_direct(direct_hz() ? direct_hz() : v.hz);
		else listen(v.network || !kept_hz() ? v.hz : kept_hz());
		return;
	}
	if (k == K_0) { listen(radio_tetra_vfo()); return; }
	if (k == K_STAR) {
		if (!detail) { find(); return; }
		detail = detail == CALLS ? DETAIL : detail == DETAIL ? MSGS : CALLS;
		mtop = 0;
		page_draw();
		return;
	}
	if (detail == MSGS) {
		if (k == K_DOWN && mtop < tetra_msgs() - MSG_ROWS) { mtop++; msgs_draw(); }
		else if (k == K_UP && mtop) { mtop--; msgs_draw(); }
		else if (k == K_HASH && tetra_msgs()) { tetra_msgs_clear(); page_draw(); }
		return;
	}
	if (detail == DETAIL) {
		if (k == K_HASH) { tetra_flip(1); detail_draw(); }	// a test, in the guide only
		else if (k == K_OK && !tetra_tone()) ui_toast("The speaker is in use");
		return;
	}
	if (detail) { calls_key(k); return; }
	if (k == K_P1) {
		tetra_view_t v; tetra_view(&v);
		if (v.scan == TETRA_SCAN_LEVELS || v.scan == TETRA_SCAN_TRYING) ui_toast("Still searching:\nP1 when it is done");
		else if (!shown_n) ui_toast("No cells to save");
		else { ask = 1; list_keys(); }
		return;
	}
	if ((k == K_UP || k == K_DOWN) && shown_n) {
		sel = (int8_t)((sel + (k == K_DOWN ? 1 : shown_n - 1)) % shown_n);
		rows_draw();
	}
	else if (k == K_OK && tetra_found(sel, &c)) listen(c.hz);
	else if (k == K_HASH) {
		unsigned i = 0;
		while (i < sizeof order && order[i] != tetra_band()) i++;
		tetra_set_band(order[(i + 1) % sizeof order]);
		keep(0);
		find();
	}
}

void tetra_tick(uint32_t ms)
{
	tetra_view_t v; tetra_scan_cell_t c;
	if (failed) return;
	if ((since += ms) < 250) return;
	since = 0;
	if (!tetra_view(&v)) { tetra_open(); page_draw(); return; }	// (the PC or an alert had the radio meanwhile)
	if (chosen && v.cell && !v.scan) { keep(chosen); chosen = 0; }	// a network is there: TETRA opens on it next time
	if (typing) return;
	if (detail == CALLS) { call_draw(); if (++slow >= 3) { slow = 0; groups_draw(); } return; }	// (the list at a calmer pace: the decoder needs the time)
	if (detail == MSGS) { if (++slow >= 8) { slow = 0; if (tetra_msgs_new() && !mtop) page_draw(); else msgs_draw(); } return; }
	if (detail) { detail_draw(); return; }
	if (tetra_found(shown_n, &c) || (shown_n && !tetra_found(shown_n - 1, &c))) rows_draw();
	list_head();
}
