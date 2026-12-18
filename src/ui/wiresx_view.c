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
#include "sweep_tools.h"
#include "ysf.h"

// ---- WIRES-X: search the node, connect to a room by its 5-digit ID, disconnect (YSF channel; the node answers) ----
// EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): and the node's rooms (P1: all, P2: the FCS ones, by a search for
// "FCS"), 20 at a time, to pick one and connect; three digits and # link an FCS room by DTMF, as a Yaesu radio does
// (A290: FCS00290), for YSFGateway. The rooms reuse the scope's waterfall memory.
#define WXL (ui_wiresx_rooms())
static uint32_t wx_room_in; static int wx_n; static uint32_t wx_seen, wxl_seen;
static int wx_view, wx_kind, wx_start, wx_wait_ms;	// view 1: the rooms; kind 4 all, 5 FCS; the first asked
static void wxl_row(int i, char *a, char *b)
{
	const ysf_wx_room_t *r = &WXL->r[i];	// the name, and on the right its description (the room's ID: on connecting)
	put_s(a, r->name);
	int n = 0; if (strcmp(r->desc, r->name)) for (; n < 9 && r->desc[n]; n++) b[n] = r->desc[n];
	b[n] = 0;
}
static void wiresx_list_draw(void)
{
	ysf_wx_list_t *L = WXL;
	char t[48], *p = put_s(t, wx_kind == 5 ? "FCS " : "Rooms ");	// (the title: "FCS 1-7/7", "Rooms 21-40/412")
	if (L->n) { p = put_u(p, (uint32_t)wx_start, 1, ' '); *p++ = '-'; p = put_u(p, (uint32_t)(wx_start + L->n - 1), 1, ' '); p = put_s(p, "/"); put_u(p, L->total, 1, ' '); }
	else put_s(p, wx_kind == 5 ? "rooms" : "of node");
	list_set(ui_screen_list(), L->n, ui_screen_list()->selected < L->n ? ui_screen_list()->selected : 0, wxl_row); ui_screen_list()->small = 1;
	if (!L->n) {
		const char *l1 = L->done == 1 ? "No rooms" : L->done == 2 ? "Reply cut short" : wx_wait_ms >= 20000 ? "No answer" : "Asking the node...";
		app_title(t);
		empty_card(IC_RADIO, C_BLUE, l1, L->done == 2 || wx_wait_ms >= 20000 ? "P1 / P2: ask again" : "A YSFGateway node answers");
		gfx_text_c(&f_tiny, SAFE_W / 2, LIST_Y + list_visible(ui_screen_list()) * list_row_height(ui_screen_list()) + 8, "Back: the node", C_DIM, C_BG);
	} else {
		char h[48]; p = put_s(h, L->done == 2 ? "Cut short  OK: connect  P1 P2: again" : "OK: connect");
		if (L->done != 2 && wx_start > 1) p = put_s(p, "   P1: back");
		if (L->done != 2 && wx_start + L->n <= L->total) put_s(p, "   P2: next 20");
		list_draw(ui_screen_list(), t, h);
	}
	wxl_seen = L->seq;
}
void wiresx_draw(int full)
{
	char t[80], *p;
	if (wx_view) { wiresx_list_draw(); wx_seen = ysf.wx_seq; return; }
	if (full) { app_title("WIRES-X"); gfx_text_c(&f_tiny, SAFE_W / 2, 262, "OK: node   0-9 #: connect   *: off", C_DIM, C_BG); gfx_text_c(&f_tiny, SAFE_W / 2, 278, "P1: all rooms   P2: FCS rooms", C_DIM, C_BG); }
	gfx_round(CARD_X, 52, CARD_W, 110, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 58, "NODE", C_DIM, C_CARD);
	if (!ysf.wx_seq) gfx_text(&f_small, 14, 76, rv.mode == 6 ? "Not asked yet: OK asks it" : "Switch to YSF first", C_DIM, C_CARD);
	else {
		p = put_u(t, ysf.wx_node_id, 5, '0'); p = put_s(p, "  "); put_s(p, ysf.wx_node);
		text_fit(&f_med, 14, 74, t, C_TEXT, C_CARD, SAFE_W - 10);
		static const char *const st[4] = { "Offline", "Busy", "Not linked", "Linked" };
		gfx_text(&f_small, 14, 102, st[ysf.wx_status & 3], ysf.wx_status == 3 ? C_GREEN : ysf.wx_status == 2 ? C_DIM : C_ORANGE, C_CARD);
		if (ysf.wx_status == 3) { p = put_s(t, "Room "); p = put_u(p, ysf.wx_room, 5, '0'); p = put_s(p, "  "); put_s(p, ysf.wx_name); text_fit(&f_small, 14, 126, t, C_CYAN, C_CARD, SAFE_W - 10); }
	}
	gfx_round(CARD_X, 172, CARD_W, 82, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 178, "CONNECT TO ROOM", C_DIM, C_CARD);
	if (wx_n) { p = put_u(t, wx_room_in, (int)wx_n, '0'); for (int i = wx_n; i < 5; i++) *p++ = '-'; *p = 0; }
	else put_s(t, "-----");
	gfx_text_c(&f_big, SAFE_W / 2, 196, t, wx_n ? C_TEXT : C_SEP, C_CARD);
	if (wx_n == 3) { p = put_s(t, "#: FCS00"); p = put_u(p, wx_room_in, 3, '0'); put_s(p, " by DTMF"); }
	else if (wx_n == 5) put_s(t, "#: this room ID");
	else put_s(t, "5 digits: a room   3: an FCS room");
	gfx_text_c(&f_tiny, SAFE_W / 2, 234, t, wx_n == 3 || wx_n == 5 ? C_CYAN : C_DIM, C_CARD);
	wx_seen = ysf.wx_seq;
}
void wiresx_open(void) { memset(WXL, 0, sizeof *WXL); ysf_wx_list = WXL; wx_view = 0; wxl_seen = 0; wx_start = 1; }
static void wiresx_ask(int kind, int start)
{
	if (start < 1) start = 1;
	if (!radio_ysf_wx(kind, (uint32_t)start, kind == 5 ? "FCS" : 0)) { ui_toast(radio_tx_why()); return; }
	WXL->n = 0; WXL->done = 0; WXL->seq++;
	wx_kind = kind; wx_start = start; wx_wait_ms = 0; wx_view = 1; ui_screen_list()->selected = 0;
	wiresx_draw(1);
}
static void wiresx_connect(uint32_t room)
{
	if (!radio_ysf_wx(2, room, 0)) { ui_toast(radio_tx_why()); return; }
	char t[32]; put_u(put_s(t, "Connecting to "), room, 5, '0'); ui_toast(t);
}
void wiresx_key(int k)
{
	if (k == K_P1 || k == K_P2) {		// the rooms: P1 all, P2 FCS; in the list P1 back 20, P2 the next 20
		if (!wx_view) { wiresx_ask(k == K_P1 ? 4 : 5, 1); return; }
		int s = WXL->done == 2 || !WXL->n ? wx_start : k == K_P2 ? wx_start + 20 : wx_start - 20;
		if (k == K_P2 && WXL->n && WXL->done != 2 && s > WXL->total) { ui_toast("The last rooms"); return; }
		wiresx_ask(wx_kind, s); return;
	}
	if (wx_view) {
		if (list_key(ui_screen_list(), k)) { wiresx_list_draw(); return; }
		if ((k == K_OK || k == K_HASH) && WXL->n) wiresx_connect(WXL->r[ui_screen_list()->selected < WXL->n ? ui_screen_list()->selected : 0].id);
		else if (k == K_STAR && radio_ysf_wx(3, 0, 0)) ui_toast("Disconnecting...");
		return;
	}
	if (k >= K_0 && k <= K_9) { if (wx_n < 5) { wx_room_in = wx_room_in * 10 + (uint32_t)(k - K_0); wx_n++; } wiresx_draw(0); return; }
	if (k == K_HASH && wx_n == 3) {		// an FCS room by DTMF: "A" and its three digits
		char d[5] = { 'A', (char)('0' + wx_room_in / 100), (char)('0' + wx_room_in / 10 % 10), (char)('0' + wx_room_in % 10), 0 };
		if (!radio_ysf_dtmf(d)) { ui_toast(radio_tx_why()); return; }
		ui_toast("Linking the FCS room..."); wx_n = 0; wx_room_in = 0; wiresx_draw(0); return;
	}
	int cmd = k == K_OK ? 1 : k == K_HASH ? 2 : k == K_STAR ? 3 : 0;
	if (!cmd) return;
	if (cmd == 2 && wx_n != 5) { ui_toast("5 digits: a room ID   3: FCS"); return; }
	if (!radio_ysf_wx(cmd, wx_room_in, 0)) { ui_toast(radio_tx_why()); return; }
	ui_toast(cmd == 1 ? "Searching the node..." : cmd == 2 ? "Connecting..." : "Disconnecting...");
	if (cmd == 2) { wx_n = 0; wx_room_in = 0; wiresx_draw(0); }
}
int wiresx_back(void)
{
	if (wx_view) { wx_view = 0; wiresx_draw(1); return 1; }
	if (!wx_n) return 0;
	wx_n--; wx_room_in /= 10; wiresx_draw(0); return 1;
}
void wiresx_tick(int ms)
{
	if (wx_view && !WXL->n && !WXL->done && wx_wait_ms < 20000 && (wx_wait_ms += ms) >= 20000) wiresx_draw(1);	// no answer
	if (WXL->seq != wxl_seen && wx_view) wiresx_draw(1);
	else if (ysf.wx_seq != wx_seen && !wx_view) wiresx_draw(0);
}
