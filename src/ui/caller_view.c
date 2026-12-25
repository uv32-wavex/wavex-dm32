// SPDX-License-Identifier: GPL-3.0-or-later
// The big caller screen (Settings > Display & sound > Big caller, Off to start): a DMR call heard on the home screen
// fills it with who is talking, in letters to read across the room. Top: the call's state and how long it has lasted.
// The caller: the callsign large (from the ID list, your contacts, or a talker alias that starts with one), the name,
// the country of the ID (and how far, when they sent a position), the ID. The signal: the home screen's S-meter, large,
// with its 2 s peak and the dBm. Bottom: the talk group, slot and colour code, and how many of this call's voice frames
// came in whole. Back home 3 s after the call, on PTT, or with any key (that call then stays there). Only from the
// home screen: an app or Settings in use is never covered. Each line is drawn in one go (row by row), so nothing on it
// blinks when it changes (issue #74).
#include "caller_view.h"
#include "chrome.h"
#include "contacts.h"
#include "crypt.h"
#include "dmr.h"
#include "draw.h"
#include "fonts.h"
#include "format.h"
#include "gfx.h"
#include "gps.h"
#include "iddb.h"
#include "mini.h"
#include "preferences.h"
#include "rf.h"
#include "route.h"
#include "ui.h"
#include "voice.h"

#define HANG_MS 3000u			// the screen stays this long after the call (a fade, or the next over)
#define TOP_Y 30			// the card, under the status bar
#define CARD_B 302
#define IN_X (CARD_X + 10)		// the lines inside it
#define IN_W (CARD_W - 20)
#define BIG_Y 58
#define BIG_H 48
#define SEG_BASE 238
#define NAME_Y 107			// the name (up to f_big), the country and distance, the ID: down to the line at 180
#define NAME_H 32
#define WHERE_Y 140
#define IDS_Y 160
#define IDS_H 18

static uint32_t c_src, c_ms, c_live_ms, c_end_ms = HANG_MS, c_b0, c_bad0;
static uint8_t c_live, c_away;		// a call heard now; sent away by a key
static uint8_t c_emerg;			// the card tinted red: drawn with it
static uint8_t c_was_emerg;		// this call was an emergency: the card stays red after it, till the screen closes
static uint32_t sig_who, sig_top, sig_lvl, sig_tg, sig_low;
static int8_t seg_on[15];		// what each segment shows: 0 dim, 1 lit, +2 grey (the call ended), -1 not drawn
static uint8_t c_lv; static int16_t c_dbm;	// the last reading of the call: the meter stays on it, grey, once it ends
static uint8_t pk; static uint16_t pk_ms;	// the peak held for 2 s, as on the home screen

static int calling(void) { return rv.mode == 1 && rv.rx && rv.src && !rv.tx && !voice_gated(); }
void caller_track(uint32_t ms)
{
	if (calling()) {
		if (rv.src != c_src || c_end_ms >= HANG_MS) {	// a new call: another caller, or the same one after a pause
			c_src = rv.src; c_ms = c_live_ms = 0; c_away = 0; c_was_emerg = 0; c_b0 = dmr_stats.bursts; c_bad0 = dmr_stats.bad_frames;
		}
		c_live = 1; c_end_ms = 0; c_ms += ms; c_live_ms += ms; c_lv = rv.level > 15 ? 15 : rv.level; c_dbm = rf.dbm;
		if (dmr_call.emergency) c_was_emerg = 1;
	} else {
		c_live = 0;
		if (c_end_ms < HANG_MS) { c_end_ms += ms; c_ms += ms; }
	}
	if (pk > rv.level && (pk_ms += (uint16_t)ms) >= 2000) pk = 0;
	if (rv.level >= pk) { pk = rv.level; pk_ms = 0; }
}
int caller_open_now(void) { return ui_setting(SET_BIGCALL)->v && c_live && !c_away; }
int caller_done(void) { return rv.tx || (!c_live && c_end_ms >= HANG_MS); }
void caller_key(int key) { (void)key; c_away = c_live || c_end_ms < HANG_MS; ui_open_home(); }

static color_t card_c(void) { return c_emerg ? gfx_blend(C_RED, C_CARD, 5) : C_CARD; }
// Orange, green and red on a light card (the Light themes, the pink of an emergency there) are hard to read: the darker
// ones the APRS+ light theme gives them (gfx.c, gfx_out_px); the separators a darker line there too
static int light_card(color_t bg)
{
	unsigned r = (bg >> 11) << 3, g = ((bg >> 5) & 63) << 2, b = (bg & 31) << 3;
	return (77 * r + 150 * g + 29 * b) >> 8 > 160;
}
static color_t orange_on(color_t bg) { return light_card(bg) ? RGB(0x8A, 0x5A, 0x00) : C_ORANGE; }
static color_t green_on(color_t bg) { return light_card(bg) ? RGB(0x0A, 0x7A, 0x4B) : C_GREEN; }
static color_t red_on(color_t bg) { return light_card(bg) ? RGB(0xB3, 0x26, 0x1E) : C_RED; }
static color_t sep_on(color_t bg) { return light_card(bg) ? gfx_blend(C_TEXT, bg, 4) : C_SEP; }
static uint32_t hash(uint32_t h, const char *s) { while (*s) h = h * 33 + (uint8_t)*s++; return h; }

// f_big made larger (k in 1/256), each row of the line built in RAM and sent once: smooth (bilinear on the font's
// 4-bit coverage), and nothing on the line is cleared first
static const glyph_t *glyph_of(const font_t *f, char ch) { for (int i = 0; i < f->n; i++) if (f->g[i].ch == (uint8_t)ch) return &f->g[i]; return 0; }
static int cov(const font_t *f, const glyph_t *g, int x, int y)
{
	if (x < 0 || y < 0 || x >= g->w || y >= f->h) return 0;
	uint8_t v = f->bits[g->off + y * ((g->w + 1) / 2) + x / 2];
	return (x & 1) ? (v & 15) : (v >> 4);
}
static int big_w(const char *s, int k) { int w = 0; for (; *s; s++) { const glyph_t *g = glyph_of(&f_big, *s); if (g) w += g->adv; } return w * k / 256; }
static void big_line(const char *s, color_t fg, color_t bg)
{
	const font_t *f = &f_big;
	int k = 410;					// 1.6 times: 48 px for the 30 of f_big
	int w = big_w(s, k);
	if (w > IN_W) { k = IN_W * 256 / (big_w(s, 256) ? big_w(s, 256) : 1); if (k < 256) k = 256; w = big_w(s, k); }
	color_t lut[16]; for (int a = 0; a < 16; a++) lut[a] = gfx_blend(fg, bg, (unsigned)a);
	int x0 = (IN_W - w) / 2; if (x0 < 0) x0 = 0;
	static color_t row[IN_W];
	for (int oy = 0; oy < BIG_H; oy++) {
		for (int i = 0; i < IN_W; i++) row[i] = bg;
		int sy = oy * 256 * 256 / k - 128, iy = sy >> 8, fy = sy & 255;	// the source row, 8 fraction bits
		if (sy < 0) { iy = -1; fy = sy + 256; }
		int pen = x0 * 256;				// in 1/256 px
		for (const char *c = s; *c; c++) {
			const glyph_t *g = glyph_of(f, *c); if (!g) continue;
			int gx = pen / 256 + g->x0 * k / 256, gw = g->w * k / 256 + 2;
			for (int ox = 0; ox < gw; ox++) {
				int x = gx + ox; if (x < 0 || x >= IN_W) continue;
				int sx = ox * 256 * 256 / k - 128, ix = sx >> 8, fx = sx & 255;
				if (sx < 0) { ix = -1; fx = sx + 256; }
				int a = (cov(f, g, ix, iy) * (256 - fx) + cov(f, g, ix + 1, iy) * fx) * (256 - fy) +
					(cov(f, g, ix, iy + 1) * (256 - fx) + cov(f, g, ix + 1, iy + 1) * fx) * fy;
				a = (a + 32768) >> 16;
				if (a > 15) a = 15;
				if (a) { color_t p = lut[a]; if (row[x] == bg) row[x] = p; else if (a > 7) row[x] = p; }	// (letters that touch: the inkier one)
			}
			pen += g->adv * k;
		}
		gfx_row(IN_X, BIG_Y + oy, row, IN_W);
	}
}
static void cl_line(const font_t *f, int y, int h, const char *s, color_t fg, color_t bg)	// one line, centred, in one go
{
	char t[48]; strncpy(t, s, sizeof t - 1); t[sizeof t - 1] = 0; fit_dots(f, t, IN_W);
	gfx_item_t it = { f, (int16_t)(SAFE_W / 2 - gfx_text_w(f, t) / 2), (int16_t)(y + (h - f->h) / 2), fg, t };
	gfx_text_panel(IN_X, y, IN_W, h, bg, &it, 1);
}

// Who: the callsign big (the ID list, your contact's name, or a talker alias's callsign), else the ID in big digits
static void draw_who(int full)
{
	char call[8] = "", idn[16] = "", big[24] = "", nm[40] = "", where[48] = "", ids[16] = "";
	contact_t ct; int have_ct = contacts_find(c_src, &ct) >= 0 && ct.name[0];
	int in_list = iddb_count() && iddb_find(c_src, call, idn);
	int ta = 0, digits = 0;
	if (in_list) { strcpy(big, call); strcpy(nm, have_ct ? ct.name : idn); }
	else if (have_ct) strcpy(big, ct.name);
	else if (dmr_call.alias[0]) {
		char cl[12]; const char *an;
		if (alias_call(dmr_call.alias, cl, sizeof cl, &an)) { strcpy(big, cl); strncpy(nm, an, sizeof nm - 1); }
		else { digits = 1; strncpy(nm, dmr_call.alias, sizeof nm - 1); }
		ta = 1;
	} else { digits = 1; strcpy(nm, "Not in the ID list"); }
	if (digits) put_u(big, c_src, 1, ' ');
	else put_u(put_s(ids, "ID "), c_src, 1, ' ');
	{	// the country of the ID, and how far and which way, when they sent where they are
		const char *cn = dmr_country(c_src); char *p = put_s(where, cn ? cn : "");
		char w[80]; put_caller(w, c_src, 1); const char *d = w;
		while (*d && !(d[0] == ' ' && d[1] == ' ' && d[2] >= '0' && d[2] <= '9')) d++;
		if (*d) { if (!cn) d += 2; put_s(p, d); }
	}
	uint32_t s = hash(hash(hash(hash(5381, big), nm), where), ids) ^ (uint32_t)ta << 31 ^ (uint32_t)digits << 30;
	if (!full && s == sig_who) return;
	sig_who = s;
	color_t bg = card_c();
	if (digits) { gfx_item_t it = { &f_freq, (int16_t)(SAFE_W / 2 - gfx_text_w(&f_freq, big) / 2), BIG_Y + 2, C_TEXT, big }; gfx_text_panel(IN_X, BIG_Y, IN_W, BIG_H, bg, &it, 1); }
	else big_line(big, C_TEXT, bg);
	{	// the name large (f_big; f_med when it is too long for that, or an alias without a callsign in it)
		const font_t *f = digits && !ta ? &f_small : !digits && gfx_text_w(&f_big, nm) <= IN_W ? &f_big : &f_med;
		cl_line(f, NAME_Y, NAME_H, nm, digits && !ta ? C_DIM : C_TEXT, bg);
	}
	cl_line(&f_small, WHERE_Y, 20, where, C_TEXT, bg);
	if (ta) {	// "via talker alias" after the ID: the callsign and name came from the other radio, not the list
		const char *via = "via talker alias"; int gap = ids[0] ? 8 : 0;
		int w1 = gfx_text_w(&f_tiny, ids), x = SAFE_W / 2 - (w1 + gap + gfx_text_w(&f_tiny, via)) / 2;
		gfx_item_t it[2] = { { &f_tiny, (int16_t)x, IDS_Y + 1, C_DIM, ids }, { &f_tiny, (int16_t)(x + w1 + gap), IDS_Y + 1, orange_on(bg), via } };
		gfx_text_panel(IN_X, IDS_Y, IN_W, IDS_H, bg, it, 2);
	} else cl_line(&f_tiny, IDS_Y, IDS_H, ids, C_DIM, bg);
}

// Top: the state of the call, its time
static void draw_top(int full)
{
	int cs = crypt_rx_state();
	const char *st = !c_live ? "CALL ENDED" : dmr_call.emergency ? "EMERGENCY" : cs == 2 ? "ENCRYPTED" : cs == 1 ? "DECRYPTING" : "IN CALL";	// (short: the timer is on the same line)
	color_t sc = !c_live ? C_DIM : dmr_call.emergency || cs == 2 ? red_on(card_c()) : green_on(card_c());
	uint32_t sec = c_ms / 1000;
	uint32_t s = hash(5381, st) ^ sec << 8;
	if (!full && s == sig_top) return;
	sig_top = s;
	color_t bg = card_c();
	char tm[12], *p = put_u(tm, sec / 60, 1, ' '); *p++ = ':'; put_u(p, sec % 60, 2, '0');
	gfx_round(CARD_X + 14, 41, 9, 9, 4, sc, bg);
	gfx_item_t it[2] = { { &f_small, CARD_X + 28, 36, sc, st }, { &f_small, (int16_t)(CARD_X + CARD_W - 14 - gfx_text_w(&f_small, tm)), 36, C_TEXT, tm } };
	gfx_text_panel(CARD_X + 26, 36, CARD_W - 38, 19, bg, it, 2);
}

// The signal: the reading, the dBm, the 15 segments (as home_meter: nine S points, six of 10 dB above S9, taller)
static int seg_x(int i) { return CARD_X + 14 + i * 12 + (i >= 9 ? 6 : 0); }
static void draw_level(int full)
{
	color_t bg = card_c();
	int ended = !c_live;			// the call is over: its last reading, grey (no peak)
	int lv = ended ? c_lv : rv.level > 15 ? 15 : rv.level, dbm = ended ? c_dbm : rf.dbm;
	if (!lv) lv = 1;			// (a call heard reads S1 at least, as radio.c gives it)
	char rd[16], *p = put_s(rd, "S"); p = put_u(p, (uint32_t)(lv > 9 ? 9 : lv), 1, '0');
	if (lv > 9) { p = put_s(p, "+"); put_u(p, (uint32_t)(lv - 9) * 10, 2, '0'); }
	char db[16]; p = db; if (dbm < 0) *p++ = '-'; p = put_u(p, (uint32_t)(dbm < 0 ? -dbm : dbm), 1, ' '); put_s(p, " dBm");
	uint32_t s = (uint32_t)ended << 24 ^ (uint32_t)lv << 16 ^ (uint16_t)dbm;
	if (full || s != sig_lvl) {
		sig_lvl = s;
		gfx_item_t it[2] = { { &f_med, CARD_X + 16, 184, ended ? C_DIM : lv > 9 && light_card(bg) ? red_on(bg) : s_col[lv - 1], rd }, { &f_small, (int16_t)(CARD_X + CARD_W - 16 - gfx_text_w(&f_small, db)), 188, ended ? C_DIM : C_TEXT, db } };
		gfx_text_panel(IN_X, 184, IN_W, 24, bg, it, 2);
	}
	for (int i = 0; i < 15; i++) {
		int on = i < lv || (!ended && i == pk - 1), st = on + 2 * ended;
		if (!full && seg_on[i] == st) continue;
		seg_on[i] = (int8_t)st;
		int h = i < 9 ? 18 : 26;
		color_t c = ended ? C_DIM : s_col[i];
		gfx_round(seg_x(i), SEG_BASE - h, 10, h, 3, on ? c : gfx_blend(c, bg, 2), bg);
	}
	if (!full) return;
	gfx_fill(seg_x(9) - 5, SEG_BASE - 30, 2, 30, C_TEXT);	// the step from S9 to the dB above it
	static const char *const lab[8] = { "1", "3", "5", "7", "9", "20", "40", "60" };
	for (int i = 0; i < 8; i++) gfx_text_c(&f_tiny, seg_x(2 * i) + 5, SEG_BASE + 1, lab[i], i == 4 ? s_col[8] : C_DIM, bg);
}

// Bottom: the talk group (or the private call), slot and colour code, the voice frames that came in whole
static void draw_tg(int full)
{
	char a[24], *p = put_s(a, rv.group ? "TG " : "Private "); put_u(p, rv.tg, 1, ' ');
	const char *nm = rv.group ? tg_name(rv.tg) : 0;
	uint32_t s = hash(hash(5381, a), nm ? nm : "");
	if (!full && s == sig_tg) return;
	sig_tg = s;
	char b[24] = ""; if (nm) { strncpy(b, nm, sizeof b - 1); fit_dots(&f_small, b, IN_W - 10 - gfx_text_w(&f_med, a) - 6); }
	gfx_item_t it[2] = { { &f_med, CARD_X + 16, 262, C_CYAN, a }, { &f_small, (int16_t)(CARD_X + 16 + gfx_text_w(&f_med, a) + 10), 266, C_CYAN, b } };
	gfx_text_panel(IN_X, 262, IN_W, 22, card_c(), it, 2);
}
static void draw_low(int full)
{
	char a[24], *p = put_s(a, "TS"); p = put_u(p, dmr_call.ts ? dmr_call.ts : rv.ts, 1, ' '); p = put_s(p, "   CC"); put_u(p, rv.cc, 1, ' ');
	// this call's voice frames that came in whole, of those that were due (a burst of three each 60 ms on our slot)
	uint32_t got = dmr_stats.bursts - c_b0, bad = dmr_stats.bad_frames - c_bad0, due = c_live_ms / 60;
	if (due < got) due = got;
	char v[16]; color_t vc = C_DIM; int pct = -1;
	if (got) { uint32_t ok = 3 * got > bad ? 3 * got - bad : 0; pct = (int)(ok * 100 / (3 * due)); if (pct > 100) pct = 100; }
	if (pct < 0) put_s(v, "Voice --");
	else { p = put_s(v, "Voice "); p = put_u(p, (uint32_t)pct, 1, ' '); put_s(p, "%"); vc = pct >= 95 ? green_on(card_c()) : pct >= 80 ? orange_on(card_c()) : red_on(card_c()); }
	uint32_t s = hash(hash(5381, a), v);
	if (!full && s == sig_low) return;
	sig_low = s;
	gfx_item_t it[2] = { { &f_tiny, CARD_X + 16, 285, C_DIM, a }, { &f_tiny, (int16_t)(CARD_X + CARD_W - 16 - gfx_text_w(&f_tiny, v)), 285, vc, v } };
	gfx_text_panel(IN_X, 284, IN_W, 16, card_c(), it, 2);
}

void caller_draw(int full)
{
	if (!full && c_was_emerg != c_emerg) full = 1;	// the card turns red (or back, for the next caller): all of it again
	if (full) {
		c_emerg = c_was_emerg;
		gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG);
		status_bar();
		gfx_round(CARD_X, TOP_Y, CARD_W, CARD_B - TOP_Y, 16, card_c(), C_BG);
		gfx_fill(CARD_X + 14, 180, CARD_W - 28, 1, sep_on(card_c()));
		gfx_fill(CARD_X + 14, 258, CARD_W - 28, 1, sep_on(card_c()));
	}
	draw_top(full); draw_who(full); draw_level(full); draw_tg(full); draw_low(full);
}
void caller_draw_full(void) { caller_draw(1); }
