// SPDX-License-Identifier: GPL-3.0-or-later
#include "message_views.h"
#include "chrome.h"
#include "clock.h"
#include "draw.h"
#include "flex.h"
#include "fonts.h"
#include "format.h"
#include "icons.h"
#include "inbox.h"
#include "list.h"
#include "mini.h"
#include "pocsag.h"
#include "preferences.h"
#include "radio.h"
#include "rf.h"
#include "route.h"
#include "settings.h"
#include "ui.h"
#include "language.h"

// ---- pager: POCSAG and FLEX pages on a pager frequency ----
// 1.2: DAPNET's 439.9875 (amateur paging, Europe and beyond) and the frequency you were on (tune the VFO to your local
// pager frequency, then open the app), and your channel back when the app closes, as APRS does (Discord: where is the
// POCSAG frequency?)
// FLEX (1600 bps, 2-level) is decoded on all of them: 169.650 is the Dutch P2000
static const uint32_t pager_hz[] = { 152007500, 152240000, 157450000, 158100000, 163250000, 169650000, 439987500, 0 };
#define NPAGER ((int)(sizeof pager_hz / sizeof pager_hz[0]))
static int pager_i, pg_moved, pg_pv, pg_pz, pg_pi; static uint32_t pg_ph;
static uint32_t pager_freq(int i) { return pager_hz[i] ? pager_hz[i] : pg_ph ? pg_ph : pager_hz[0]; }
void pager_restore(void)
{
	if (!pg_moved) return;
	pg_moved = 0;
	if (rf.hz != pager_freq(pager_i)) return;	// tuned elsewhere meanwhile: leave it there
	if (pg_pv) radio_vfo(pg_ph); else radio_select(pg_pz, pg_pi);
}
static int page_view = -1;
static void pfx_load(void)	// the capcode filter: 1.5: x[46..48] the digits as a number (24 bits), x[49] how many (0: none)
{
	uint32_t v = xbits(46, 0, 24); uint8_t n = saved.x[49];
	if (n > 7 || v > 9999999u) { n = 0; v = 0; }
	pager_pfx = v; pager_pfxn = n;
}
static void pfx_key(int k)	// 0-9 add a digit (an eighth starts over), * takes one off, # clears
{
	uint32_t v = pager_pfx; int n = pager_pfxn;
	if (k >= K_0 && k <= K_9) { if (n >= 7) { v = 0; n = 0; } v = v * 10 + (uint32_t)(k - K_0); n++; }
	else if (k == K_STAR) { if (n) { v /= 10; n--; } }
	else { v = 0; n = 0; }
	pager_pfx = v; pager_pfxn = (uint8_t)n;
	xbits_set(46, 0, 24, v); saved.x[49] = (uint8_t)n; settings_dirty();
}
static void pager_row(int i, char *a, char *b)	// 1.6: the capcode, then the page on two lines (tall rows); its time on the right
{
	const page_t *pg = &pages[i];
	char *p = put_s(a, pg->baud == 16 ? "FLEX " : "RIC "); p = put_u(p, pg->ric, 1, ' '); *p++ = '\n';
	int n = utf8_prefix_len(pg->text, 160); memcpy(p, pg->text, (size_t)n); p[n] = 0;	// 1.8: the list row shows two lines; a page is up to 240 now (the row's buffer is 224)
	int h = pg->hour; if (!ui_setting(SET_HOURS)->v) h = h % 12 ? h % 12 : 12;
	p = put_u(b, (uint32_t)h, 1, ' '); *p++ = ':'; put_u(p, pg->minute, 2, '0');
}
static void pager_lines(void);
void pager_draw(void)
{
	char t[80], *p;
	if (page_view >= 0 && page_view < npages) {
		const page_t *pg = &pages[page_view];
		app_title(ui_tr(TXT_PAGER_PAGE_TITLE));
		gfx_round(CARD_X, 52, CARD_W, 224, 14, C_CARD, C_BG);
		p = put_s(t, "RIC "); p = put_u(p, pg->ric, 1, ' '); p = put_s(p, pg->numeric ? ui_tr(TXT_PAGER_NUMERIC) : ui_tr(TXT_PAGER_TEXT)); p = put_u(p, (uint32_t)pg->baud * 100 + (pg->baud == 5 ? 12 : 0), 1, ' '); put_s(p, " bd");
		gfx_text(gfx_text_w(&f_small, t) <= CARD_W - 20 ? &f_small : &f_tiny, 14, 60, t, C_DIM, C_CARD);
		int n = (int)strlen(pg->text), pitch = n <= 40 ? 30 : n <= 100 ? 21 : 17;	// the text, wrapped at words; long ones smaller
		const font_t *f = n <= 40 ? &f_med : n <= 100 ? &f_small : &f_tiny;
		const char *s = pg->text;
		for (int y = 90; *s && y + pitch <= 274; y += pitch) {
			int k = 0, sp = 0;
			while (s[k] && k < 46) {
				int end = k + ui_utf8_char_bytes(s + k);
				if (end > 46) break;
				memcpy(t + k, s + k, (size_t)(end - k)); t[end] = 0;
				if (gfx_text_w(f, t) > CARD_W - 20) break;
				if (s[k] == ' ') sp = k;
				k = end;
			}
			if (s[k] && s[k] != ' ' && sp) k = sp;		// not in the middle of a word
			if (!k) k = ui_utf8_char_bytes(s);
			t[k] = 0; gfx_text(f, 14, y, t, C_TEXT, C_CARD);
			s += k; while (*s == ' ') s++;
		}
		gfx_text_c(&f_tiny, SAFE_W / 2, 288, ui_tr(TXT_PAGER_BACK_LIST), C_DIM, C_BG);
		return;
	}
	list_draw(ui_screen_list(), ui_tr(TXT_PAGER_TITLE), "");	// (GitHub point 43: what it is, and how pages get to it)
	if (!npages) empty_card(IC_PAGER, C_PURPLE, ui_tr(TXT_PAGER_EMPTY_TITLE), ui_tr(TXT_PAGER_EMPTY_DESC));	// 1.7: (it was a pixel too wide)
	pager_lines();
}
static void pager_lines(void)		// the channel and the capcode filter under the list: each line painted whole
{
	char t[80], *p;
	p = put_freq(t, rv.hz, 4); p = put_s(p, pager_hz[pager_i] == 439987500 ? ui_tr(TXT_PAGER_DAPNET_SYNCS) : pager_hz[pager_i] == 169650000 ? ui_tr(TXT_PAGER_FLEX_SYNCS) : !pager_hz[pager_i] ? ui_tr(TXT_PAGER_OWN_SYNCS) : ui_tr(TXT_PAGER_MHZ_SYNCS)); put_u(p, pager_hz[pager_i] == 169650000 ? flex_syncs : pocsag_syncs, 1, ' ');
	line_c(&f_tiny, 272, 16, 274, t, C_CYAN);
	if (pager_pfxn) {	// the capcode filter: the digits typed, the rest as x
		p = put_s(t, ui_tr(TXT_PAGER_FILTER));
		uint32_t d = 1; for (int i = 1; i < pager_pfxn; i++) d *= 10;
		for (int i = 0; i < 7; i++) { if (i < pager_pfxn) { *p++ = (char)('0' + pager_pfx / d % 10); d = d > 1 ? d / 10 : 1; } else *p++ = 'x'; }
		*p = 0;
		put_s(p, ui_tr(TXT_PAGER_FILTER_KEYS));
		line_c(&f_tiny, 288, 22, 290, t, C_ORANGE);
	} else line_c(&f_tiny, 288, 22, 290, ui_tr(TXT_PAGER_KEYS), C_DIM);	// 1.7: with colons
}
void pager_open(void)
{
	page_view = -1; pfx_load();
	if (!pg_moved) { pg_moved = 1; pg_pv = radio_is_vfo(); pg_pz = radio_zone(); pg_pi = radio_index(); pg_ph = rv.hz; }
	radio_vfo(pager_freq(pager_i));
	radio_decoders(DEC_PAGER);
	list_set(ui_screen_list(), npages, 0, pager_row); list_tall(ui_screen_list());
}



void pager_key(int k)
{
	if (page_view >= 0) { if (k == K_BACK) { page_view = -1; pager_draw(); } return; }
	if ((k >= K_0 && k <= K_9) || k == K_STAR || k == K_HASH) { pfx_key(k); pager_lines(); return; }	// (only the lines that change)
	if (k == K_P1 || k == K_P2) { pager_i = (pager_i + (k == K_P2 ? 1 : NPAGER - 1)) % NPAGER; radio_vfo(pager_freq(pager_i)); pager_lines(); return; }
	if (k == K_OK && ui_screen_list()->count) { page_view = ui_screen_list()->selected; pager_draw(); return; }
	list_key(ui_screen_list(), k);
}

int pager_back(void)
{
	if (page_view < 0) return 0;
	page_view = -1;
	pager_draw();
	return 1;
}

int pager_refresh(void)
{
	if (!pocsag_new()) return 0;
	if (!ui_is_app(A_PAGER)) return 1;
	if (page_view < 0) {
		list_set(ui_screen_list(), npages, 0, pager_row);
		list_tall(ui_screen_list());
		pager_draw();
	}
	return 0;
}
