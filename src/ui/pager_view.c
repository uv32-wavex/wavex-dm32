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

// ---- pager: POCSAG and FLEX pages on a pager frequency ----
// 1.2: DAPNET's 439.9875 (amateur paging, Europe and beyond) and the frequency you were on (tune the VFO to your local
// pager frequency, then open the app), and your channel back when the app closes, as APRS does (Discord: where is the
// POCSAG frequency?)
// FLEX (1600 bps, 2-level) is decoded on all of them: 169.650 is the Dutch P2000
// The channels have a name and a country, and a list to choose from (P1). To add one: a line here, in the order of the
// list, with an id no other line has (1-31; it is what is saved, so never change one or use it again)
typedef struct { uint32_t hz; uint8_t id, flex; const char *cc, *name, *what; } pager_ch_t;
static const pager_ch_t pager_ch[] = {
	{ 439987500,  1, 0, "",   "DAPNET",     "Radio amateurs, in many countries" },
	{ 466050000,  2, 0, "FR", "Alphapage",  "France: e*Message" },
	{ 466175000,  3, 0, "FR", "Alphapage",  "France: e*Message" },
	{ 466206250,  4, 0, "FR", "Alphapage",  "France: e*Message" },
	{ 465970000, 16, 0, "DE", "e*Message",  "Germany: e*Message" },
	{ 466075000,  5, 0, "DE", "e*Cityruf",  "Germany: e*Message, nationwide" },
	{ 466230000, 17, 0, "DE", "e*Message",  "Germany: e*Message" },
	{ 169650000,  6, 1, "NL", "P2000",      "Netherlands: emergency services" },
	{ 172450000,  7, 0, "NL", "KPN",        "Netherlands: KPN Nationaal 3" },
	{ 161437500,  8, 0, "SE", "Minicall",   "Sweden: nationwide" },
	{ 169800000,  9, 0, "SE", "Minicall",   "Sweden: nationwide" },
	{ 152007500, 10, 0, "US", "Medical",    "USA: hospitals" },
	{ 157450000, 11, 0, "US", "Medical",    "USA: hospitals" },
	{ 163250000, 12, 0, "US", "Medical",    "USA: hospitals" },
	{ 152240000, 13, 0, "US", "Paging",     "USA: paging companies" },
	{ 158100000, 14, 0, "US", "Paging",     "USA: paging companies" },
	{ 0,         15, 0, "",   "Your VFO",   "The frequency you were on" },
};
#define NPAGER ((int)(sizeof pager_ch / sizeof pager_ch[0]))
#define PAGER_FIRST 10	// nothing chosen yet: 152.0075, as before
static int pager_i, pg_moved, pg_pv, pg_pz, pg_pi, pg_pick; static uint32_t pg_ph;	// pg_pick: the list of channels is up
static int pager_by_id(int id) { for (int i = 0; i < NPAGER; i++) if (pager_ch[i].id == id) return i; return -1; }
static uint32_t pager_freq(int i) { return pager_ch[i].hz ? pager_ch[i].hz : pg_ph ? pg_ph : pager_ch[pager_by_id(PAGER_FIRST)].hz; }
void pager_restore(void)
{
	if (!pg_moved) return;
	pg_moved = 0;
	if (rf.hz != pager_freq(pager_i)) return;	// tuned elsewhere meanwhile: leave it there
	if (pg_pv) radio_vfo(pg_ph); else radio_select(pg_pz, pg_pi);
}
static int page_view = -1;
static int pg_ask;			// P2: delete? is asked
static uint32_t pg_seen;		// pager_seq as the screen shows it
static void pfx_load(void)	// the capcode filter: 1.5: x[46..48] the digits as a number (24 bits), x[49] how many (0: none); bits 3-7 the channel's id (0: none chosen)
{
	uint32_t v = xbits(46, 0, 24); uint8_t n = saved.x[49] & 7;
	if (v > 9999999u) { n = 0; v = 0; }
	pager_pfx = v; pager_pfxn = n;
}
static void pfx_key(int k)	// 0-9 add a digit (an eighth starts over), * takes one off, # clears
{
	uint32_t v = pager_pfx; int n = pager_pfxn;
	if (k >= K_0 && k <= K_9) { if (n >= 7) { v = 0; n = 0; } v = v * 10 + (uint32_t)(k - K_0); n++; }
	else if (k == K_STAR) { if (n) { v /= 10; n--; } }
	else { v = 0; n = 0; }
	pager_pfx = v; pager_pfxn = (uint8_t)n;
	xbits_set(46, 0, 24, v); saved.x[49] = (uint8_t)((saved.x[49] & ~7u) | n); settings_dirty();
}
static void pager_tune(int i)	// the channel, and keep it
{
	pager_i = i; radio_vfo(pager_freq(i));
	if (saved.x[49] >> 3 != pager_ch[i].id) { saved.x[49] = (uint8_t)((saved.x[49] & 7u) | pager_ch[i].id << 3); settings_dirty(); }
}
static char *put_pager_hz(char *p, uint32_t hz) { return put_freq(p, hz, hz % 1000 ? 4 : 3); }	// 169.650, 439.9875
static void pick_row(int i, char *a, char *b)
{
	const pager_ch_t *c = &pager_ch[i];
	if (*c->cc) { a = put_s(a, c->cc); *a++ = ' '; }
	put_s(a, c->name);
	put_pager_hz(b, pager_freq(i));
}
static void pick_lines(void)	// what the chosen row is, and the keys
{
	line_c(&f_tiny, 272, 16, 274, pager_ch[ui_screen_list()->selected].what, C_CYAN);
	line_c(&f_tiny, 288, 22, 290, "OK: listen   Back: the pages", C_DIM);
}
static void pager_row(int i, char *a, char *b)	// 1.6: the capcode, then the page on two lines (tall rows); its time on the right
{
	const page_t *pg = &pages[i];
	char *p = put_s(a, pg->baud == 16 ? "FLEX " : "RIC "); p = put_u(p, pg->ric, 1, ' '); *p++ = '\n';
	strncpy(p, pg->text, 160); p[160] = 0;	// 1.8: the list row shows two lines; a page is up to 240 now (the row's buffer is 224)
	int h = pg->hour; if (!ui_setting(SET_HOURS)->v) h = h % 12 ? h % 12 : 12;
	p = put_u(b, (uint32_t)h, 1, ' '); *p++ = ':'; put_u(p, pg->minute, 2, '0');
}
static void pages_list(int sel) { pg_pick = pg_ask = 0; list_set(ui_screen_list(), npages, sel, pager_row); list_tall(ui_screen_list()); }
static void pick_open(int sel) { pg_pick = 1; list_set(ui_screen_list(), NPAGER, sel, pick_row); }
static void pager_lines(void);
static int ask_line(void)	// the question is up: in the place of the keys
{
	if (pg_ask) line_c(&f_tiny, 288, 22, 290, "Delete?  OK: this   #: all   Back: no", C_ORANGE);
	return pg_ask;
}
static void page_keys(void) { if (!ask_line()) line_c(&f_tiny, 288, 22, 290, "P2: delete   Back: the list", C_DIM); }
void pager_draw(void)
{
	char t[80], *p;
	if (pg_pick) { list_draw(ui_screen_list(), "Pager channel", ""); pick_lines(); return; }
	if (page_view >= 0 && page_view < npages) {
		const page_t *pg = &pages[page_view];
		app_title("Page");
		gfx_round(CARD_X, 52, CARD_W, 224, 14, C_CARD, C_BG);
		p = put_s(t, "RIC "); p = put_u(p, pg->ric, 1, ' '); p = put_s(p, pg->numeric ? "  numeric  " : "  text  "); p = put_u(p, (uint32_t)pg->baud * 100 + (pg->baud == 5 ? 12 : 0), 1, ' '); put_s(p, " bd");
		gfx_text(&f_small, 14, 60, t, C_DIM, C_CARD);
		int n = (int)strlen(pg->text), pitch = n <= 40 ? 30 : n <= 100 ? 21 : 17;	// the text, wrapped at words; long ones smaller
		const font_t *f = n <= 40 ? &f_med : n <= 100 ? &f_small : &f_tiny;
		const char *s = pg->text;
		for (int y = 90; *s && y + pitch <= 274; y += pitch) {
			int k = 0, sp = 0;
			for (; s[k] && k < 46; k++) {
				t[k] = s[k]; t[k + 1] = 0;
				if (gfx_text_w(f, t) > CARD_W - 20) break;
				if (s[k] == ' ') sp = k;
			}
			if (s[k] && s[k] != ' ' && sp) k = sp;		// not in the middle of a word
			if (!k) k = 1;
			t[k] = 0; gfx_text(f, 14, y, t, C_TEXT, C_CARD);
			s += k; while (*s == ' ') s++;
		}
		page_keys();
		return;
	}
	list_draw(ui_screen_list(), "Pager  (receive only)", "");	// (GitHub point 43: what it is, and how pages get to it)
	if (!npages) empty_card(IC_PAGER, C_PURPLE, "Receives POCSAG and FLEX", pager_ch[pager_i].what);	// (the channel in use)
	pager_lines();
}
static void pager_lines(void)		// the channel and the capcode filter under the list: each line painted whole
{
	char t[80], *p;
	const pager_ch_t *c = &pager_ch[pager_i];
	p = put_pager_hz(t, rv.hz); *p++ = ' '; p = put_s(p, c->name); p = put_s(p, "  syncs "); put_u(p, c->flex ? flex_syncs : pocsag_syncs, 1, ' ');
	line_c(&f_tiny, 272, 16, 274, t, C_CYAN);
	if (ask_line()) return;
	if (pager_pfxn) {	// the capcode filter: the digits typed, the rest as x
		p = put_s(t, "Capcode ");
		uint32_t d = 1; for (int i = 1; i < pager_pfxn; i++) d *= 10;
		for (int i = 0; i < 7; i++) { if (i < pager_pfxn) { *p++ = (char)('0' + pager_pfx / d % 10); d = d > 1 ? d / 10 : 1; } else *p++ = 'x'; }
		*p = 0;
		put_s(p, "   *: del  #: all");
		line_c(&f_tiny, 288, 22, 290, t, C_ORANGE);
	} else line_c(&f_tiny, 288, 22, 290, "P1: channels  P2: delete  0-9: filter", C_DIM);	// 1.7: with colons
}
void pager_open(void)
{
	page_view = -1; pg_seen = pager_seq; pfx_load();
	if (!pg_moved) { pg_moved = 1; pg_pv = radio_is_vfo(); pg_pz = radio_zone(); pg_pi = radio_index(); pg_ph = rv.hz; }
	int id = saved.x[49] >> 3; pager_i = pager_by_id(id);
	if (pager_i < 0) { pager_i = pager_by_id(PAGER_FIRST); id = 0; }
	radio_vfo(pager_freq(pager_i));
	radio_decoders(DEC_PAGER);
	if (!id && !npages) pick_open(0); else pages_list(0);	// nothing chosen yet and nothing to read: the channels first
}

// Pages came in above the others: the one being read keeps its place (it is another number now), the list starts at the
// newest, and a question about the chosen one goes
static int pages_moved(void)
{
	uint32_t d = pager_seq - pg_seen;
	pg_seen = pager_seq;
	if (!d || pg_pick) return 0;
	if (page_view >= 0 && (page_view += d < NPAGERMSG ? (int)d : NPAGERMSG) < npages) return 0;
	page_view = -1; pages_list(0); pager_draw();
	return 1;
}
static void ask_key(int k)	// (P2 itself does nothing: held, it repeats)
{
	int at = page_view >= 0 ? page_view : ui_screen_list()->selected;
	if (k == K_P2) return;
	pg_ask = 0;
	if (k != K_OK && k != K_HASH) { if (page_view >= 0) page_keys(); else pager_lines(); return; }
	if (k == K_OK) pager_del(at); else pager_clear();
	page_view = -1; pages_list(at < npages ? at : npages ? npages - 1 : 0); pager_draw();
}
void pager_key(int k)
{
	int asked = pg_ask;
	if (pages_moved() && asked) return;
	if (pg_ask) { ask_key(k); return; }
	if (pg_pick) {
		if (k == K_OK || k == K_P1) { if (k == K_OK) pager_tune(ui_screen_list()->selected); pages_list(0); pager_draw(); }
		else if (list_key(ui_screen_list(), k)) pick_lines();
		return;
	}
	if (k == K_P2) { if (npages) { pg_ask = 1; ask_line(); } return; }
	if (page_view >= 0) { if (k == K_BACK) { page_view = -1; pager_draw(); } return; }
	if ((k >= K_0 && k <= K_9) || k == K_STAR || k == K_HASH) { pfx_key(k); pager_lines(); return; }	// (only the lines that change)
	if (k == K_P1) { pick_open(pager_i); pager_draw(); return; }
	if (k == K_OK && ui_screen_list()->count) { page_view = ui_screen_list()->selected; pager_draw(); return; }
	list_key(ui_screen_list(), k);
}

int pager_back(void)
{
	if (pg_ask) { ask_key(K_BACK); return 1; }
	if (pg_pick) { pages_list(0); pager_draw(); return 1; }
	if (page_view < 0) return 0;
	page_view = -1;
	pager_draw();
	return 1;
}

int pager_refresh(void)
{
	if (!pocsag_new()) return 0;
	if (!ui_is_app(A_PAGER)) return 1;
	pages_moved();
	return 0;
}
