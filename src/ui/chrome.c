// SPDX-License-Identifier: GPL-3.0-or-later
#include "language.h"
#include "chrome.h"
#include "draw.h"		// fit_dots
#include "clock.h"
#include "fonts.h"
#include "format.h"
#include "gps.h"
#include "icons.h"
#include "radio.h"

void chrome_status_draw(const ui_status_bar_t *bar)
{
	char t[80];
	time_text(t);
	// issue #74: the clock (and LOCKED) in one go, not cleared first: it changes every minute. 1.5: VOX when it listens
	// (green; red while it transmits), as the UV-32's top bar has it
	gfx_item_t it[3] = { { &f_med, 10, 0, C_TEXT, t } };
	int n = 1, x = 74;
#ifdef WAVEX_VOX
	if (radio_vox_on()) { it[n++] = (gfx_item_t){ &f_tiny, x, 4, bar->radio->vox ? C_RED : C_GREEN, "VOX" }; x += gfx_text_w(&f_tiny, "VOX") + 5; }
#endif
	// 1.6: with a missed call or text to show (below), they start right after the clock (not at 74, the widest clock's room)
	if ((bar->unread_texts || bar->missed_calls) && x == 74) { int cx = 10 + gfx_text_w(&f_med, t) + 6; if (cx < x) x = cx; }
	if (bar->locked) { const char *l = x > 74 || bar->unread_texts || bar->missed_calls ? ui_tr(TXT_STATUS_LOCK_SHORT) : ui_tr(TXT_STATUS_LOCKED); it[n++] = (gfx_item_t){ &f_tiny, x, 4, C_ORANGE, l }; x += gfx_text_w(&f_tiny, l) + 4; }
	// 1.8 (#212): on the home screen, on a channel, the zone it is in, after the clock (when nothing else is there)
	static char zn[24];
	if (n == 1 && bar->zone && bar->zone[0] && !bar->unread_texts && !bar->missed_calls) {
		int k = 0; for (; bar->zone[k] && k < (int)sizeof zn - 1; k++) zn[k] = bar->zone[k];
		zn[k] = 0;
		int cx = 10 + gfx_text_w(&f_med, t) + 8; if (cx < x) x = cx;
		if (gfx_text_w(&f_tiny, zn) > 134 - x) fit_dots(&f_tiny, zn, 134 - x);
		it[n++] = (gfx_item_t){ &f_tiny, x, 4, C_CYAN, zn };
	}
	gfx_text_panel(0, 0, 134, 22, C_BG, it, n);
	// 1.6 (GitHub bugs 41 and 42, OE1PNN): a missed private call and an unread DMR text stay here, a phone and a message
	// icon with the count, until Recent calls / the Call app or the Text app is opened (words did not fit beside the clock)
	for (int k = 0; k < 2; k++) {
		int c = k ? bar->unread_texts : bar->missed_calls; char d[4];
		if (!c) continue;
		*put_u(d, (uint32_t)c, 1, ' ') = 0;
		int w = ICON_SMALL + gfx_text_w(&f_tiny, d);
		if (x + w > 134) break;
		color_t col = k ? C_PURPLE : C_ORANGE;
		gfx_icon(x, 1, icons_small[k ? IC_CHAT : IC_PHONE], ICON_SMALL, col, C_BG);
		gfx_text(&f_tiny, x + ICON_SMALL, 5, d, col, C_BG);
		x += w + 4;
	}
	// the GPS pin, the signal bars and the battery: made a row at a time and written once (a battery drawn as an outline
	// and then its inside blinked each minute)
	int gps_on = ui_gps_on(), w = bar->radio->battery * 20 / 100, bx = 184 - 134, by = 5;
	if (w < 3) w = 3;
	color_t pin = gps.fix ? C_GREEN : C_DIM, lev = bar->radio->battery > 20 ? C_TEXT : C_RED;
	for (int y = 0; y < 22; y++) {
		color_t row[SAFE_W - 134], tmp[26];
		for (int k = 0; k < SAFE_W - 134; k++) row[k] = C_BG;
		if (gps_on && y >= 3 && y < 3 + ICON_SMALL) {
			const uint8_t *m = icons_small[IC_GPS] + (y - 3) * ((ICON_SMALL + 1) / 2);
			for (int k = 0; k < ICON_SMALL; k++) { uint8_t v = m[k / 2]; row[k] = gfx_blend(pin, C_BG, (k & 1) ? (v & 15) : (v >> 4)); }
		}
		for (int i = 0; i < 4; i++) {		// the signal: four bars, round by a pixel
			int top = 15 - i * 3, hh = 4 + i * 3;
			if (y < top || y >= top + hh) continue;
			int e = y - top < hh - 1 - (y - top) ? y - top : hh - 1 - (y - top);
			gfx_round_row(tmp, 4, 1, e < 1 ? e : 1, bar->radio->level > i * 3 ? C_TEXT : C_SEP, C_BG);
			for (int k = 0; k < 4; k++) row[22 + i * 6 + k] = tmp[k];
		}
		if (y >= by && y < by + 13) {	// the battery: outline, inside, level
			int e = y - by < by + 12 - y ? y - by : by + 12 - y;
			gfx_round_row(tmp, 26, 4, e, C_DIM, C_BG);
			for (int k = 0; k < 26; k++) row[bx + k] = tmp[k];
			if (y >= by + 1 && y < by + 12) {
				int ei = y - by - 1 < by + 11 - y ? y - by - 1 : by + 11 - y;
				gfx_round_row(tmp, 24, 3, ei, C_BG, C_DIM);
				for (int k = 0; k < 24; k++) row[bx + 1 + k] = tmp[k];
			}
			if (bar->radio->battery_mv && y >= by + 3 && y < by + 10) {	// no reading yet: an empty outline
				int el = y - by - 3 < by + 9 - y ? y - by - 3 : by + 9 - y;
				gfx_round_row(tmp, w, 2, el, lev, C_BG);
				for (int k = 0; k < w; k++) row[bx + 3 + k] = tmp[k];
			}
			if (y >= by + 4 && y < by + 9) row[bx + 26] = row[bx + 27] = C_DIM;
		}
		gfx_row(134, y, row, SAFE_W - 134);
	}
}
