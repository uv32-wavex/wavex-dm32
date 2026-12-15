// SPDX-License-Identifier: GPL-3.0-or-later
// ---- Contact QR & ICE card viewer (TOOLS / shortcut keys) and editor (Settings > My card & ICE) ----
// Included by ui.c. Uses only semantic theme tokens (C_BG, C_CARD, C_TEXT, C_DIM, C_SELBG, C_SELTX, SEL_TX)
// and streams QR scanlines directly to the LCD via disp_window / disp_push for fast, flicker-free rendering.
// card_t and qr_t are stack-allocated on demand so static SRAM stays near zero (~50 bytes).

#include "qr.h"
#include "card.h"

static uint8_t card_tab;		// 0 = Contact QR, 1 = ICE card
static uint8_t card_detail;		// 0 = default (QR for Contact, text for ICE), 1 = alternate
static uint8_t card_from_tools;		// 1 = Back -> Tools, 0 = Back -> Home
static uint8_t card_from_lock;		// 1 = opened while key_lock was active (ICE read-only)

// Editor state (Settings > My card & ICE)
static int card_ed_i;
static uint8_t card_ed_editing;
static char card_ed_buf[36];
static int card_ed_max;
static int card_ed_tap = -1, card_ed_ti;
static uint32_t card_ed_ms;
static uint8_t card_ed_lower;

enum { CF_NAME, CF_PHONE, CF_EMAIL, CF_QTH, CF_ICENAME, CF_ICEPHONE, CF_BLOOD, CF_MED, CF_LOCK, NCARD_FIELDS };
static const char *const card_field_name[NCARD_FIELDS] = {
	"Name", "Phone", "Email", "QTH", "ICE name", "ICE phone", "Blood", "Medical", "ICE on lock"
};

static char *card_field_ptr(card_t *c, int f, int *max)
{
	switch (f) {
	case CF_NAME:     *max = (int)sizeof c->name - 1;      return c->name;
	case CF_PHONE:    *max = (int)sizeof c->phone - 1;     return c->phone;
	case CF_EMAIL:    *max = (int)sizeof c->email - 1;     return c->email;
	case CF_QTH:      *max = (int)sizeof c->qth - 1;       return c->qth;
	case CF_ICENAME:  *max = (int)sizeof c->ice_name - 1;  return c->ice_name;
	case CF_ICEPHONE: *max = (int)sizeof c->ice_phone - 1; return c->ice_phone;
	case CF_BLOOD:    *max = (int)sizeof c->blood - 1;     return c->blood;
	case CF_MED:      *max = (int)sizeof c->medical - 1;   return c->medical;
	default:          *max = 0;                            return 0;
	}
}

static int card_ice_allowed_locked(void)
{
	card_t c;
	card_load(&c);
	return c.ice_on_lock != 0;
}

// Responsive text: use f_small if it fits, otherwise f_tiny, clipped to max_w
static void card_text_fit(int x, int y, int max_w, const char *s, color_t fg, color_t bg)
{
	const font_t *f = gfx_text_w(&f_small, s) <= max_w ? &f_small : &f_tiny;
	gfx_text_box(f, x, y, max_w, f->h, 0, 0, s, fg, bg);
}

// Encode and stream QR code directly to LCD with 2-module quiet zone, auto-scaled to fit box_h
static void card_draw_qr(const card_t *c, int is_ice, int y0, int box_h)
{
	char payload[QR_MAX_BYTES + 1];
	int len = is_ice ? card_format_ice(c, saved.call, payload, sizeof payload)
			 : card_format_contact(c, saved.call, payload, sizeof payload);
	if (len <= 0) return;

	qr_t qr;
	int sz = qr_encode(&qr, payload);
	if (!sz) return;

	int qm = sz + 4;			// 2-module quiet zone on each side
	int max_px = SAFE_W - 24;
	if (box_h < max_px) max_px = box_h;
	int sc = max_px / qm;
	if (sc < 2) sc = 2;
	int px = qm * sc;
	int x0 = (SAFE_W - px) / 2;
	int yy = y0 + (box_h - px) / 2;

	// Outer subtle card frame
	gfx_round(x0 - 4, yy - 4, px + 8, px + 8, 8, C_CARD, C_BG);

	color_t light = gfx_out(C_WHITE);
	color_t dark  = gfx_out(RGB(0, 0, 0));
	color_t line[SAFE_W];

	disp_window(SAFE_X + x0, SAFE_Y + yy, px, px);
	for (int my = -2; my < sz + 2; my++) {
		int p = 0;
		for (int mx = -2; mx < sz + 2; mx++) {
			color_t col = (mx >= 0 && mx < sz && my >= 0 && my < sz && qr_get(&qr, mx, my)) ? dark : light;
			for (int k = 0; k < sc; k++) line[p++] = col;
		}
		for (int k = 0; k < sc; k++) disp_push(line, (uint32_t)px);
	}
}

static void card_draw_info_row(int y, const char *lbl, const char *val, color_t vcol)
{
	gfx_text(&f_tiny, 18, y, lbl, C_DIM, C_CARD);
	card_text_fit(18, y + 14, SAFE_W - 36, val[0] ? val : "-", vcol, C_CARD);
}

static void card_draw(void)
{
	card_t c;
	card_load(&c);
	app_title(card_tab ? "ICE card" : "Contact QR");
	gfx_fill(0, 50, SAFE_W, SAFE_H - 50, C_BG);

	if (!card_tab) {
		// ---- Contact QR tab ----
		if (!card_has_contact(&c, saved.call)) {
			empty_card(IC_CONTACTS, C_BLUE, "No contact details", "Settings > My card & ICE");
			gfx_text_c(&f_tiny, SAFE_W / 2, SAFE_H - 18, "P1/P2: ICE   Back: exit", C_DIM, C_BG);
			return;
		}
		if (!card_detail) {
			card_draw_qr(&c, 0, 54, 186);
			gfx_round(CARD_X, 246, CARD_W, 40, 10, C_CARD, C_BG);
			const char *hdr = c.name[0] ? c.name : saved.call;
			const char *sub = c.phone[0] ? c.phone : (c.email[0] ? c.email : saved.call);
			card_text_fit(CARD_X + 10, 251, CARD_W - 20, hdr, C_TEXT, C_CARD);
			card_text_fit(CARD_X + 10, 268, CARD_W - 20, sub, C_DIM, C_CARD);
			gfx_text_c(&f_tiny, SAFE_W / 2, SAFE_H - 18, "OK: details   P1/P2: ICE", C_DIM, C_BG);
		} else {
			gfx_round(CARD_X, 54, CARD_W, 232, 12, C_CARD, C_BG);
			int y = 62;
			if (saved.call[0]) { card_draw_info_row(y, "CALLSIGN", saved.call, C_CYAN); y += 44; }
			card_draw_info_row(y, "NAME",  c.name,  C_TEXT); y += 44;
			card_draw_info_row(y, "PHONE", c.phone, C_TEXT); y += 44;
			card_draw_info_row(y, "EMAIL", c.email, C_TEXT); y += 44;
			if (y + 36 <= 284) card_draw_info_row(y, "QTH", c.qth, C_TEXT);
			gfx_text_c(&f_tiny, SAFE_W / 2, SAFE_H - 18, "OK: show QR   P1/P2: ICE", C_DIM, C_BG);
		}
	} else {
		// ---- ICE card tab ----
		if (!card_has_ice(&c)) {
			empty_card(IC_CONTACTS, C_RED, "No ICE details", "Settings > My card & ICE");
			gfx_text_c(&f_tiny, SAFE_W / 2, SAFE_H - 18, card_from_lock ? "Back: close" : "P1/P2: Contact   Back: exit", C_DIM, C_BG);
			return;
		}
		if (!card_detail) {
			gfx_round(CARD_X, 54, CARD_W, 26, 8, C_RED, C_BG);
			gfx_text_c(&f_small, SAFE_W / 2, 59, "IN CASE OF EMERGENCY", C_WHITE, C_RED);

			gfx_round(CARD_X, 86, CARD_W, 200, 12, C_CARD, C_BG);
			int y = 94;
			card_draw_info_row(y, "EMERGENCY CONTACT", c.ice_name, C_TEXT); y += 44;
			card_draw_info_row(y, "PHONE", c.ice_phone, C_GREEN); y += 44;
			char bm[48], *p = bm;
			if (c.blood[0]) { p = put_s(p, c.blood); if (c.medical[0]) p = put_s(p, "  "); }
			if (c.medical[0]) p = put_s(p, c.medical);
			*p = 0;
			card_draw_info_row(y, "BLOOD / MEDICAL", bm, C_ORANGE); y += 44;
			char own[40]; p = own;
			if (c.name[0]) { p = put_s(p, c.name); if (saved.call[0]) p = put_s(p, " "); }
			if (saved.call[0]) p = put_s(p, saved.call);
			*p = 0;
			card_draw_info_row(y, "OWNER", own, C_DIM);

			gfx_text_c(&f_tiny, SAFE_W / 2, SAFE_H - 18, card_from_lock ? "OK: QR   Back: close" : "OK: QR   P1/P2: Contact", C_DIM, C_BG);
		} else {
			card_draw_qr(&c, 1, 54, 186);
			gfx_round(CARD_X, 246, CARD_W, 40, 10, C_CARD, C_BG);
			card_text_fit(CARD_X + 10, 251, CARD_W - 20, c.ice_name[0] ? c.ice_name : "ICE Contact", C_RED, C_CARD);
			card_text_fit(CARD_X + 10, 268, CARD_W - 20, c.ice_phone[0] ? c.ice_phone : "-", C_TEXT, C_CARD);
			gfx_text_c(&f_tiny, SAFE_W / 2, SAFE_H - 18, card_from_lock ? "OK: details   Back: close" : "OK: details   P1/P2: Contact", C_DIM, C_BG);
		}
	}
}

static void open_card(int tab, int from_tools, int from_lock)
{
	card_tab = (uint8_t)(tab ? 1 : 0);
	card_detail = 0;
	card_from_tools = (uint8_t)(from_tools ? 1 : 0);
	card_from_lock = (uint8_t)(from_lock ? 1 : 0);
	open_app(A_CARD);
}

static void card_key(int k)
{
	if (k == K_BACK) {
		if (card_from_tools) open_app(A_TOOLS);
		else { screen = S_HOME; home_draw(); }
		return;
	}
	if (k == K_OK) {
		card_detail = !card_detail;
		card_draw();
		return;
	}
	if (!card_from_lock && (k == K_P1 || k == K_P2 || k == K_UP || k == K_DOWN)) {
		card_tab = !card_tab;
		card_detail = 0;
		card_draw();
	}
}

// ---- Settings > My card & ICE: flicker-free list + multi-tap field editor ----
static void card_ed_row(int i, char *a, char *b)
{
	card_t c;
	card_load(&c);
	put_s(a, card_field_name[i]);
	if (i == CF_LOCK) { put_s(b, c.ice_on_lock ? "On" : "Off"); return; }
	int mx = 0;
	const char *v = card_field_ptr(&c, i, &mx);
	if (!v || !v[0]) { put_s(b, "-"); return; }
	int n = (int)strlen(v);
	if (n > 11) { memcpy(b, v, 10); b[10] = '.'; b[11] = 0; }
	else put_s(b, v);
}

static void card_ed_draw_field(void)
{
	app_title(card_field_name[card_ed_i]);
	gfx_fill(0, 50, SAFE_W, SAFE_H - 50, C_BG);
	gfx_round(CARD_X, 74, CARD_W, 56, 12, C_CARD, C_BG);
	card_text_fit(CARD_X + 10, 92, CARD_W - 20, card_ed_buf[0] ? card_ed_buf : "(empty)", card_ed_buf[0] ? C_TEXT : C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 146, card_ed_lower ? "2-9: abc   1: @._-+   #: ABC" : "2-9: ABC   1: @._-+   #: abc", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 166, "0: space/0   *: delete", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 186, "OK: save   Back: cancel", C_DIM, C_BG);
}

static void card_ed_draw(void)
{
	if (card_ed_editing) { card_ed_draw_field(); return; }
	list_draw("My card & ICE", "OK: edit   Back: Settings");
}

static void card_ed_open(void)
{
	card_ed_editing = 0;
	list_set(NCARD_FIELDS, card_ed_i, card_ed_row);
	open_app(A_CARDED);
}

static void card_ed_multitap(int k)
{
	static const char *const up[10] = { " 0", "@._-+1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };
	static const char *const lo[10] = { " 0", "@._-+1", "abc2", "def3", "ghi4", "jkl5", "mno6", "pqrs7", "tuv8", "wxyz9" };
	const char *set = (card_ed_lower ? lo : up)[k - K_0];
	int n = (int)strlen(card_ed_buf), d = k - K_0, m = (int)strlen(set);
	if (d == card_ed_tap && card_ed_ms < 1000 && n) {
		card_ed_ti = (card_ed_ti + 1) % m;
		card_ed_buf[n - 1] = set[card_ed_ti];
	} else if (n < card_ed_max) {
		card_ed_ti = 0;
		card_ed_buf[n] = set[0];
		card_ed_buf[n + 1] = 0;
	}
	card_ed_tap = d;
	card_ed_ms = 0;
}

static void card_ed_key(int k)
{
	if (card_ed_editing) {
		if (k == K_BACK) {
			card_ed_editing = 0;
			list_set(NCARD_FIELDS, card_ed_i, card_ed_row);
			card_ed_draw();
			return;
		}
		if (k == K_OK) {
			card_t c;
			card_load(&c);
			int mx = 0;
			char *dst = card_field_ptr(&c, card_ed_i, &mx);
			if (dst) { strncpy(dst, card_ed_buf, (size_t)mx); dst[mx] = 0; }
			card_save(&c);
			card_ed_editing = 0;
			list_set(NCARD_FIELDS, card_ed_i, card_ed_row);
			card_ed_draw();
			toast("Saved");
			return;
		}
		if (k == K_STAR) {
			int n = (int)strlen(card_ed_buf);
			if (n) card_ed_buf[n - 1] = 0;
			card_ed_tap = -1;
			card_ed_draw_field();
			return;
		}
		if (k == K_HASH) {
			card_ed_lower = !card_ed_lower;
			card_ed_tap = -1;
			card_ed_draw_field();
			return;
		}
		if (k >= K_0 && k <= K_9) {
			card_ed_multitap(k);
			card_ed_draw_field();
		}
		return;
	}

	if (k == K_BACK) {
		screen = S_SETTINGS;
		settings_draw();
		return;
	}
	list_key(k);
	card_ed_i = lst_i;
	if (k == K_OK || k == K_P1 || k == K_P2) {
		card_t c;
		card_load(&c);
		if (card_ed_i == CF_LOCK) {
			c.ice_on_lock = !c.ice_on_lock;
			card_save(&c);
			list_row(card_ed_i);
			return;
		}
		if (k != K_OK) return;
		int mx = 0;
		const char *src = card_field_ptr(&c, card_ed_i, &mx);
		card_ed_max = mx;
		strncpy(card_ed_buf, src ? src : "", (size_t)mx);
		card_ed_buf[mx] = 0;
		card_ed_editing = 1;
		card_ed_tap = -1;
		card_ed_ms = 0;
		card_ed_lower = (card_ed_i == CF_EMAIL);
		card_ed_draw_field();
	}
}
