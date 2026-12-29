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

static int tool_i;

// ---- Tools and the extra tools: a scrolling Tools list; Signal graph, Tone scan, Morse; the repeater helpers
// (reverse, talkaround) as Tools rows.

enum { T_GRAPH, T_TONE, T_REV, T_TALK, T_MORSE, T_SMETER, T_WAYPT, T_DTMF, T_NET, T_TRACK, T_FCOUNT, T_VOR, T_FIND, T_REF, T_LIGHT, T_SAVE, T_CLONE, T_CHECK, T_ABOUT, NTOOL };
static const ui_text_id_t tool_name[NTOOL] = {
	TXT_GRAPH_TITLE, TXT_TOOLS_TONE, TXT_VAL_REVERSE, TXT_VAL_TALKAROUND, TXT_TOOLS_MORSE,
	TXT_SMETER_TITLE, TXT_TOOLS_WAYPOINTS, TXT_DTMF_TITLE, TXT_TOOLS_NETWORK, TXT_TOOLS_TRACK,
	TXT_FCOUNT_TITLE, TXT_VOR_IDENT_TITLE, TXT_TOOLS_FIND, TXT_TOOLS_REFERENCE, TXT_TOOLS_LIGHT,
	TXT_TOOLS_SAVE, TXT_TOOLS_CLONE, TXT_TOOLS_RADIO_CHECK, TXT_TOOLS_ABOUT };	// (EA7JRS: WIRES-X, Reflectors and DMR check are in the DV tile, SSDV images in IMAGES)
static void tool_row(int i, char *a, char *b)
{
	put_s(a, ui_tr(tool_name[i]));
	if (i == T_REV) put_s(b, radio_repeater_mode_get() == 1 ? ui_tr(TXT_VAL_ON) : ui_tr(TXT_VAL_OFF));
	else if (i == T_TALK) put_s(b, radio_repeater_mode_get() == 2 ? ui_tr(TXT_VAL_ON) : ui_tr(TXT_VAL_OFF));
	else put_s(b, ">");
}
void tools_list(void) { list_set(ui_screen_list(), NTOOL, tool_i, tool_row); }
void tools_draw(void)
{
	char t[80], *p = put_s(t, ui_tr(TXT_TOOLS_BATTERY_PREFIX));
	if (rv.battery_mv) { p = put_fix(p, rv.battery_mv / 10, 2); p = put_s(p, " V, "); p = put_u(p, rv.battery, 1, ' '); put_s(p, "%"); }
	else put_s(p, "--");
	list_draw(ui_screen_list(), ui_tr(TXT_TOOLS_TITLE), t);
}

// ---- EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): the DV home tile gathers the digital voice apps: P25 trunking,
// the reflectors, WIRES-X rooms and the DMR check. Back from each goes back to DV, on its row ----
static const struct { ui_text_id_t name, what; uint8_t app; } dv_apps[4] = {
	{ TXT_TOOLS_P25, TXT_TOOLS_P25_DESC, A_P25 }, { TXT_TOOLS_REFLECTORS, TXT_TOOLS_REFLECTORS_DESC, A_GW },
	{ TXT_TOOLS_WIRESX, TXT_TOOLS_WIRESX_DESC, A_WIRESX }, { TXT_TOOLS_DMR_CHECK, TXT_TOOLS_DMR_CHECK_DESC, A_DMRCHK } };
static void dvapp_row(int i, char *a, char *b) { put_s(a, ui_tr(dv_apps[i].name)); put_s(b, ">"); }
void dvapps_draw(void)
{
	if (ui_screen_list()->row != dvapp_row || ui_screen_list()->count != 4) list_set(ui_screen_list(), 4, 0, dvapp_row);
	list_draw(ui_screen_list(), ui_tr(TXT_TOOLS_DV_TITLE), ui_tr(dv_apps[ui_screen_list()->selected < 4 ? ui_screen_list()->selected : 0].what));
}
void dvapps_back(int app)	// back from one of DV's apps: DV, on that app's row
{
	int i = 0; while (i < 3 && dv_apps[i].app != app) i++;
	open_app(A_DV); list_set(ui_screen_list(), 4, i, dvapp_row); dvapps_draw();
}
// ---- EA7JRS (Copyright (C) 2026 Manuel - EA7JRS, PR #123): IMAGES, a home tile (the SSTV tile's place) with SSTV
// (receive and send) and SSDV (FSK packet images, out of Tools); Back from either comes back here, on its row ----
static const struct { ui_text_id_t name, what; uint8_t app; } img_apps[2] = {
	{ TXT_TOOLS_SSTV, TXT_TOOLS_SSTV_DESC, A_SSTV }, { TXT_TOOLS_SSDV, TXT_TOOLS_SSDV_DESC, A_SSDV } };
static void images_row(int i, char *a, char *b) { put_s(a, ui_tr(img_apps[i].name)); put_s(b, ">"); }
void images_draw(void)
{
	if (ui_screen_list()->row != images_row || ui_screen_list()->count != 2) list_set(ui_screen_list(), 2, 0, images_row);
	list_draw(ui_screen_list(), ui_tr(TXT_TOOLS_IMAGES_TITLE), ui_tr(img_apps[ui_screen_list()->selected < 2 ? ui_screen_list()->selected : 0].what));
}
void images_back(int app) { open_app(A_IMAGES); list_set(ui_screen_list(), 2, app == A_SSDV, images_row); images_draw(); }


void images_key(int k)
{
	if (k == K_UP || k == K_DOWN) { if (list_key(ui_screen_list(), k)) list_hint(ui_screen_list(), ui_tr(img_apps[ui_screen_list()->selected < 2 ? ui_screen_list()->selected : 0].what)); return; }
	if (k == K_OK || k == K_1 || k == K_2) { int i = k == K_OK ? ui_screen_list()->selected : k - K_1; if (i < 2) open_app(img_apps[i].app); }
}

void dvapps_key(int k)
{
	if (k == K_UP || k == K_DOWN) { if (list_key(ui_screen_list(), k)) list_hint(ui_screen_list(), ui_tr(dv_apps[ui_screen_list()->selected < 4 ? ui_screen_list()->selected : 0].what)); return; }	// (only the rows and the line under them)
	if (k == K_OK || (k >= K_1 && k <= K_4)) { int i = k == K_OK ? ui_screen_list()->selected : k - K_1; if (i < 4) open_app(dv_apps[i].app); }
}

void tools_key(int k)
{
	list_key(ui_screen_list(), k);
	tool_i = ui_screen_list()->selected;
	if (k != K_OK) return;
	switch (tool_i) {
	case T_GRAPH: open_app(A_RSSI); return;
	case T_TONE: open_app(A_TONE); return;
	case T_MORSE: open_app(A_MORSE); return;
	case T_CHECK: open_app(A_RADIOCHK); return;
	case T_REF: open_app(A_REF); return;
	case T_LIGHT: open_app(A_LIGHT); return;
	case T_CLONE: open_app(A_CLONE); return;
	case T_SMETER: open_app(A_SMETER); return;
	case T_WAYPT: open_app(A_WAYPT); return;
	case T_DTMF: open_app(A_DTMF); return;
	case T_NET: open_app(A_NET); return;
	case T_TRACK: open_app(A_TRACKAPP); return;
	case T_FCOUNT: open_app(A_FCOUNT); return;
	case T_VOR: open_app(A_VOR); return;
	case T_FIND: open_app(A_FIND); return;
	case T_ABOUT: ui_open_about(); return;
	case T_REV: case T_TALK: {
		int m = tool_i == T_REV ? 1 : 2;
		if (!radio_has_split()) { ui_toast(ui_tr(TXT_TOOLS_NO_SPLIT)); return; }
		radio_repeater_mode(radio_repeater_mode_get() == m ? 0 : m);
		list_row(ui_screen_list(), tool_i);
		ui_toast(radio_repeater_mode_get() == 1 ? ui_tr(TXT_TOOLS_REVERSE_ON) : radio_repeater_mode_get() == 2 ? ui_tr(TXT_TOOLS_TALK_ON) : ui_tr(TXT_TOOLS_REPEATER_NORMAL));
		return;
	}
	case T_SAVE: {
		if (!radio_is_vfo()) { ui_toast(ui_tr(TXT_TOOLS_NEEDS_VFO)); return; }
		int n = radio_save_vfo();
		if (n) { char t[80], *p = put_s(t, ui_tr(TXT_TOOLS_SAVED_CH_PREFIX)); put_u(p, (uint32_t)n, 1, ' '); ui_toast(t); }	// 1.1.3: says where it went
		else ui_toast(ui_tr(TXT_TOOLS_MEM_FULL));
		return;
	}
	}
}
