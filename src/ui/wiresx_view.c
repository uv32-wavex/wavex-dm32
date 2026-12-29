// SPDX-License-Identifier: GPL-3.0-or-later
#include "support_tools.h"
#include "board.h"
#include "boot.h"
#include "chrome.h"
#include "contacts.h"
#include "draw.h"
#include "fmath.h"
#include "fonts.h"
#include "format.h"
#include "gfx.h"
#include "gps.h"
#include "icons.h"
#include "mini.h"
#include "overlay.h"
#include "preferences.h"
#include "radio.h"
#include "rf.h"
#include "route.h"
#include "settings.h"
#include "ui.h"
#include "language.h"
#include "sweep_tools.h"
#include "ysf.h"
#include "name_entry.h"

// ---- WIRES-X: search the node, connect to a room by its 5-digit ID, disconnect (YSF channel; the node answers) ----
// EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): and the node's rooms (P1: all, P2: the FCS ones, by a search for
// "FCS"), 20 at a time, to pick one and connect; three digits and # link an FCS room by DTMF, as a Yaesu radio does
// (A290: FCS00290), for YSFGateway. The rooms reuse the scope's waterfall memory.
#define WXL (ui_wiresx_rooms())
static uint32_t wx_room_in; static int wx_n; static uint32_t wx_seen, wxl_seen;
static int wx_view, wx_kind, wx_start, wx_wait_ms;	// view 1: the rooms, 2: typing a name to find; kind 4 all, 5 FCS or a search; the first asked
static char wx_find[17]; static int wx_finding;		// (W4PFI, PR #243) the name searched for; 1: the list is that search
static void wxl_row(int i, char *a, char *b)
{
	const ysf_wx_room_t *r = &WXL->r[i];	// (W4PFI, PR #207) the room name on the left, its ID (what a connect echoes back) on the right
	put_s(a, r->name[0] ? r->name : r->id);
	put_s(b, r->id);
}
static void wiresx_list_draw(void)
{
	ysf_wx_list_t *L = WXL;
	char t[48], *p = put_s(t, wx_finding ? ui_tr(TXT_WX_FOUND) : wx_kind == 5 ? "FCS " : ui_tr(TXT_WX_ROOMS));	// the count actually held (a node may send several lists,
	if (L->n) put_u(p, L->n, 1, ' ');				// e.g. the rooms then the XLX modules; the node's own total is unreliable)
	else put_s(p, wx_finding ? ui_tr(TXT_WX_NO_MATCH) : wx_kind == 5 ? ui_tr(TXT_WX_FCS_ROOMS) : ui_tr(TXT_WX_OF_NODE));
	list_set(ui_screen_list(), L->n, ui_screen_list()->selected < L->n ? ui_screen_list()->selected : 0, wxl_row); ui_screen_list()->small = 1;
	if (!L->n) {
		const char *l1 = L->done == 1 ? ui_tr(TXT_WX_NO_ROOMS) : L->done == 2 ? ui_tr(TXT_WX_CUT_SHORT) : wx_wait_ms >= 20000 ? ui_tr(TXT_CALL_NO_ANSWER) : ui_tr(TXT_WX_ASKING);
		app_title(t);
		empty_card(IC_RADIO, C_BLUE, l1, L->done == 2 || wx_wait_ms >= 20000 ? ui_tr(TXT_WX_RETRY) : ui_tr(TXT_WX_NODE_ANSWERS));
		gfx_text_c(&f_tiny, SAFE_W / 2, LIST_Y + list_visible(ui_screen_list()) * list_row_height(ui_screen_list()) + 8, ui_tr(TXT_WX_BACK_NODE), C_DIM, C_BG);
	} else {
		char h[80]; p = put_s(h, L->done == 2 ? ui_tr(TXT_WX_CUT_HINT) : ui_tr(TXT_WX_CONNECT));
		if (L->done != 2 && L->n < (int)(sizeof WXL->r / sizeof WXL->r[0])) put_s(p, ui_tr(TXT_WX_MORE));	// room for another page
		list_draw(ui_screen_list(), t, h);
	}
	wxl_seen = L->seq;
}
static void wiresx_find_draw(void)	// (W4PFI, PR #243) a room's name typed, to search the node for it
{
	char t[40], *p;
	gfx_clear(C_BG);
	app_title(ui_tr(TXT_WX_FIND));
	gfx_round(CARD_X, 120, CARD_W, 72, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 126, ui_tr(TXT_WX_ROOM_NAME), C_DIM, C_CARD);
	p = put_s(t, wx_find); put_s(p, "_");
	text_fit(&f_med, 14, 148, t, wx_find[0] ? C_TEXT : C_SEP, C_CARD, SAFE_W - 10);
	gfx_text_c(&f_tiny, SAFE_W / 2, 214, ui_tr(TXT_WX_FIND_KEYS), C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 230, ui_tr(TXT_WX_FIND_OK), C_DIM, C_BG);
}
void wiresx_draw(int full)
{
	char t[80], *p;
	if (wx_view == 2) { wiresx_find_draw(); return; }
	if (wx_view) { wiresx_list_draw(); wx_seen = ysf.wx_seq; return; }
	if (full) { app_title("WIRES-X"); gfx_text_c(&f_tiny, SAFE_W / 2, 262, ui_tr(TXT_WX_HINT), C_DIM, C_BG); gfx_text_c(&f_tiny, SAFE_W / 2, 278, ui_tr(TXT_WX_BROWSE_HINT), C_DIM, C_BG); }
	gfx_round(CARD_X, 52, CARD_W, 110, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 58, ui_tr(TXT_WX_NODE), C_DIM, C_CARD);
	if (!ysf.wx_seq) gfx_text(&f_small, 14, 76, rv.mode == 6 ? ui_tr(TXT_WX_NOT_ASKED) : ui_tr(TXT_WX_NEED_YSF), C_DIM, C_CARD);
	else {
		p = put_u(t, ysf.wx_node_id, 5, '0'); p = put_s(p, "  "); put_s(p, ysf.wx_node);
		text_fit(&f_med, 14, 74, t, C_TEXT, C_CARD, SAFE_W - 10);
		static const ui_text_id_t st[4] = { TXT_WX_OFFLINE, TXT_WX_BUSY, TXT_WX_NOT_LINKED, TXT_WX_LINKED };
		gfx_text(&f_small, 14, 102, ui_tr(st[ysf.wx_status & 3]), ysf.wx_status == 3 ? C_GREEN : ysf.wx_status == 2 ? C_DIM : C_ORANGE, C_CARD);
		if (ysf.wx_status == 3) { p = put_s(t, ui_tr(TXT_WX_ROOM)); p = put_u(p, ysf.wx_room, 5, '0'); p = put_s(p, "  "); put_s(p, ysf.wx_name); text_fit(&f_small, 14, 126, t, C_CYAN, C_CARD, SAFE_W - 10); }
	}
	gfx_round(CARD_X, 172, CARD_W, 82, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 178, ui_tr(TXT_WX_CONNECT_ROOM), C_DIM, C_CARD);
	if (wx_n) { p = put_u(t, wx_room_in, (int)wx_n, '0'); for (int i = wx_n; i < 5; i++) *p++ = '-'; *p = 0; }
	else put_s(t, "-----");
	gfx_text_c(&f_big, SAFE_W / 2, 196, t, wx_n ? C_TEXT : C_SEP, C_CARD);
	if (wx_n == 3) { p = put_s(t, "#: FCS00"); p = put_u(p, wx_room_in, 3, '0'); put_s(p, ui_tr(TXT_WX_BY_DTMF)); }
	else if (wx_n == 5) put_s(t, ui_tr(TXT_WX_ROOM_ID));
	else put_s(t, ui_tr(TXT_WX_DIGITS));
	gfx_text_c(&f_tiny, SAFE_W / 2, 234, t, wx_n == 3 || wx_n == 5 ? C_CYAN : C_DIM, C_CARD);
	wx_seen = ysf.wx_seq;
}
void wiresx_open(void) { memset(WXL, 0, sizeof *WXL); ysf_wx_list = WXL; wx_view = 0; wxl_seen = 0; wx_start = 1; }
static void wiresx_ask(int kind, int start)
{
	if (start < 1) start = 1;
	if (!radio_ysf_wx(kind, (uint32_t)start, kind == 5 ? wx_finding ? wx_find : "FCS" : 0)) { ui_toast(ui_tr_radio_notice(radio_tx_why())); return; }
	if (start <= 1) { WXL->n = 0; WXL->total = 0; }	// a fresh browse clears the list; a "more" page appends to it (deduped)
	WXL->done = 0; WXL->seq++;
	wx_kind = kind; wx_start = start; wx_wait_ms = 0; wx_view = 1; ui_screen_list()->selected = 0;
	wiresx_draw(1);
}
static void wiresx_connect(const char *id)	// connect to a browsed room, echoing its exact ID (numeric or a node code like "***P0")
{
	if (!radio_ysf_wx_id(id)) { ui_toast(ui_tr_radio_notice(radio_tx_why())); return; }
	char t[48]; put_s(put_s(t, ui_tr(TXT_WX_CONNECTING_TO)), id); ui_toast(t);
	wx_view = 0; ui_screen_list()->selected = 0; wiresx_draw(1);		// back to the node page to watch the status go Not linked -> Linked
}
void wiresx_key(int k)
{
	if (wx_view == 2) {			// (PR #243) typing a name: 0-9 letters, OK searches, Back deletes (wiresx_back)
		if (k >= K_0 && k <= K_9) { ui_name_multitap(wx_find, 16, k); wiresx_draw(0); return; }
		if (k == K_OK) {
			int n = 0; while (wx_find[n] == ' ') n++;
			if (!wx_find[n]) { ui_toast(ui_tr(TXT_WX_TYPE_NAME)); return; }
			wx_finding = 1; wiresx_ask(5, 1);
		}
		return;
	}
	if (!wx_view && (k == K_UP || k == K_DOWN)) { wx_find[0] = 0; ui_name_multitap_reset(); wx_view = 2; wiresx_draw(1); return; }
	if (k == K_P1 || k == K_P2) {		// the rooms: P1 all, P2 FCS; in the list P1 back 20, P2 the next 20
		if (!wx_view) { wx_finding = 0; wiresx_ask(k == K_P1 ? 4 : 5, 1); return; }
		if (k == K_P1) { wiresx_ask(wx_kind, 1); return; }			// P1 in the list: start the browse over from the top
		if (WXL->n >= (int)(sizeof WXL->r / sizeof WXL->r[0])) { ui_toast(ui_tr(TXT_WX_LIST_FULL)); return; }
		wiresx_ask(wx_kind, wx_start + 20); return;				// P2 in the list: ask the next page and append it (deduped)
	}
	if (wx_view) {
		if (list_key(ui_screen_list(), k)) { wiresx_list_draw(); return; }
		if ((k == K_OK || k == K_HASH) && WXL->n) wiresx_connect(WXL->r[ui_screen_list()->selected < WXL->n ? ui_screen_list()->selected : 0].id);
		else if (k == K_STAR && radio_ysf_wx(3, 0, 0)) ui_toast(ui_tr(TXT_WX_DISCONNECTING));
		return;
	}
	if (k >= K_0 && k <= K_9) { if (wx_n < 5) { wx_room_in = wx_room_in * 10 + (uint32_t)(k - K_0); wx_n++; } wiresx_draw(0); return; }
	if (k == K_HASH && wx_n == 3) {		// an FCS room by DTMF: "A" and its three digits
		char d[5] = { 'A', (char)('0' + wx_room_in / 100), (char)('0' + wx_room_in / 10 % 10), (char)('0' + wx_room_in % 10), 0 };
		if (!radio_ysf_dtmf(d)) { ui_toast(ui_tr_radio_notice(radio_tx_why())); return; }
		ui_toast(ui_tr(TXT_WX_LINK_FCS)); wx_n = 0; wx_room_in = 0; wiresx_draw(0); return;
	}
	int cmd = k == K_OK ? 1 : k == K_HASH ? 2 : k == K_STAR ? 3 : 0;
	if (!cmd) return;
	if (cmd == 2 && wx_n != 5) { ui_toast(ui_tr(TXT_WX_DIGIT_ERROR)); return; }
	if (!radio_ysf_wx(cmd, wx_room_in, 0)) { ui_toast(ui_tr_radio_notice(radio_tx_why())); return; }
	ui_toast(cmd == 1 ? ui_tr(TXT_WX_SEARCHING) : cmd == 2 ? ui_tr(TXT_WX_CONNECTING) : ui_tr(TXT_WX_DISCONNECTING));
	if (cmd == 2) { wx_n = 0; wx_room_in = 0; wiresx_draw(0); }
}
int wiresx_back(void)
{
	if (wx_view == 2) {
		int n = (int)strlen(wx_find);
		if (n) { wx_find[n - 1] = 0; ui_name_multitap_reset(); wiresx_draw(0); return 1; }
		wx_view = 0; wiresx_draw(1); return 1;
	}
	if (wx_view) { wx_view = 0; wiresx_draw(1); return 1; }
	if (!wx_n) return 0;
	wx_n--; wx_room_in /= 10; wiresx_draw(0); return 1;
}
void wiresx_tick(int ms)
{
	if (wx_view == 1 && !WXL->n && !WXL->done && wx_wait_ms < 20000 && (wx_wait_ms += ms) >= 20000) wiresx_draw(1);	// no answer
	if (WXL->seq != wxl_seen && wx_view == 1) wiresx_draw(1);
	else if (ysf.wx_seq != wx_seen && !wx_view) wiresx_draw(0);
}
