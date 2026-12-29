// SPDX-License-Identifier: GPL-3.0-or-later
#include "number_entry.h"
#include "chrome.h"
#include "clock.h"
#include "fonts.h"
#include "format.h"
#include "gps.h"
#include "mini.h"
#include "preferences.h"
#include "radio.h"
#include "route.h"
#include "settings.h"
#include "ui.h"

static uint32_t ne_seed;
static int nument_want;

// ---- 1.1: typing a custom repeater offset (kHz, # for + / -) or a custom DMR talk group, from Settings ----
// (1.3: the UTC offset; 1.5.1 (GitHub #111): kind 4, the APRS frequency, six digits, 144630 = 144.630 MHz)
static int ne_kind; static uint32_t ne_val; static int ne_neg;
static int ne_nd, ne_fresh;		// kind 4: the digits typed so far; the one shown is replaced by the first digit
// 1.5 (GitHub #75): the UTC offset also steps with Up / Down through the offsets in use (whole hours, :30 and :45), and
// the local time it gives shows as it changes
static const int16_t utc_offs[] = { -720, -660, -600, -570, -540, -480, -420, -360, -300, -240, -210, -180, -120, -60, 0, 60, 120, 180,
	210, 240, 270, 300, 330, 345, 360, 390, 420, 480, 525, 540, 570, 600, 630, 660, 720, 765, 780, 840 };
static int ne_minutes(void) { return (int)(ne_val / 100 * 60 + (ne_val % 100 > 59 ? 59 : ne_val % 100)) * (ne_neg ? -1 : 1); }
static void ne_set_minutes(int m) { ne_neg = m < 0; if (m < 0) m = -m; ne_val = (uint32_t)(m / 60 * 100 + m % 60); }
void nument_draw(void)
{
	char t[32], *p;
	app_title(ne_kind == 1 ? ui_tr(TXT_NUM_CUSTOM_OFFSET) : ne_kind == 3 ? ui_tr(TXT_VAL_UTC_OFFSET) : ne_kind == 4 ? ui_tr(TXT_NUM_APRS_FREQ) : ui_tr(TXT_PREF_TG));
	gfx_round(CARD_X, 70, CARD_W, 110, 14, C_CARD, C_BG);
	p = t;
	if (ne_kind == 1) { *p++ = ne_neg ? '-' : '+'; p = put_u(p, ne_val / 1000, 1, ' '); *p++ = '.'; p = put_u(p, ne_val % 1000, 3, '0'); put_s(p, " MHz"); }
	else if (ne_kind == 3) { p = put_s(p, "UTC"); *p++ = ne_neg ? '-' : '+'; p = put_u(p, ne_val / 100, 1, ' '); *p++ = ':'; put_u(p, ne_val % 100, 2, '0'); }	// hours:minutes
	else if (ne_kind == 4) {		// "144.6__ MHz": the digits so far, the rest to come
		char d[7]; uint32_t v = ne_val; for (int k = ne_nd - 1; k >= 0; k--) { d[k] = (char)('0' + v % 10); v /= 10; }
		for (int k = 0; k < 6; k++) { if (k == 3) *p++ = '.'; *p++ = k < ne_nd ? d[k] : '_'; }
		put_s(p, " MHz");
	}
	else { if (ne_val) put_u(p, ne_val, 1, ' '); else put_s(p, "_"); }
	gfx_text_c(&f_big, SAFE_W / 2, ne_kind == 3 ? 82 : 104, t, C_TEXT, C_CARD);
	if (ne_kind == 3) {
		if (gps.tod_ok) {		// the local time with this offset (no summer time: the offset is the whole of it)
			int lm = ((gps.hour * 60 + gps.minute + ne_minutes()) % 1440 + 1440) % 1440, h = lm / 60;
			p = put_s(t, ui_tr(TXT_NUM_LOCAL_TIME_PREFIX)); if (!ui_setting(SET_HOURS)->v) h = h % 12 ? h % 12 : 12;
			p = put_u(p, (uint32_t)h, 1, ' '); *p++ = ':'; p = put_u(p, (uint32_t)(lm % 60), 2, '0');
			p = put_s(p, "   UTC "); p = put_u(p, gps.hour, 2, '0'); *p++ = ':'; put_u(p, gps.minute, 2, '0');
			gfx_text_c(&f_small, SAFE_W / 2, 126, t, C_TEXT, C_CARD);
		} else gfx_text_c(&f_small, SAFE_W / 2, 126, ui_tr(TXT_NUM_NO_GPS_TIME), C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 152, ui_tr(TXT_NUM_TIMEZONE_HINT), C_DIM, C_CARD);
	}
	else if (ne_kind == 4) {
		gfx_text_c(&f_tiny, SAFE_W / 2, 136, ui_tr(TXT_NUM_APRS_HINT), C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 154, ui_tr(TXT_NUM_APRS_RANGE), C_DIM, C_CARD);
	}
	else gfx_text_c(&f_tiny, SAFE_W / 2, 150, ne_kind == 1 ? ui_tr(TXT_NUM_OFFSET_HINT) : ne_kind == 5 ? ui_tr(TXT_NUM_CHANNEL_TG_HINT) : ui_tr(TXT_NUM_DMR_TG_HINT), C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 262, ne_kind == 1 || ne_kind == 3 ? ui_tr(TXT_NUM_SIGN_SAVE_HINT) : ui_tr(TXT_NUM_SAVE_HINT), C_DIM, C_BG);
}
static void nument_open(int kind)
{
	ne_kind = kind;
	if (kind == 1) { int32_t o = custom_offs(); ne_neg = o < 0; ne_val = (uint32_t)(o < 0 ? -o : o) / 1000; }
	else if (kind == 3) { int m = tz_custom(); ne_neg = m < 0; if (m < 0) m = -m; ne_val = (uint32_t)(m / 60 * 100 + m % 60); }
	else if (kind == 4) { uint32_t k = aprs_custom_khz(); ne_val = k ? k : radio_aprs_hz() / 1000; ne_nd = 6; ne_fresh = 1; }	// the one in use to start
	else if (kind == 5) ne_val = ne_seed;	// Quick settings: a talk group on this channel, for now (PR #153)
	else ne_val = custom_tg();
	ui_show_number_entry();
}
void nument_key(int k)
{
	if (ne_kind == 4) {		// 1.5.1 (#111): the APRS frequency
		if (k >= K_0 && k <= K_9) { if (ne_fresh) ne_val = 0, ne_nd = 0, ne_fresh = 0; if (ne_nd < 6) { ne_val = ne_val * 10 + (uint32_t)(k - K_0); ne_nd++; } nument_draw(); return; }
		if (k == K_BACK && ne_nd) { ne_val /= 10; ne_nd--; ne_fresh = 0; nument_draw(); return; }
		if (k == K_OK) {		// 4 or 5 digits are the rest zero: 14463 is 144.630
			uint32_t v = ne_val; for (int d = ne_nd; d < 6; d++) v *= 10;
			if (ne_nd < 4 || v < 144000 || v > 148000) { ui_toast(ui_tr(TXT_NUM_APRS_RANGE)); return; }
			aprs_custom_set(v); settings_dirty(); settings_apply(SET_APRSF); nument_want = 0; ui_toast(ui_tr(TXT_NUM_APRS_SAVED));
		} else if (k != K_BACK) return;
		if (ui_setting(SET_APRSF)->v == APRS_CUSTOM && !aprs_custom_khz()) { ui_setting(SET_APRSF)->v = ui_aprs_last_preset(); settings_apply(SET_APRSF); }	// left with none: the list's again
		ui_open_settings();
		return;
	}
	if (k >= K_0 && k <= K_9) { uint32_t m = ne_kind == 1 ? 99999 : ne_kind == 3 ? 1400 : 16777215; uint32_t v = ne_val * 10 + (uint32_t)(k - K_0); if (v <= m) ne_val = v; nument_draw(); return; }
	if (k == K_HASH && (ne_kind == 1 || ne_kind == 3)) { ne_neg = !ne_neg; nument_draw(); return; }
	if ((k == K_UP || k == K_DOWN) && ne_kind == 3) {	// 1.5: the next offset in use, up or down
		int m = ne_minutes(), n = (int)(sizeof utc_offs / sizeof utc_offs[0]), j;
		if (k == K_UP) { for (j = 0; j < n && utc_offs[j] <= m; j++) {} if (j < n) ne_set_minutes(utc_offs[j]); }
		else { for (j = n - 1; j >= 0 && utc_offs[j] >= m; j--) {} if (j >= 0) ne_set_minutes(utc_offs[j]); }
		nument_draw(); return;
	}
	if (k == K_BACK && ne_val) { ne_val /= 10; nument_draw(); return; }
	if (k == K_OK || k == K_BACK) {
		if (k == K_OK) {
			if (ne_kind == 1) { int32_t o = (int32_t)ne_val * 1000 * (ne_neg ? -1 : 1); memcpy(&saved.x[126], &o, 4); settings_dirty(); settings_apply(SET_OFFS); nument_want = 0; ui_toast(ui_tr(TXT_NUM_OFFSET_SAVED)); }
			else if (ne_kind == 3) {		// 1.3: the UTC offset, hours and minutes
				if (ne_val % 100 > 59 || ne_val > 1400) { ui_toast(ui_tr(TXT_NUM_TIMEZONE_RANGE)); return; }
				int16_t m = (int16_t)((int)(ne_val / 100 * 60 + ne_val % 100) * (ne_neg ? -1 : 1)); memcpy(&saved.x[137], &m, 2); settings_dirty(); nument_want = 0; ui_toast(ui_tr(TXT_NUM_TIMEZONE_SAVED));
				if (gps.tod_ok) local_time();
				region_update(); status_bar();	// 1.5: the new time at once
			}
			else if (ne_kind == 5) {	// Quick settings (PR #153): on this channel until you change channel, as Contacts
				int d = radio_digital(); uint32_t top = d == 1 || d == 5 ? 16777215u : 65535u;
				if (!ne_val || ne_val > top) { ui_toast(top > 65535 ? "1-16777215" : "1-65535"); return; }
				radio_dst_set(ne_val, 1); nument_want = 0; ui_toast(ui_tr(TXT_NUM_CHANNEL_TG_SAVED));
			}
			else if (ne_val) { memcpy(&saved.x[130], &ne_val, 4); settings_dirty(); settings_apply(SET_TG); nument_want = 0; ui_toast(ui_tr(TXT_NUM_TG_SAVED)); }
		}
		ui_open_settings();
	}
}


void nument_request(int kind) { nument_want = kind; }
void ui_request_channel_tg(uint32_t first_digit) { ne_seed = first_digit; nument_request(5); }

void nument_tick(void)
{
	if (nument_want && ui_screen_current() == S_SETTINGS) {
		int kind = nument_want;
		nument_want = 0;
		nument_open(kind);
	}
}
