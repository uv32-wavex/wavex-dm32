// SPDX-License-Identifier: GPL-3.0-or-later
#include "message_views.h"
#include "aprs_app.h"
#include "chrome.h"
#include "clock.h"
#include "dmr.h"
#include "draw.h"
#include "fonts.h"
#include "format.h"
#include "icons.h"
#include "iddb.h"
#include "inbox.h"
#include "launcher.h"
#include "list.h"
#include "mini.h"
#include "route.h"
#include "ui.h"

// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32, APRS+: MESSAGES > Inbox: everything received as text, newest first (inbox.c). New ones bright, read
// ones dimmed. OK: the message whole; there Up / Down the next one, #: open it where it came from (APRS messages, the
// Pager, Text; D-STAR and M17 on the home screen), Back: the list.
// The MESSAGES tile first lists Inbox, APRS messages, Pager and Text; Back from them comes back to it.

static int inb_view = -1;		// the message shown whole, or -1 the list
static uint32_t inbox_drawn_seq;	// inbox_seq when MESSAGES or the Inbox was drawn (the tick draws them again only for a new one)
static uint8_t msg_from;		// an app opened from MESSAGES: Back goes back there
static uint8_t inb_sure;		// clearing asked once: again does it
#define NMSGAPPS 6
#define MSG_CLEAR (NMSGAPPS - 1)	// not an app: empties the Inbox, OK twice
static const struct { const char *name, *what; uint8_t app; } msg_apps[NMSGAPPS] = {
	{ "Chats", "DMR, by person or talk group", A_CHATS },
	{ "Inbox", "Everything received, newest first", A_INBOX }, { "APRS messages", "To you, and bulletins", A_APRS },
	{ "Pager", "POCSAG and FLEX pages", A_PAGER }, { "Text", "DMR and WaveX texts", A_TEXT }, { "Clear inbox", "Deletes everything in the Inbox", A_NONE } };
static void msg_row(int i, char *a, char *b)
{
	char *p = put_s(a, i == MSG_CLEAR && inb_sure ? "OK again: clear" : msg_apps[i].name); put_s(b, ">");
	if (i == MSG_CLEAR) { put_u(b, (uint32_t)ninbox, 1, ' '); return; }
	int u = msg_apps[i].app == A_INBOX ? inbox_unread() : msg_apps[i].app == A_CHATS ? chats_unread() : 0;
	if (u) { p = put_s(p, "  ("); p = put_u(p, (uint32_t)u, 1, ' '); put_s(p, " new)"); }
}
void msgs_draw(void)
{
	inbox_drawn_seq = inbox_seq;
	if (ui_screen_list()->row != msg_row || ui_screen_list()->count != NMSGAPPS) list_set(ui_screen_list(), NMSGAPPS, 0, msg_row);
	list_draw(ui_screen_list(), "Messages", msg_apps[ui_screen_list()->selected < NMSGAPPS ? ui_screen_list()->selected : 0].what);
}
static int inb_wrap(const char *s, char out[4][56])	// word wrap for the small font, 188 pixels, up to 4 lines
{
	int n = 0, len = (int)strlen(s), i = 0;
	while (i < len && n < 4) {
		while (s[i] == ' ') i++;
		int end = i, brk = -1; char ln[56];
		while (end < len && end - i < 54) {
			memcpy(ln, s + i, (size_t)(end - i + 1)); ln[end - i + 1] = 0;
			if (gfx_text_w(&f_small, ln) > 188) break;
			if (s[end] == ' ') brk = end;
			end++;
		}
		if (end < len && brk > i && n < 3) end = brk;
		memcpy(out[n], s + i, (size_t)(end - i)); out[n][end - i] = 0;
		n++; i = end;
	}
	return n;
}
// 1.6: a DMR sender by its callsign and name when the radio's ID list has it, as the text banner shows it (else the ID
// and its country); every other kind as it came
static char *inb_put_from(char *p, const inbox_t *m, int full)	// full: the message opened (else a list row: the callsign only)
{
	if (m->type == IN_DMR && m->from[0] >= '0' && m->from[0] <= '9') {
		uint32_t id = 0; for (const char *q = m->from; *q >= '0' && *q <= '9'; q++) id = id * 10 + (uint32_t)(*q - '0');
		char c[8], n[16];
		if (full) return put_caller(p, id, 0);
		if (iddb_find(id, c, n)) return put_s(p, c);
	}
	return put_s(p, m->from[0] ? m->from : "?");
}
static void inb_row(int i, char *a, char *b)	// 1.6: who, then the message on two lines (tall rows); its kind and time on the right
{
	char *p = inb_put_from(a, &inbox[i], 0); *p++ = '\n'; put_s(p, inbox[i].text);
	p = put_s(b, inbox_type_name(inbox[i].type)); p = put_s(p, " "); put_hm(p, inbox[i].hour, inbox[i].minute);	// 1.7: 12 or 24 h as the clock
}
static void inb_list(void)
{
	uint32_t dim = 0; for (int i = 0; i < ninbox && i < 32; i++) if (!inbox[i].unread) dim |= 1u << i;
	if (ui_screen_list()->row != inb_row || ui_screen_list()->count != ninbox) list_set(ui_screen_list(), ninbox, ui_screen_list()->row == inb_row ? ui_screen_list()->selected : 0, inb_row);
	ui_screen_list()->small = 1; ui_screen_list()->dimmed = dim; list_tall(ui_screen_list());
}
void inbox_draw(int full)
{
	char t[80], *p;
	inbox_drawn_seq = inbox_seq;
	if (inb_view >= 0 && inb_view < ninbox) {
		const inbox_t *m = &inbox[inb_view];
		inbox_read(inb_view);
		app_title(inbox_type_name(m->type));
		gfx_fill(0, 50, SAFE_W, 230, C_BG);
		gfx_round(CARD_X, 52, CARD_W, 190, 14, C_CARD, C_BG);
		{ char fr[40]; inb_put_from(fr, m, 1); text_fit(&f_med, 16, 62, fr, C_CYAN, C_CARD, 146); }	// (1.6: clear of the time on the right)
		put_hm(t, m->hour, m->minute);	// 1.7: as the clock
		gfx_text_r(&f_small, 204, 66, t, C_DIM, C_CARD);
		char ln[4][56]; int n = inb_wrap(m->text, ln);
		for (int k = 0; k < n; k++) gfx_text(&f_small, 16, 100 + 26 * k, ln[k], C_TEXT, C_CARD);
		p = put_u(t, (uint32_t)(inb_view + 1), 1, ' '); p = put_s(p, " of "); put_u(p, (uint32_t)ninbox, 1, ' ');
		gfx_text_c(&f_tiny, SAFE_W / 2, 222, t, C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, m->type == IN_DSTAR || m->type == IN_M17 ? "#: home   *: delete" : "#: open in app   *: delete", C_DIM, C_BG);
		return;
	}
	inb_view = -1;
	if (!ninbox) {
		app_title("Inbox");
		gfx_fill(0, 50, SAFE_W, 230, C_BG);
		empty_card(IC_MAIL, C_BLUE, "No messages yet", "APRS, pager, DMR, WaveX, D-STAR, M17");
		return;
	}
	inb_list();
	int u = inbox_unread();
	p = put_s(t, "Inbox"); if (u) { p = put_s(p, "  "); p = put_u(p, (uint32_t)u, 1, ' '); put_s(p, " new"); }
	if (full && !ui_app_repainting()) gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG);
	list_draw(ui_screen_list(), t, inb_sure ? "# again: delete all" : "OK: open   #: clear all");	// 1.6: each row shows its kind and time
	(void)full;
}
void inbox_key(int k)
{
	if (inb_view >= 0) {
		if (k == K_UP || k == K_DOWN) { int n = inb_view + (k == K_DOWN ? 1 : -1); if (n >= 0 && n < ninbox) { inb_view = n; inbox_draw(1); } return; }
		if (k == K_STAR) { inbox_delete(inb_view); inb_view = -1; ui_screen_list()->row = 0; inbox_draw(1); return; }
		if (k == K_HASH) {
			int ty = inbox[inb_view].type, was = inb_view; inb_view = -1;
			if (ty == IN_APRS) { open_app(A_APRS); msg_from = 1; aprs_open_msgs(); }
			else if (ty == IN_POCSAG || ty == IN_FLEX) { open_app(A_PAGER); msg_from = 1; }
			else if (ty == IN_DMR) { chats_open_dmr(inbox[was].from, inbox[was].text); msg_from = 1; }	// its chat (chats.inc)
			else if (ty == IN_WAVEX) { open_app(A_TEXT); msg_from = 1; }
			else { ui_open_home(); }
		}
		return;
	}
	if (!ninbox) return;
	if (k == K_HASH) {
		if (inb_sure) { inbox_clear(); ui_screen_list()->row = 0; }
		inb_sure = !inb_sure; inbox_draw(1); return;
	}
	if (inb_sure) { inb_sure = 0; inbox_draw(0); }
	if (k == K_UP || k == K_DOWN) { list_key(ui_screen_list(), k); return; }	// (list_key draws the rows it changes: no blink)
	if (k == K_OK) { inb_view = ui_screen_list()->selected; inbox_draw(1); }
}
static void msgs_open(int i)
{
	int a = msg_apps[i].app;
	open_app(a);
	msg_from = 1;
	if (a == A_APRS) aprs_open_msgs();
}
void msgs_back(ui_app_t app)	// back to MESSAGES, on that app's row
{
	int i = 0; while (i < NMSGAPPS - 1 && msg_apps[i].app != app) i++;
	open_app(A_MSGS); list_set(ui_screen_list(), NMSGAPPS, i, msg_row); msgs_draw();
}
int inbox_back(void) { inb_sure = 0; if (inb_view < 0) return 0; inb_view = -1; ui_screen_list()->row = 0; inbox_draw(1); return 1; }

void msgs_key(int k)
{
	if (k == K_OK && ui_screen_list()->selected == MSG_CLEAR) {
		if (inb_sure) inbox_clear();
		inb_sure = !inb_sure && ninbox; msgs_draw(); return;
	}
	if (inb_sure) { inb_sure = 0; msgs_draw(); }
	if (k == K_UP || k == K_DOWN) { if (list_key(ui_screen_list(), k)) list_hint(ui_screen_list(), msg_apps[ui_screen_list()->selected < NMSGAPPS ? ui_screen_list()->selected : 0].what); return; }	// (only the rows and the line under them)
	if (k == K_OK || (k >= K_1 && k <= K_5)) { int i = k == K_OK ? ui_screen_list()->selected : k - K_1; if (i < MSG_CLEAR) msgs_open(i); }
	return;
}

void msgs_reset_origin(void) { msg_from = 0; }

int msgs_should_return(ui_app_t app)
{
	return app == A_INBOX || app == A_CHATS ||
	       (msg_from && (app == A_APRS || app == A_PAGER || app == A_TEXT));
}

void msgs_publish_clock(uint32_t ms)
{
	static uint32_t up_ms, seen;
	up_ms += ms;
	inbox_clock(rv.hour, rv.minute, up_ms / 60000u);
	dmr_clock_min = (uint16_t)(rv.hour * 60 + rv.minute);
	if (inbox_seq == seen) return;
	seen = inbox_seq;
	if (ui_screen_current() == S_APPS) apps_draw();
	else if (inbox_seq != inbox_drawn_seq) {
		if (ui_is_app(A_INBOX)) inbox_draw(1);
		else if (ui_is_app(A_MSGS)) msgs_draw();
	}
}
