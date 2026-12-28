// SPDX-License-Identifier: GPL-3.0-or-later
#include "digital_views.h"
#include "board.h"
#include "chans.h"
#include "chmode.h"
#include "chrome.h"
#include "dmr.h"
#include "draw.h"
#include "dstar.h"
#include "fonts.h"
#include "format.h"
#include "icons.h"
#include "list.h"
#include "m17.h"
#include "mini.h"
#include "monitors.h"
#include "name_entry.h"
#include "overlay.h"
#include "preferences.h"
#include "radio.h"
#include "rf.h"
#include "route.h"
#include "settings.h"
#include "ui.h"
#include "ysf.h"

// Copyright (C) 2026 Manuel - EA7JRS
// ---- Reflectors (Tools): talking through a hotspot or a repeater with Pi-Star / MMDVMHost and G4KLX's gateways.
// What the gateways listen for, as their code has it:
//   D-STAR (ircDDBGateway / DStarGateway, RepeaterHandler.cpp): RPT1 the hotspot's callsign and module, RPT2 its
//     gateway (G), the repeater flag; URCALL "REF030CL" links (six letters, the module, L), "       U" unlinks,
//     "       I" says the link, "       E" is the echo test. MMDVMHost drops any other header.
//   M17 (M17Gateway, the M17 Project's since G4KLX dropped M17 in 2025; WPSD-M17): the destination "M17-USA C" or
//     "URF097  B" links (the reflector padded to 8, the module 9th), UNLINK, INFO, ECHO.
//   P25 / NXDN (P25Gateway, NXDNGateway): the talk group is the reflector; 9999 unlinks, 10 is the parrot.
//   YSF (YSFGateway, DGIdGateway): WIRES-X rooms (Tools > WIRES-X) and the DG-ID sent.
//   DMR (BrandMeister, TGIF and others): a private call to 4000 unlinks, to 5000 says the link, to 9990 is the parrot.
//   XLX through DMRGateway (its [XLX Network], DMRGateway.cpp; Base=64000 in its DMRGateway.ini, as Pi-Star): on the
//     XLX slot (Slot=, 1 in its .ini) a private call to Base+4000+nnn links XLXnnn, to Base+1..26 module A..Z, to
//     Base unlinks, to Base+1000 says the link (a voice prompt); talk on TG 6 (TG=).
// Gateway radio settings are applied by radio.c.
#include "dstar_refl.h"
#include "m17_refl.h"

enum { GR_CHAN, GR_ROUTE, GR_GWCALL, GR_MODULE, GR_TALK, GR_LINK, GR_UNLINK, GR_INFO,
       GR_M17TALK, GR_M17LINK, GR_M17UNLINK, GR_M17INFO,
       GR_TG, GR_TGUNLINK, GR_PARROT, GR_DGID, GR_WIRESX, GR_DMRUNLINK, GR_DMRPARROT,
       GR_DMRSTATUS, GR_XLXLINK, GR_XLXMOD, GR_XLXSTATUS, GR_XLXUNLINK, GR_DMRPLINK, GR_DMRPREFIX,
       GR_CMD };	// (EA7JRS, PR #105: DMR+)
static uint8_t gw_rows[10]; static int gw_nrows, gw_mode;
static int gw_v;			// 0 the rows, 1 D-STAR reflectors, 2 the module letter, 3 letters typed, 4 a number typed, 5 a D-STAR command
static int gw_list, gw_kind, gw_pick, gw_jump;	// the reflector list (0 D-STAR, 1 M17), REF / XRF / DCS, the one picked, digits typed
static char gw_mod = 'C';		// the reflector's module
static char gw_txt[10]; static int gw_txt_what;	// letters: 0 the gateway's callsign, 1 an M17 reflector (after "M17-")
static int gw_typed;			// the M17 reflector was typed, not picked
static uint32_t gw_num; static int gw_num_n, gw_num_what;	// a number: 0 a talk group to link, 1 the DG-ID, 2 a DMR+ reflector, 3 an XLX reflector
static uint32_t gw_burst_ms;		// a command on the air: PTT up after 1.2 s
static int gw_parrot;			// DMR: PTT talks to the parrot (9990) while this app is open
static uint16_t gw_xlx_last = 0xFFFF; static char gw_xlx_mod;	// the XLX reflector and module last asked for
#define XLX_BASE 64000u			// DMRGateway.ini's [XLX Network] Base (Pi-Star's too)
// EA7JRS (PR #105): DMR+ (IPSC2 servers): a short private call to 4001-4999 links that reflector, to 5000 asks the
// link, to 4000 unlinks; the reflector is heard and talked to on TG9 time slot 2. With DMRGateway and more than one
// network, a prefix steers those private calls to the DMR+ one (PCRewrite=2,94000,2,4000,1001: prefix 9 sends 94370).
// The prefix (0 none, 1-9) is kept in x[39] bits 4-7 (bit 0: M17 "talk to")
static uint16_t gw_dmrp_last;		// the DMR+ reflector last linked (shown on its row)
#define DMRP_PFX ((uint32_t)(saved.x[39] >> 4))
static uint32_t dmrp_id(uint32_t n) { return DMRP_PFX && DMRP_PFX <= 9 ? DMRP_PFX * 10000u + n : n; }

// #283: a D-STAR command typed, as on Icom and Kenwood radios (the URCALL, 8 characters): the kind of reflector picked, its
// three digits and the module typed, the L added ("REF030CL"); any other command typed whole. Empty each time it is opened
static const char *const cmd_kind[5] = { "REF", "XRF", "DCS", "XLX", "" };	// the last: any command
#define CMD_ANY 4
static int cmd_k;			// the kind
static char cmd_ref[5], cmd_any[9];	// "030C"; the whole of another command
static void cmd_text(char *o)		// the 8 characters as they go out, what isn't typed yet as spaces
{
	memset(o, ' ', 8); o[8] = 0;
	if (cmd_k != CMD_ANY) { memcpy(o, cmd_kind[cmd_k], 3); memcpy(o + 3, cmd_ref, strlen(cmd_ref)); o[7] = 'L'; return; }
	int n = (int)strlen(cmd_any);
	if (n == 1 && (cmd_any[0] == 'U' || cmd_any[0] == 'I' || cmd_any[0] == 'E')) o[7] = cmd_any[0];	// unlink, status, echo: the gateways read them there
	else memcpy(o, cmd_any, (size_t)n);
}

// 1.7: the channel in use may have its own reflector, room or talk group (Edit channel), route, UR and talk-to: they
// come first ("This channel": OK links it, only when pressed) and the rows show what the channel uses
static int gw_chan_target(char *t)	// what the channel in use links to: 1 if it has one
{
	const chan_t *c = radio_dch(); char nm[8], md; uint32_t v; char *p;
	t[0] = 0;
	if (!c) return 0;
	switch (c->digital) {
	case 8: v = chm_ds_refl(c); if (!v) return 0;
		p = put_s(t, DSREFL_KIND(v) == DSR_XRF ? "XRF" : DSREFL_KIND(v) == DSR_DCS ? "DCS" : "REF"); p = put_u(p, (uint32_t)DSREFL_NUM(v), 3, '0');
		*p++ = ' '; *p++ = (char)('A' + DSREFL_MOD(v) - 1); *p = 0; return 1;
	case 7: if (!chm_m17_refl(c, nm, &md)) return 0; p = put_s(t, nm); *p++ = ' '; *p++ = md ? md : 'A'; *p = 0; return 1;
	case 6: v = chm_room(c); if (!v) return 0; p = put_s(t, "Room "); put_u(p, v, 5, '0'); return 1;
	case 2: case 3: case 4: v = radio_ch_tg(); if (!v || v > 65535) return 0; p = put_s(t, "TG "); put_u(p, v, 1, ' '); return 1;
	}
	return 0;
}
static int gw_chan_own(int row)		// 1: the channel in use sets what this row shows (Edit channel changes it)
{
	const chan_t *c = radio_dch();
	if (!c) return 0;
	switch (row) {
	case GR_ROUTE: case GR_GWCALL: case GR_MODULE: return c->digital == 8 && chm_ds_route(c) != 0;
	case GR_TALK: return c->digital == 8 && chm_ds_ur(c) != DSUR_RADIO;
	case GR_M17TALK: return c->digital == 7 && chm_m17_to(c) != M17TO_RADIO;
	case GR_TG: case GR_PARROT: return (c->digital == 2 || c->digital == 3 || c->digital == 4) && radio_ch_tg() && radio_ch_tg() <= 65535;
	}
	return 0;
}
static void gw_build(void)
{
	char t1[9], t2[9];
	gw_mode = radio_digital(); gw_nrows = 0;
	if (gw_chan_target(t1)) gw_rows[gw_nrows++] = GR_CHAN;
	static const uint8_t ds[] = { GR_ROUTE, GR_GWCALL, GR_MODULE, GR_TALK, GR_LINK, GR_CMD, GR_UNLINK, GR_INFO };
	static const uint8_t ds_direct[] = { GR_ROUTE, GR_TALK };
	static const uint8_t m17[] = { GR_M17TALK, GR_M17LINK, GR_M17UNLINK, GR_M17INFO };
	static const uint8_t tg[] = { GR_TG, GR_TGUNLINK, GR_PARROT };
	static const uint8_t ysf[] = { GR_DGID, GR_WIRESX };
	static const uint8_t dmr[] = { GR_DMRPLINK, GR_DMRUNLINK, GR_DMRSTATUS, GR_DMRPARROT, GR_XLXLINK, GR_XLXMOD, GR_XLXSTATUS, GR_XLXUNLINK, GR_DMRPREFIX };
	const uint8_t *r = 0; int n = 0;
	if (gw_mode == 8) { if (radio_ds_route(t1, t2)) { r = ds; n = sizeof ds; } else { r = ds_direct; n = sizeof ds_direct; } }
	else if (gw_mode == 7) { r = m17; n = sizeof m17; }
	else if (gw_mode == 2 || gw_mode == 3 || gw_mode == 4) { r = tg; n = sizeof tg; }
	else if (gw_mode == 6) { r = ysf; n = sizeof ysf; }
	else if (gw_mode == 1) { r = dmr; n = sizeof dmr; }
	for (int i = 0; i < n; i++) gw_rows[gw_nrows++] = r[i];
}
static uint32_t gw_tg_now(void) { uint32_t c = gw_chan_own(GR_TG) ? radio_ch_tg() : 0; return c ? c : gw_mode == 3 ? radio_p25_tg() : saved.nxdn_tg ? saved.nxdn_tg : 1; }
static void gw_row(int i, char *a, char *b)
{
	char r1[9], r2[9], *p;
	const chan_t *c = radio_dch();
	int own = gw_chan_own(gw_rows[i]);
	switch (gw_rows[i]) {
	case GR_CHAN: put_s(a, "This channel"); gw_chan_target(b); break;
	case GR_ROUTE: put_s(a, "Route");
		if (!own) { put_s(b, saved.x[28] ? "Gateway" : "Direct"); break; }
		if (chm_ds_route(c) == DS_DIRECT) put_s(b, "Direct (ch)"); else { p = put_s(b, "Repeater "); *p++ = (char)('A' + chm_ds_route(c) - 1); put_s(p, " (ch)"); }
		break;
	case GR_GWCALL: put_s(a, own ? "Repeater" : "Gateway"); if (radio_ds_route(r1, r2)) { for (int k = 7; k > 0 && r1[k - 1] == ' '; k--) r1[k - 1] = 0; r1[7] = 0; put_s(b, r1); } break;
	case GR_MODULE: put_s(a, "Module"); if (radio_ds_route(r1, r2)) { b[0] = r1[7]; b[1] = 0; } else { b[0] = saved.x[29] >= 'A' && saved.x[29] <= 'Z' ? (char)saved.x[29] : 'B'; b[1] = 0; } break;
	case GR_TALK: put_s(a, "Talk to");
		if (own) put_s(b, chm_ds_ur(c) == DSUR_ECHO ? "Echo test (ch)" : "CQCQCQ (ch)"); else put_s(b, saved.x[38] == 1 ? "Echo test" : "CQCQCQ");
		break;
	case GR_LINK: case GR_M17LINK: put_s(a, "Link reflector"); put_s(b, ">"); break;
	case GR_CMD: put_s(a, "Send Command"); put_s(b, ">"); break;
	case GR_UNLINK: case GR_M17UNLINK: put_s(a, "Unlink"); put_s(b, "Send"); break;
	case GR_INFO: case GR_M17INFO: put_s(a, "Link status"); put_s(b, "Send"); break;
	case GR_M17TALK: put_s(a, "Talk to");
		if (own) put_s(b, chm_m17_to(c) == M17TO_ECHO ? "ECHO (ch)" : "@ALL (ch)"); else put_s(b, (saved.x[39] & 1) ? "ECHO" : "@ALL");
		break;
	case GR_TG: put_s(a, "Talk group"); p = put_u(b, gw_tg_now(), 1, ' '); if (own) put_s(p, " (ch)"); break;
	case GR_TGUNLINK: put_s(a, "Unlink (9999)"); put_s(b, "Send"); break;
	case GR_PARROT: put_s(a, "Parrot (TG 10)"); put_s(b, gw_tg_now() == 10 ? "On" : "Off"); break;	// 1.7: as DMR's parrot row
	case GR_DGID: { int f, d = radio_dgid_sent(&f); put_s(a, "DG-ID sent"); if (!f) put_s(b, "As heard"); else { char *p = put_u(b, (uint32_t)d, 2, '0'); if (f == 2) put_s(p, " (channel)"); } break; }
	case GR_WIRESX: put_s(a, "WIRES-X rooms"); put_s(b, ">"); break;
	case GR_DMRUNLINK: put_s(a, "Unlink (4000)"); put_s(b, "Send"); break;
	case GR_DMRPARROT: put_s(a, "Parrot (9990)"); put_s(b, gw_parrot ? "On" : "Off"); break;
	case GR_DMRSTATUS: put_s(a, "Link status (5000)"); put_s(b, "Send"); break;
	case GR_DMRPLINK: put_s(a, "DMR+ reflector"); if (gw_dmrp_last) put_u(b, gw_dmrp_last, 1, ' '); else put_s(b, ">"); break;	// (EA7JRS)
	case GR_DMRPREFIX: put_s(a, "Gateway prefix"); if (DMRP_PFX && DMRP_PFX <= 9) { b[0] = (char)('0' + DMRP_PFX); b[1] = 0; } else put_s(b, "None"); break;
	case GR_XLXLINK: put_s(a, "XLX reflector"); if (gw_xlx_last <= 999) { b[0] = 'X'; b[1] = 'L'; b[2] = 'X'; put_u(b + 3, gw_xlx_last, 3, '0'); } else put_s(b, ">"); break;
	case GR_XLXMOD: put_s(a, "XLX module"); if (gw_xlx_mod) { b[0] = gw_xlx_mod; b[1] = 0; } else put_s(b, ">"); break;
	case GR_XLXSTATUS: put_s(a, "XLX status"); put_s(b, "Send"); break;
	case GR_XLXUNLINK: put_s(a, "XLX unlink"); put_s(b, "Send"); break;
	}
}
static int dref_first(int k) { return k == 0 ? 0 : k == 1 ? DREF_N_REF : DREF_N_REF + DREF_N_XRF; }
static int dref_count(int k) { return k == 0 ? DREF_N_REF : k == 1 ? DREF_N_XRF : DREF_N_DCS; }
static const char *const dref_kind[3] = { "REF", "XRF", "DCS" };
static void dref_name(int k, int i, char *o)	// "REF030"
{
	const char *n = dstar_refl[dref_first(k) + i];
	put_s(o, dref_kind[k]); o[3] = n[0]; o[4] = n[1]; o[5] = n[2]; o[6] = 0;
}
static int refl_count(void) { return gw_list ? M17REF_N : dref_count(gw_kind); }
static void refl_name(int i, char *o) { if (gw_list) { memcpy(o, m17_refl[i], 8); o[7] = 0; } else dref_name(gw_kind, i, o); }
static const char *refl_desig(int i)	// what digits jump to: after REF / XRF / DCS, M17- or URF / VEX
{
	if (!gw_list) return dstar_refl[dref_first(gw_kind) + i];
	const char *n = m17_refl[i];
	return n[3] == '-' ? n + 4 : n + 3;
}
static int m17_group(int i) { return memcmp(m17_refl[i], m17_refl[0], 3) ? (m17_refl[i][0] == 'U' ? 1 : 2) : 0; }	// M17-, URF, VEX...
static void dref_row(int i, char *a, char *b) { refl_name(i, a); b[0] = 0; }
static void refl_open(int list) { gw_list = list; gw_v = 1; gw_jump = 0; list_set(ui_screen_list(), refl_count(), gw_pick < refl_count() ? gw_pick : 0, dref_row); }
static void gw_card(const char *label, const char *big, const char *l1, const char *l2)
{
	gfx_round(CARD_X, 70, CARD_W, 96, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 76, label, C_DIM, C_CARD);
	gfx_text_c(gfx_text_w(&f_big, big) <= CARD_W - 16 ? &f_big : &f_med, SAFE_W / 2, 104, big, C_TEXT, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 262, l1, C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 278, l2, C_DIM, C_BG);
}
static void gw_target(char *t)		// what the module step links to: "REF030 C", "M17-USA C"
{
	char *p;
	if (gw_list && gw_typed) { p = put_s(t, "M17-"); p = put_s(p, gw_txt); }
	else { refl_name(gw_pick, t); p = t + strlen(t); }
	*p++ = ' '; *p++ = gw_mod; *p = 0;
}
static void gw_draw(int full)
{
	char t[40], *p;
	(void)full;
	if (gw_v == 1) {
		if (ui_screen_list()->row != dref_row || ui_screen_list()->count != refl_count()) refl_open(gw_list);	// (another screen used the list meanwhile)
		if (gw_list) { put_s(t, "M17 reflectors"); list_draw(ui_screen_list(), t, "P1 P2: M17- URF VEX   0-9: number   #: type"); return; }
		p = put_s(t, "D-STAR "); put_s(p, dref_kind[gw_kind]);
		list_draw(ui_screen_list(), t, "P1 P2: REF XRF DCS   0-9: number   OK: link");
		return;
	}
	if (gw_v == 2) {
		app_title("Module");
		if (gw_list == 2) { p = put_s(t, "XLX module "); *p++ = gw_mod; *p = 0; gw_card("LINK TO", t, "Up Dn or 2-9: module letter", "OK: link   Then talk on TG 6"); return; }
		gw_target(t);
		gw_card("LINK TO", t, "Up Dn or 2-9: module letter", "OK: link   Back: other reflector");
		return;
	}
	if (gw_v == 3) {
		app_title(gw_txt_what ? "M17 reflector" : "Gateway callsign");
		p = put_s(t, gw_txt_what ? "M17-" : ""); p = put_s(p, gw_txt); put_s(p, "_");
		gw_card(gw_txt_what ? "THE 3 LETTERS AFTER M17-" : "EMPTY: YOUR CALLSIGN", t, "0-9: letters   #: delete", "OK: next   Back: leave it");
		return;
	}
	if (gw_v == 4) {
		app_title(gw_num_what == 3 ? "XLX reflector" : gw_num_what == 2 ? "DMR+ reflector" : gw_num_what ? "DG-ID" : "Talk group");
		if (gw_num_n) put_u(t, gw_num, 1, ' '); else put_s(t, "-");
		if (gw_num_what == 3) { gw_card("XLX REFLECTOR (000-999)", t, "#: delete   OK: link", "Then the module, talk on TG 6"); return; }
		if (gw_num_what == 2) { gw_card("DMR+ REFLECTOR (4001-4999)", t, "#: delete   OK: link", "Then talk on TG 9, time slot 2"); return; }	// (EA7JRS)
		gw_card(gw_num_what ? "DG-ID SENT (0-99)" : "REFLECTOR TALK GROUP", t, gw_num_what ? "*: as heard   #: delete" : "#: delete",
			gw_num_what ? "OK: save" : "OK: link to it");
		return;
	}
	if (gw_v == 5) {
		app_title("D-STAR command");
		cmd_text(t); for (int i = 0; i < 8; i++) if (t[i] == ' ') t[i] = '_';
		if (cmd_k == CMD_ANY) gw_card("ANY COMMAND (UP TO 8)", t, "Up Dn: REF XRF DCS XLX   #: delete", "0-9: letters, digits   OK: send");
		else gw_card("LINK: 3 DIGITS, MODULE LETTER", t, "Up Dn: REF XRF DCS XLX, any", "#: delete   OK: send");
		return;
	}
	gw_build();
	if (!gw_nrows) {
		app_title("Reflectors");
		empty_card_at(LIST_Y, IC_REPEAT, C_BLUE, "Pick a digital channel", "D-STAR, M17, YSF, P25,", "NXDN or DMR");
		return;
	}
	if (ui_screen_list()->count != gw_nrows || ui_screen_list()->row != gw_row) list_set(ui_screen_list(), gw_nrows, ui_screen_list()->selected, gw_row);
	const char *hint = "OK: choose   PTT: talk";
	if (gw_mode == 8 && dstar.text[0]) hint = dstar.text;		// the gateway's reply ("LINKED TO REF030 C")
	if (gw_mode == 7 && m17.dst[0]) { p = put_s(t, m17.src); p = put_s(p, " > "); put_s(p, m17.dst); hint = t; }
	static const char *const name[9] = { "Reflectors", "DMR reflectors", "NXDN reflectors", "P25 reflectors", "NXDN reflectors", "", "YSF reflectors", "M17 reflectors", "D-STAR reflectors" };
	list_draw(ui_screen_list(), name[gw_mode], hint);
}
static void gw_send(const char *s, uint32_t n, const char *what)
{
	if (!radio_gw_send(s, n)) { ui_toast(radio_tx_why()); return; }
	gw_burst_ms = 1;
	ui_toast(what);
}
void gw_tick(uint32_t ms)
{
	if (!gw_burst_ms) return;
	gw_burst_ms += ms;
	if (gw_burst_ms > 1200) { gw_burst_ms = 0; ui_ptt(0); if (ui_is_app(A_GW)) gw_draw(1); }
}
void gw_open(void) { gw_v = 0; gw_jump = 0; list_set(ui_screen_list(), 0, 0, gw_row); ui_screen_list()->count = -1; }
void gw_draw_full(void) { gw_draw(1); }	// drawn again (a message gone): the same step and row (it went back to the first row)
void gw_leave(void) { if (gw_parrot) { gw_parrot = 0; radio_call_target(0); } gw_v = 0; }
static void gw_link_chan(void)		// 1.7: "This channel": link what the channel names (a short transmission)
{
	const chan_t *c = radio_dch(); char t[12], s[12], nm[8], md, r1[9], r2[9];
	if (!c) return;
	if (c->digital == 6) { if (!radio_ysf_wx(2, chm_room(c), 0)) ui_toast(radio_tx_why()); else ui_toast("Connecting to the room..."); return; }
	if (c->digital == 8) {			// "REF030CL"
		uint32_t v = chm_ds_refl(c);
		if (!radio_ds_route(r1, r2)) { ui_toast("Direct: no gateway to link"); return; }
		gw_chan_target(t); memcpy(s, t, 6); s[6] = (char)('A' + DSREFL_MOD(v) - 1); s[7] = 'L'; s[8] = 0;
		gw_send(s, 0, "Linking..."); return;
	}
	if (c->digital == 7) {			// "M17-USA C": the reflector padded to 8, the module 9th
		chm_m17_refl(c, nm, &md);
		memset(s, ' ', 8); for (int i = 0; i < 8 && nm[i]; i++) s[i] = nm[i];
		s[8] = md ? md : 'A'; s[9] = 0;
		gw_send(s, 0, "Linking..."); return;
	}
	gw_send(0, radio_ch_tg(), "Linking...");	// P25 / NXDN: the talk group is the reflector
}
static void gw_choose_row(void);
static void gw_choose(void)	// 1.7: a message from the choice is drawn again after the list (the list was drawn over it)
{
	uint8_t ts = ui_overlay_sequence();
	gw_choose_row();
	if (ts != ui_overlay_sequence() && ui_overlay_visible()) toast_again();
}
static void gw_choose_row(void)
{
	char r1[9], r2[9];
	int row = gw_rows[ui_screen_list()->selected];
	if (gw_chan_own(row) && row != GR_TG && row != GR_PARROT) { ui_toast("This channel sets it\n(Edit channel)"); return; }
	switch (row) {
	case GR_CHAN: gw_link_chan(); return;
	case GR_ROUTE: saved.x[28] = !saved.x[28]; settings_dirty(); gw_build(); list_set(ui_screen_list(), gw_nrows, 0, gw_row); break;
	case GR_GWCALL: gw_txt_what = 0; gw_txt[0] = 0; if (saved.x[30]) { for (int i = 0; i < 8 && saved.x[30 + i]; i++) { gw_txt[i] = (char)saved.x[30 + i]; gw_txt[i + 1] = 0; } }
		ui_name_multitap_reset(); gw_v = 3; break;
	case GR_MODULE: { int m = saved.x[29] >= 'A' && saved.x[29] <= 'Z' ? saved.x[29] : 'B'; saved.x[29] = (uint8_t)(m >= 'E' ? 'A' : m + 1); settings_dirty(); break; }
	case GR_TALK: saved.x[38] = saved.x[38] == 1 ? 0 : 1; settings_dirty(); break;
	case GR_LINK: if (gw_list != 0) gw_pick = 0; refl_open(0); break;
	case GR_CMD: cmd_k = 0; cmd_ref[0] = cmd_any[0] = 0; ui_name_multitap_reset(); gw_v = 5; break;
	case GR_UNLINK: if (!radio_ds_route(r1, r2)) { ui_toast("Route: Gateway first"); return; } gw_send("       U", 0, "Unlinking..."); return;
	case GR_INFO: if (!radio_ds_route(r1, r2)) { ui_toast("Route: Gateway first"); return; } gw_send("       I", 0, "Asking the gateway..."); return;
	case GR_M17TALK: saved.x[39] ^= 1; settings_dirty(); break;	// (bit 0; bits 4-7: the DMR+ gateway prefix)
	case GR_M17LINK: if (gw_list != 1) gw_pick = 0; gw_typed = 0; refl_open(1); break;
	case GR_M17UNLINK: gw_send("UNLINK", 0, "Unlinking..."); return;
	case GR_M17INFO: gw_send("INFO", 0, "Asking the gateway..."); return;
	case GR_TG: gw_num_what = 0; gw_num = 0; gw_num_n = 0; gw_v = 4; break;
	case GR_TGUNLINK: gw_send(0, 9999, "Unlinking..."); return;
	case GR_PARROT: {		// 1.7: OK again goes back to the talk group from before (as DMR's parrot row turns off)
		static uint32_t was;
		uint32_t now = gw_tg_now(), to = 10;
		if (now == 10) { if (!was || was == 10) { ui_toast("Pick a talk group (Talk group row)"); return; } to = was; } else was = now;
		if (gw_chan_own(GR_PARROT)) radio_chan_tg(to);	// 1.7: on the channel, until you change channel
		else { if (gw_mode == 3) { radio_set_p25(radio_p25_nac(), to); p25_save_tx(); } else saved.nxdn_tg = to; settings_dirty(); }
		ui_toast(to == 10 ? "PTT: talk to the parrot" : "Parrot off"); break; }
	case GR_DGID: gw_num_what = 1; gw_num = 0; gw_num_n = 0; gw_v = 4; break;
	case GR_WIRESX: open_app(A_WIRESX); return;
	case GR_DMRUNLINK: gw_send(0, dmrp_id(4000), "Unlinking..."); gw_dmrp_last = 0; return;	// (EA7JRS: with the gateway prefix)
	case GR_DMRSTATUS: gw_send(0, dmrp_id(5000), "Asking the network..."); return;
	case GR_DMRPLINK: gw_num_what = 2; gw_num = 0; gw_num_n = 0; gw_v = 4; break;	// (EA7JRS)
	case GR_DMRPREFIX: saved.x[39] = (uint8_t)((saved.x[39] & 0x0F) | (DMRP_PFX >= 9 ? 0 : DMRP_PFX + 1) << 4); settings_dirty(); break;
	case GR_XLXLINK: gw_num_what = 3; gw_num = 0; gw_num_n = 0; gw_v = 4; break;
	case GR_XLXMOD: gw_list = 2; gw_mod = gw_xlx_mod ? gw_xlx_mod : 'A'; gw_v = 2; ui_name_multitap_reset(); break;
	case GR_XLXSTATUS: gw_send(0, XLX_BASE + 1000u, "Asking the gateway..."); return;
	case GR_XLXUNLINK: gw_send(0, XLX_BASE, "Unlinking XLX..."); gw_xlx_mod = 0; return;
	case GR_DMRPARROT: gw_parrot = !gw_parrot; radio_call_target(gw_parrot ? 9990 : 0); ui_toast(gw_parrot ? "PTT: talk to the parrot" : "Parrot off"); break;
	}
	gw_draw(1);
}
static void gw_letter(int k)		// the module letter: 2-9 as on a phone (the same key again within a second: next)
{
	static const char *const nt[10] = { "", "", "ABC", "DEF", "GHI", "JKL", "MNO", "PQRS", "TUV", "WXYZ" };
	int d = k - K_0;
	if (d < 2) return;
	gw_mod = ui_name_entry_cycle(d, nt[d]);
}
static void gw_rows_at(int row)		// the rows again, on this one
{
	int at = 0;
	gw_v = 0; gw_build();
	for (int i = 0; i < gw_nrows; i++) if (gw_rows[i] == row) at = i;
	list_set(ui_screen_list(), gw_nrows, at, gw_row); gw_draw(1);
}
static void cmd_key(int k)		// #283: the D-STAR command
{
	char *b = cmd_k == CMD_ANY ? cmd_any : cmd_ref, r1[9], r2[9], t[9]; int n = (int)strlen(b);
	if (k == K_UP || k == K_DOWN || k == K_P1 || k == K_P2) {
		cmd_k = (cmd_k + (k == K_DOWN || k == K_P2 ? 1 : 4)) % 5;	// what is typed stays: REF030C, XRF030C
		ui_name_multitap_reset();
	} else if (k >= K_0 && k <= K_9) {
		if (cmd_k == CMD_ANY) ui_name_multitap(cmd_any, 8, k);
		else if (n < 3) { b[n] = (char)('0' + k - K_0); b[n + 1] = 0; ui_name_multitap_reset(); }
		else if (k >= K_2) { static const char *const nt[8] = { "ABC", "DEF", "GHI", "JKL", "MNO", "PQRS", "TUV", "WXYZ" }; b[3] = ui_name_entry_cycle(k - K_0, nt[k - K_2]); b[4] = 0; }
	} else if (k == K_HASH) { if (n) b[n - 1] = 0; ui_name_multitap_reset(); }
	else if (k == K_OK) {
		if (cmd_k != CMD_ANY && n < 4) { ui_toast(n < 3 ? "Type 3 digits, then the module" : "Type the module letter (A-Z)"); return; }
		cmd_text(t);
		int i = 0; while (t[i] == ' ') i++;
		if (i == 8) { ui_toast("Type a command"); return; }
		gw_rows_at(GR_CMD);
		if (!radio_ds_route(r1, r2)) { ui_toast("Route: Gateway first"); return; }
		gw_send(t, 0, cmd_k == CMD_ANY ? "Sending..." : "Linking..."); return;
	} else return;
	gw_draw(1);
}
void gw_key(int k)
{
	if (gw_v == 5) { cmd_key(k); return; }
	if (gw_v == 1) {
		int n = refl_count();
		if (k == K_HASH && gw_list) { gw_txt_what = 1; gw_txt[0] = 0; ui_name_multitap_reset(); gw_v = 3; gw_draw(1); return; }
		if ((k == K_P1 || k == K_P2) && gw_list) {	// M17: to the next / previous group (M17-, URF, VEX)
			int g = m17_group(ui_screen_list()->selected), want = (g + (k == K_P2 ? 1 : 2)) % 3, at = 0;
			for (int t = 0; t < 3; t++, want = (want + (k == K_P2 ? 1 : 2)) % 3) { int i = 0; while (i < n && m17_group(i) != want) i++; if (i < n) { at = i; break; } }
			gw_jump = 0; list_set(ui_screen_list(), n, at, dref_row); gw_draw(1); return;
		}
		if ((k == K_P1 || k == K_P2) && !gw_list) { gw_kind = (gw_kind + (k == K_P2 ? 1 : 2)) % 3; gw_jump = 0; list_set(ui_screen_list(), dref_count(gw_kind), 0, dref_row); gw_draw(1); return; }
		if (k >= K_0 && k <= K_9) {		// digits: the first reflector starting with them ("03" REF030)
			static char j[4];
			if (gw_jump >= 3 || !gw_jump) { gw_jump = 0; j[0] = j[1] = j[2] = 0; }
			j[gw_jump++] = (char)('0' + k - K_0);
			for (int i = 0; i < n; i++) { if (gw_list && m17_group(i) != m17_group(ui_screen_list()->selected)) continue; const char *x = refl_desig(i); int m = 0; while (m < gw_jump && x[m] == j[m]) m++; if (m == gw_jump) { list_set(ui_screen_list(), n, i, dref_row); break; } }
			gw_draw(1); return;
		}
		if (k == K_OK) { gw_pick = ui_screen_list()->selected; gw_typed = 0; gw_v = 2; ui_name_multitap_reset(); gw_draw(1); return; }
		list_key(ui_screen_list(), k);
		return;
	}
	if (gw_v == 2) {
		if (k == K_UP) gw_mod = (char)(gw_mod <= 'A' ? 'Z' : gw_mod - 1);
		else if (k == K_DOWN) gw_mod = (char)(gw_mod >= 'Z' ? 'A' : gw_mod + 1);
		else if (k >= K_0 && k <= K_9) gw_letter(k);
		else if (k == K_OK) {
			char t[12], c[10];
			gw_v = 0;
			if (gw_list == 2) {		// XLX module: a private call to Base + 1..26
				gw_xlx_mod = gw_mod; gw_list = 0; gw_build(); list_set(ui_screen_list(), gw_nrows, 0, gw_row); gw_draw(1);
				gw_send(0, XLX_BASE + (uint32_t)(gw_mod - 'A' + 1), "Linking: talk on TG 6"); return;
			}
			gw_target(t);
			if (gw_list) {			// M17: "M17-USA C", "URF097  B": the reflector padded to 8, the module 9th
				char n[8]; if (gw_typed) { put_s(n, "M17-"); for (int i = 0; i < 3; i++) n[4 + i] = gw_txt[i]; n[7] = 0; } else refl_name(gw_pick, n);
				memset(c, ' ', 8); for (int i = 0; i < 8 && n[i]; i++) c[i] = n[i];
				c[8] = gw_mod; c[9] = 0;
				gw_send(c, 0, "Linking...");
			} else {			// D-STAR: "REF030CL"
				char r1[9], r2[9];
				if (!radio_ds_route(r1, r2)) { ui_toast("Route: Gateway first"); gw_draw(1); return; }
				dref_name(gw_kind, gw_pick, c); c[6] = gw_mod; c[7] = 'L'; c[8] = 0;
				gw_send(c, 0, "Linking...");
			}
			gw_build(); list_set(ui_screen_list(), gw_nrows, 0, gw_row);
			gw_draw(1);
			return;
		} else return;
		gw_draw(1); return;
	}
	if (gw_v == 3) {
		int n = (int)strlen(gw_txt), max = gw_txt_what ? 3 : 8;
		if (k >= K_0 && k <= K_9) { ui_name_multitap(gw_txt, max, k); gw_draw(1); return; }
		if (k == K_HASH) { if (n) gw_txt[n - 1] = 0; ui_name_multitap_reset(); gw_draw(1); return; }
		if (k != K_OK) return;
		if (gw_txt_what) { if (!n) { ui_toast("Type the reflector"); return; } gw_typed = 1; gw_v = 2; ui_name_multitap_reset(); gw_draw(1); return; }
		memset(&saved.x[30], 0, 8); for (int i = 0; i < 8 && gw_txt[i]; i++) saved.x[30 + i] = (uint8_t)gw_txt[i];
		settings_dirty(); gw_v = 0; gw_draw(1); return;
	}
	if (gw_v == 4) {
		if (k >= K_0 && k <= K_9) { if (gw_num_n < (gw_num_what == 3 ? 3 : gw_num_what == 2 ? 4 : gw_num_what ? 2 : 5)) { gw_num = gw_num * 10 + (uint32_t)(k - K_0); gw_num_n++; } gw_draw(1); return; }
		if (k == K_HASH) { gw_num /= 10; if (gw_num_n) gw_num_n--; gw_draw(1); return; }
		if (k == K_STAR && gw_num_what == 1) { saved.x[40] = 0; radio_dgid_typed(-1); settings_dirty(); gw_v = 0; gw_draw(1); return; }
		if (k != K_OK || !gw_num_n) return;
		gw_v = 0;
		if (gw_num_what == 2) {		// EA7JRS: DMR+ reflector: a short private call to it
			if (gw_num < 4001 || gw_num > 4999) { ui_toast("Reflector 4001-4999"); gw_v = 4; gw_draw(1); return; }
			gw_dmrp_last = (uint16_t)gw_num; gw_build(); list_set(ui_screen_list(), gw_nrows, 0, gw_row); gw_draw(1);
			gw_send(0, dmrp_id(gw_num), "Linking: then TG 9 TS2");
			return;
		}
		if (gw_num_what == 3) {		// XLX reflector: a private call to Base + 4000 + nnn
			gw_xlx_last = (uint16_t)gw_num; gw_xlx_mod = 0; gw_build(); list_set(ui_screen_list(), gw_nrows, 0, gw_row); gw_draw(1);
			gw_send(0, XLX_BASE + 4000u + gw_num, "Linking: then the module");
			return;
		}
		if (gw_num_what) { saved.x[40] = (uint8_t)((gw_num > 99 ? 99 : gw_num) + 1); radio_dgid_typed(gw_num > 99 ? 99 : (int)gw_num); settings_dirty(); gw_draw(1); return; }
		if (!gw_num || gw_num > 65535) { ui_toast("Talk group 1-65535"); gw_draw(1); return; }
		if (gw_chan_own(GR_TG)) radio_chan_tg(gw_num);	// 1.7: on the channel, until you change channel
		else { if (gw_mode == 3) { radio_set_p25(radio_p25_nac(), (uint16_t)gw_num); p25_save_tx(); } else saved.nxdn_tg = (uint16_t)gw_num; settings_dirty(); }
		gw_draw(1);
		gw_send(0, gw_num, "Linking...");
		return;
	}
	if (!gw_nrows) return;
	if (k == K_OK) { gw_choose(); return; }
	list_key(ui_screen_list(), k);
}
int gw_back(void)		// 1 when Back stayed in the app
{
	if (gw_v == 2 && gw_list == 2) { gw_list = 0; gw_v = 0; gw_build(); list_set(ui_screen_list(), gw_nrows, 0, gw_row); gw_draw(1); return 1; }	// (XLX module)
	if (gw_v == 2) { if (gw_typed) gw_v = 3; else refl_open(gw_list); gw_draw(1); return 1; }
	if (gw_v == 3 && gw_txt_what) { refl_open(1); gw_draw(1); return 1; }
	if (gw_v == 5) { gw_rows_at(GR_CMD); return 1; }
	if (gw_v) { gw_v = 0; gw_build(); list_set(ui_screen_list(), gw_nrows, 0, gw_row); gw_draw(1); return 1; }
	gw_leave();
	return 0;
}
