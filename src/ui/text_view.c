// SPDX-License-Identifier: GPL-3.0-or-later
#include "gps.h"
#include "geo.h"
#include "message_views.h"
#include "chans.h"
#include "chrome.h"
#include "contacts.h"
#include "dmr.h"
#include "draw.h"
#include "fonts.h"
#include "format.h"
#include "icons.h"
#include "inbox.h"
#include "list.h"
#include "mini.h"
#include "radio.h"
#include "route.h"
#include "settings.h"
#include "ui.h"
#include "wxtext.h"

// ---- Text: DMR texts in DMR, WaveX texts (UV-32 / AR-5RM) otherwise; multi-tap typing ----
static char tx_comp[51]; static int tx_clen, tx_tapkey = -1, tx_tapi; static uint32_t tx_tap_ms;
// the line being typed (Text, Chats): its rounded box painted once, the end of the text and the cursor in it (typing
// redraws only this, not the texts above)
static void compose_draw(const char *empty)
{
	const char *s = tx_comp;
	while (*s && gfx_text_w(&f_small, s) > 190) s++;
	int w = gfx_text_w(&f_small, s);
	gfx_item_t it[2] = { { &f_small, 14, 262, tx_clen ? C_TEXT : C_DIM, tx_clen ? s : empty }, { &f_small, (int16_t)(14 + w), 261, C_BLUE, "|" } };
	gfx_text_round(CARD_X, 256, CARD_W, 32, 12, C_CARD, C_BG, it, tx_clen ? 2 : 1);
}
void text_compose(const char *s)
{
	for (tx_clen = 0; s[tx_clen] && tx_clen < 50; tx_clen++) tx_comp[tx_clen] = s[tx_clen];
	tx_comp[tx_clen] = 0; tx_tapkey = -1;
}
void text_draw(int full)
{
	char t[80], *p;
	int dmr = rv.mode == 1;
	if (full) {
		{ char tt[80], *tp = put_freq(tt, rv.hz, 3); put_s(tp, dmr ? " DMR" : " MHz"); app_title(tt); }	// the frequency texts go out on, not just "Text"
		gfx_text_c(&f_tiny, SAFE_W / 2, 294, dmr ? (radio_dst_group() ? "OK: send to the talk group   *: delete" : "OK: send to the private ID   *: delete") : "OK send   * # delete   P1 P2 quick texts", C_DIM, C_BG);	// 1.7 (GitHub #75): a private channel's
	}
	gfx_fill(0, 50, SAFE_W, 200, C_BG);
	if (!dmr && wxt.syncs) {		// what the receiver made of what it heard (for checking with another radio)
		p = put_s(t, "Heard "); p = put_u(p, wxt.syncs, 1, ' '); p = put_s(p, "   good "); p = put_u(p, wxt.good, 1, ' ');
		p = put_s(p, "   bad "); put_u(p, wxt.bad, 1, ' ');
		gfx_text_c(&f_tiny, SAFE_W / 2, 50, t, C_DIM, C_BG);
	}
	int y = 246;
	int n = dmr ? dmr_nmsg : wxt.n;
	if (!n) {
		empty_card_at(60, IC_CHAT, C_GREEN, "No texts yet", dmr ? "Texts to and from this talk group" : "Texts with WaveX UV-32 and",
			      dmr ? "show up here" : "AR-5RM radios on this frequency");
	}
	for (int i = n - 1; i >= 0 && y > 60; i--) {
		const char *s; int mine, st = 0;
		if (dmr) { s = dmr_msgs[i].text; mine = dmr_msgs[i].mine; }
		else { s = wxt.log[i].t; mine = wxt.log[i].st != WX_GOT; st = wxt.log[i].st; }
		char ln[3][52];
		int lines = text_wrap(s, ln), w = 0;
		for (int l = 0; l < lines; l++) { int lw = gfx_text_w(&f_tiny, ln[l]); if (lw > w) w = lw; }
		w += 16;
		int h = lines * 16 + 8;
		if (mine && !dmr) {
			const char *cap = st == WX_OK ? "Delivered" : st == WX_FAIL ? "Not delivered" : "Sending...";
			gfx_text_r(&f_tiny, 214, y - 12, cap, st == WX_FAIL ? C_RED : C_DIM, C_BG);
			y -= 14;
		} else if (!mine) {
			p = put_s(t, "From ");
			if (dmr) put_u(p, dmr_msgs[i].src, 1, ' '); else put_u(p, wxt.log[i].from, 1, ' ');
			gfx_text(&f_tiny, 10, y - 12, t, C_DIM, C_BG);
			y -= 14;
		}
		y -= h;
		if (y < 68) break;
		int x = mine ? 214 - w : 6;
		gfx_round(x, y, w, h, 10, mine ? C_BLUE : C_GROUP, C_BG);
		for (int l = 0; l < lines; l++) gfx_text(&f_tiny, x + 8, y + 4 + l * 16, ln[l], mine ? C_WHITE : C_TEXT, mine ? C_BLUE : C_GROUP);
		y -= 6;
	}
	compose_draw(dmr ? "Type a DMR text" : "Type a text");
}
void text_key(int k)
{
	if (k >= K_0 && k <= K_9) {
		int d = k - K_0;
		const char *set = taps[d];
		int n = (int)strlen(set);
		if (d == tx_tapkey && tx_tap_ms < 1000 && tx_clen) { tx_tapi = (tx_tapi + 1) % n; tx_comp[tx_clen - 1] = set[tx_tapi]; }
		else if (tx_clen < 50) { tx_tapi = 0; tx_comp[tx_clen++] = set[0]; tx_comp[tx_clen] = 0; }
		tx_tapkey = d; tx_tap_ms = 0;
		compose_draw("");	// (only the line typed: the texts above don't blink)
		return;
	}
	tx_tapkey = -1;
	if (k == K_P1 || k == K_P2) {		// quick texts, one after another
		// EA7JRS: the common replies, plus ham standard messages (Q codes) like the FT5D's GM set
		static const char *const quick[] = { "OK", "YES", "NO", "73", "ON MY WAY", "CALL ME", "WHERE ARE YOU?", "BE RIGHT BACK", "ALL GOOD",
			"QRZ?", "QRL?", "QSY", "QRX", "QRT", "QRV", "THANKS", "URGENT" };
		// 1.8 (#189): after them, "MY POSITION": your grid locator and position from the GPS ("POS JO62QM 52.5231N 13.4123E")
		static int qi = -1; int nq = (int)(sizeof quick / sizeof quick[0]) + 1;
		qi = k == K_P2 ? (qi + 1) % nq : (qi + nq - 1) % nq;
		if (qi == nq - 1) {
			if (!gps.fix) { tx_comp[0] = 0; tx_clen = 0; compose_draw(""); ui_toast("My position: needs a GPS fix"); return; }
			char *p = put_s(tx_comp, "POS "), g[10];
			geo_locator(gps.lat_e5, gps.lon_e5, 6, g); for (int i = 0; g[i]; i++) *p++ = g[i] >= 'a' && g[i] <= 'z' ? (char)(g[i] - 32) : g[i];
			*p++ = ' ';
			p = put_pos(p, gps.lat_e5, gps.lon_e5);
			if (p - tx_comp > 50) { tx_comp[50] = 0; p = tx_comp + 50; }
		} else strcpy(tx_comp, quick[qi]);
		tx_clen = (int)strlen(tx_comp);
		compose_draw(""); return;
	}
	if ((k == K_STAR || k == K_HASH) && tx_clen) { tx_comp[--tx_clen] = 0; compose_draw(rv.mode == 1 ? "Type a DMR text" : "Type a text"); return; }	// both delete (the polarity finds itself)
	if (k == K_OK && tx_clen) {
		// keypad letters are upper case; the other radios show them as typed
		if (radio_text_send(tx_comp)) { tx_clen = 0; tx_comp[0] = 0; text_draw(0); }
		else ui_toast(radio_tx_why()[0] ? radio_tx_why() : "Still sending the last one");
		return;
	}
}


static uint8_t chat_from_ct;
// iMessage style: one per person (private texts, either way) or talk group, newest first, with the unread ones bright.
// "+ New message" on top picks who: a number typed (7 digits or more: a person, else a talk group), this channel's
// destination, or one of your contacts. A chat shows its bubbles (yours on the right, with Sending / Sent / Not sent;
// in a talk group, who wrote each), and the text being typed at the bottom (multi-tap): OK sends it to that person or
// talk group on the DMR channel in use, its frequency, color code and slot; the channel's own destination stays.
// Contacts' 0 (on the DMR page: a contact or the last caller) opens the chat with them, the Inbox's # the chat a DMR
// text came in. Kept in RAM for now.

enum { CHV_LIST, CHV_CHAT, CHV_NEW };
#define NCHATS 16
static uint8_t chv, chat_grp, chat_keep;		// the view; the chat open is a talk group; open_app keeps the view (chat_from_ct: opened from Contacts)
static uint32_t chat_peer;				// the person or talk group of the chat open
static uint32_t chat_drawn_seq;			// dmr_msg_seq when the chat or the list was drawn
static int chat_scroll;					// texts skipped from the newest (Up shows older ones)
static char nw_buf[10];					// "+ New message": the number typed
static struct { uint32_t peer; uint8_t group, unread; int16_t last; } cht[NCHATS];
static int ncht;

static int starts(const char *s, const char *p) { while (*p && *s == *p) { s++; p++; } return !*p; }	// (the Inbox keeps 53 characters)
static uint32_t msg_peer(const dmr_msg_t *m) { return m->group || m->mine ? m->dst : m->src; }	// who the chat is with
static int in_chat(const dmr_msg_t *m, uint32_t peer, int group) { return msg_peer(m) == peer && (m->group != 0) == (group != 0); }
static void chats_build(void)		// the chats, newest first, from the texts kept
{
	ncht = 0;
	for (int i = dmr_nmsg - 1; i >= 0; i--) {
		const dmr_msg_t *m = &dmr_msgs[i];
		uint32_t p = msg_peer(m); int g = m->group != 0, k;
		for (k = 0; k < ncht; k++) if (cht[k].peer == p && cht[k].group == g) break;
		if (k == ncht) { if (ncht == NCHATS) continue; cht[k].peer = p; cht[k].group = (uint8_t)g; cht[k].unread = 0; cht[k].last = (int16_t)i; ncht++; }
		if (m->unread && !m->mine && cht[k].unread < 99) cht[k].unread++;
	}
}
int chats_unread(void) { int n = 0; for (int i = 0; i < dmr_nmsg; i++) n += dmr_msgs[i].unread && !dmr_msgs[i].mine; return n; }
static char *put_hhmm(char *p, uint16_t at) { p = put_u(p, (uint32_t)(at / 60 % 24), 1, ' '); *p++ = ':'; return put_u(p, (uint32_t)(at % 60), 2, '0'); }
static char *put_peer(char *p, uint32_t peer, int group)	// a contact's name, else the callsign (a person) or "TG 214"
{
	if (group) {
		contact_t c;
		if (contacts_find(peer, &c) >= 0 && c.name[0] && !c.priv) return put_s(p, c.name);
		p = put_s(p, "TG "); return put_u(p, peer, 1, ' ');
	}
	return put_who(p, peer);
}

// ---- the list of chats ----
static void chat_row(int i, char *a, char *b)
{
	if (i == 0) { put_s(a, "+ New message\nA contact, this channel or a number"); return; }
	if (i - 1 >= ncht) return;
	const dmr_msg_t *m = &dmr_msgs[cht[i - 1].last];
	char *p = put_peer(a, cht[i - 1].peer, cht[i - 1].group);
	*p++ = '\n'; if (m->mine) p = put_s(p, m->st == DMR_ST_FAILED ? "Not sent: " : "You: ");
	put_s(p, m->text);
	if (cht[i - 1].unread) { p = put_u(b, cht[i - 1].unread, 1, ' '); put_s(p, " new"); }
	else put_hhmm(b, m->at);
}
static void chats_list(int sel)
{
	uint32_t dim = 0;
	chats_build();
	for (int k = 0; k < ncht && k < 31; k++) if (!cht[k].unread) dim |= 1u << (k + 1);
	list_set(ui_screen_list(), ncht + 1, sel <= ncht ? sel : ncht, chat_row);
	ui_screen_list()->small = 1; ui_screen_list()->dimmed = dim; list_tall(ui_screen_list());
}

// ---- a chat ----
static void chat_seen(void)		// the chat open is read: in the Inbox too
{
	for (int i = 0; i < dmr_nmsg; i++) {
		dmr_msg_t *m = &dmr_msgs[i];
		if (!m->unread || !in_chat(m, chat_peer, chat_grp)) continue;
		m->unread = 0;
		char f[12]; put_u(f, m->src, 1, ' ');
		for (int j = 0; j < ninbox; j++)
			if (inbox[j].type == IN_DMR && !strcmp(inbox[j].from, f) && starts(m->text, inbox[j].text)) inbox_read(j);
	}
}
static uint32_t chat_via_sig(void) { return rv.hz ^ (uint32_t)rv.mode << 28 ^ (uint32_t)rv.ts << 24 ^ (uint32_t)rv.name[0] << 16 ^ (uint32_t)rv.name[1]; }
static void chat_via(void)		// under the title: the channel (or VFO), frequency and slot the texts go out on
{
	char t[80], *p;
	int ok = radio_dmr_in_use();
	if (!ok) p = put_s(t, "Not on DMR: texts can't go out");
	else {
		p = put_s(t, "Via "); p = put_s(p, radio_is_vfo() ? "VFO" : rv.name); p = put_s(p, "  ");
		p = put_freq(p, rv.hz, 3); p = put_s(p, "  TS"); put_u(p, rv.ts ? rv.ts : 1, 1, ' ');
	}
	gfx_text_box(&f_tiny, 0, 46, SAFE_W, 16, (SAFE_W - gfx_text_w(&f_tiny, t)) / 2, 0, t, ok ? C_DIM : C_ORANGE, C_BG);
}
static void chat_draw(int full)
{
	char t[80], *p;
	if (full) {
		char nm[40]; put_peer(nm, chat_peer, chat_grp); app_title(nm);	// (it clears the screen first)
	}
	chat_seen();
	chat_drawn_seq = dmr_msg_seq;	// (the tick draws it again only when a text comes in or yours is sent)
	chat_via();
	gfx_fill(0, 62, SAFE_W, 192, C_BG);
	int idx[DMR_NMSG], n = 0;
	for (int i = 0; i < dmr_nmsg; i++) if (in_chat(&dmr_msgs[i], chat_peer, chat_grp)) idx[n++] = i;
	if (chat_scroll > n - 1) chat_scroll = n > 0 ? n - 1 : 0;
	if (!n) {
		p = put_s(t, chat_grp ? "To talk group " : "To ID "); put_u(p, chat_peer, 1, ' ');
		empty_card_at(68, IC_CHAT, C_GREEN, "No texts yet", "Type below, OK sends it", t);
	}
	int y = 250;
	for (int j = n - 1 - chat_scroll; j >= 0 && y > 76; j--) {
		const dmr_msg_t *m = &dmr_msgs[idx[j]];
		char ln[3][52];
		int lines = text_wrap(m->text, ln), w = 0;
		for (int l = 0; l < lines; l++) { int lw = gfx_text_w(&f_tiny, ln[l]); if (lw > w) w = lw; }
		w += 16;
		int h = lines * 16 + 8;
		if (m->mine) {		// the time, and how it went
			p = put_hhmm(t, m->at); p = put_s(p, "  ");
			put_s(p, m->st == DMR_ST_FAILED ? "Not sent" : m->st == DMR_ST_SENT ? "Sent" : "Sending...");
			if (y - 12 - h < 64) break;
			gfx_text_r(&f_tiny, 214, y - 12, t, m->st == DMR_ST_FAILED ? C_RED : C_DIM, C_BG);
		} else {		// in a talk group, who wrote it
			p = t; if (chat_grp) { p = put_who(p, m->src); p = put_s(p, "  "); }
			put_hhmm(p, m->at);
			if (y - 12 - h < 64) break;
			gfx_text(&f_tiny, 10, y - 12, t, C_DIM, C_BG);
		}
		y -= 14 + h;
		int x = m->mine ? 214 - w : 6;
		gfx_round(x, y, w, h, 10, m->mine ? (m->st == DMR_ST_FAILED ? C_RED : C_BLUE) : C_GROUP, C_BG);
		for (int l = 0; l < lines; l++) gfx_text(&f_tiny, x + 8, y + 4 + l * 16, ln[l], m->mine ? C_WHITE : C_TEXT, m->mine ? (m->st == DMR_ST_FAILED ? C_RED : C_BLUE) : C_GROUP);
		y -= 6;
	}
	compose_draw("Type a text");
	const char *h = chat_scroll ? "Down: newer   OK: send   *: delete" : n > 1 ? "OK: send   *: delete   Up: older" : "OK: send   *: delete";
	gfx_text_box(&f_tiny, 0, 290, SAFE_W, SAFE_H - 290, (SAFE_W - gfx_text_w(&f_tiny, h)) / 2, 4, h, C_DIM, C_BG);
}
static void chat_open(uint32_t peer, int group)
{
	chat_peer = peer; chat_grp = (uint8_t)(group != 0); chat_scroll = 0; chv = CHV_CHAT;
	tx_clen = 0; tx_comp[0] = 0; tx_tapkey = -1;
	chat_draw(1);
}
static void chat_key(int k)
{
	if (k >= K_0 && k <= K_9) {		// multi-tap, as in Text
		int d = k - K_0; const char *set = taps[d]; int n = (int)strlen(set);
		if (d == tx_tapkey && tx_tap_ms < 1000 && tx_clen) { tx_tapi = (tx_tapi + 1) % n; tx_comp[tx_clen - 1] = set[tx_tapi]; }
		else if (tx_clen < 50) { tx_tapi = 0; tx_comp[tx_clen++] = set[0]; tx_comp[tx_clen] = 0; }
		tx_tapkey = d; tx_tap_ms = 0;
		if (chat_scroll) { chat_scroll = 0; chat_draw(0); } else compose_draw("");	// (only the line typed: the texts above don't blink)
		return;
	}
	tx_tapkey = -1;
	if (k == K_UP) { chat_scroll++; chat_draw(0); return; }
	if (k == K_DOWN) { if (chat_scroll) chat_scroll--; chat_draw(0); return; }
	if ((k == K_STAR || k == K_HASH) && tx_clen) { tx_comp[--tx_clen] = 0; compose_draw("Type a text"); return; }
	if (k == K_OK && tx_clen) {
		if (radio_text_send_to(tx_comp, chat_peer, chat_grp)) { tx_clen = 0; tx_comp[0] = 0; chat_scroll = 0; chat_draw(0); }
		else ui_toast(radio_tx_why()[0] ? radio_tx_why() : "Can't send now");
	}
}

// ---- + New message: who to ----
static int nw_rows(void) { return 2 + contacts_count(); }
static uint32_t nw_num(void) { uint32_t v = 0; for (int i = 0; nw_buf[i]; i++) v = v * 10 + (uint32_t)(nw_buf[i] - '0'); return v; }
static void nw_row(int i, char *a, char *b)
{
	char *p;
	if (i == 0) {
		if (!nw_buf[0]) { put_s(a, "Type a number"); put_s(b, "ID or TG"); return; }
		p = put_s(a, "To "); put_s(p, nw_buf);
		put_s(b, strlen(nw_buf) >= 7 ? "Private" : "Talk group");
		return;
	}
	if (i == 1) { put_s(a, "This channel"); p = radio_dst_group() ? put_s(b, "TG ") : b; put_u(p, rv.tg, 1, ' '); return; }
	contact_t c;
	if (!contacts_get(i - 2, &c)) return;
	put_s(a, c.name[0] ? c.name : "?");
	if (c.priv) put_s(b, "Private"); else { p = put_s(b, "TG "); put_u(p, c.id, 1, ' '); }
}
static void nw_draw(void) { list_draw(ui_screen_list(), "New message", nw_buf[0] ? "OK: open the chat   Back: delete" : "OK: open the chat   0-9: a number"); }
static void nw_open(void) { chv = CHV_NEW; nw_buf[0] = 0; list_set(ui_screen_list(), nw_rows(), 2 < nw_rows() ? 2 : 1, nw_row); nw_draw(); }
static void nw_key(int k)
{
	if (k >= K_0 && k <= K_9) {
		int n = (int)strlen(nw_buf);
		uint32_t v = nw_num() * 10 + (uint32_t)(k - K_0);
		if (v > 16777215u || n >= 8) { ui_toast("DMR IDs go up to 16777215"); return; }
		if (!n && k == K_0) return;
		nw_buf[n] = (char)('0' + k - K_0); nw_buf[n + 1] = 0;
		if (ui_screen_list()->selected != 0) { ui_screen_list()->selected = 0; ui_screen_list()->top = 0; list_rows(ui_screen_list()); } else list_row(ui_screen_list(), 0);
		list_hint(ui_screen_list(), "OK: open the chat   Back: delete");
		return;
	}
	if (k == K_UP || k == K_DOWN) { list_key(ui_screen_list(), k); return; }
	if (k != K_OK) return;
	if (ui_screen_list()->selected == 0) { if (nw_buf[0]) chat_open(nw_num(), strlen(nw_buf) < 7); return; }
	if (ui_screen_list()->selected == 1) { if (rv.tg) chat_open(rv.tg, radio_dst_group()); return; }
	contact_t c;
	if (contacts_get(ui_screen_list()->selected - 2, &c)) chat_open(c.id, !c.priv);
}

// ---- the app ----
void chats_draw(void)
{
	if (chv == CHV_CHAT) { chat_draw(1); return; }
	if (chv == CHV_NEW) { nw_draw(); return; }
	chats_list(ui_screen_list()->row == chat_row ? ui_screen_list()->selected : 0);
	chat_drawn_seq = dmr_msg_seq;
	char t[40], *p = put_s(t, "Chats");
	int u = chats_unread(); if (u) { p = put_s(p, "  "); p = put_u(p, (uint32_t)u, 1, ' '); put_s(p, " new"); }
	list_draw(ui_screen_list(), t, ncht ? "OK: open   Up Dn: the chats" : "OK: a new message");
}
void chats_key(int k)
{
	if (chv == CHV_CHAT) { chat_key(k); return; }
	if (chv == CHV_NEW) { nw_key(k); return; }
	if (k == K_UP || k == K_DOWN) { list_key(ui_screen_list(), k); return; }
	if (k != K_OK) return;
	if (ui_screen_list()->selected == 0) { nw_open(); return; }
	if (ui_screen_list()->selected - 1 < ncht) chat_open(cht[ui_screen_list()->selected - 1].peer, cht[ui_screen_list()->selected - 1].group);
}
int chats_back(void)		// 1 when Back stays in Chats
{
	if (chv == CHV_NEW && nw_buf[0]) { nw_buf[strlen(nw_buf) - 1] = 0; list_row(ui_screen_list(), 0); if (!nw_buf[0]) nw_draw(); return 1; }
	if (chv == CHV_CHAT && tx_clen) { tx_comp[--tx_clen] = 0; compose_draw("Type a text"); return 1; }
	if (chv == CHV_CHAT && chat_from_ct) { chat_from_ct = 0; open_app(A_CONTACTS); return 1; }
	if (chv != CHV_LIST) { int sel = 0; chv = CHV_LIST; chats_build(); for (int k = 0; k < ncht; k++) if (cht[k].peer == chat_peer && cht[k].group == chat_grp) sel = k + 1; ui_screen_list()->row = 0; chats_list(sel); chats_draw(); return 1; }
	return 0;
}
static void chats_with(uint32_t peer, int group)	// open Chats on this person's or talk group's chat
{
	chat_peer = peer; chat_grp = (uint8_t)(group != 0); chat_scroll = 0; chv = CHV_CHAT;
	tx_clen = 0; tx_comp[0] = 0; tx_tapkey = -1;
	chat_keep = 1; open_app(A_CHATS);	// (it draws the chat)
}
void chats_open_dmr(const char *from, const char *text)	// the Inbox's #: the chat a DMR text came in
{
	uint32_t id = 0; for (const char *q = from; *q >= '0' && *q <= '9'; q++) id = id * 10 + (uint32_t)(*q - '0');
	for (int i = dmr_nmsg - 1; i >= 0; i--) {
		const dmr_msg_t *m = &dmr_msgs[i];
		if (!m->mine && m->src == id && starts(m->text, text)) { chats_with(msg_peer(m), m->group); return; }
	}
	chats_with(id, 0);
}


void chats_open_contact(uint32_t peer, int group)
{
	chat_from_ct = 1;
	chats_with(peer, group);
}

void chats_enter(void)
{
	if (!chat_keep) {
		chv = CHV_LIST;
		ui_screen_list()->row = 0;
		chat_from_ct = 0;
	}
	chat_keep = 0;
}

void text_elapsed(uint32_t ms) { tx_tap_ms += ms; }

void text_and_chats_refresh(void)
{
	{ static uint32_t ts1, ts2; if (ui_is_app(A_TEXT) && (wxt.seq != ts1 || dmr_msg_seq != ts2)) { ts1 = wxt.seq; ts2 = dmr_msg_seq; text_draw(0); } }
	if (ui_is_app(A_CHATS) && dmr_msg_seq != chat_drawn_seq && chv != CHV_NEW) { if (chv == CHV_CHAT) chat_draw(0); else chats_draw(); }	// Chats: a text in, or yours sent
	{ static uint32_t vs; if (ui_is_app(A_CHATS) && chv == CHV_CHAT && chat_via_sig() != vs) { vs = chat_via_sig(); chat_via(); } }	// another channel: says where texts go now
}
