// SPDX-License-Identifier: GPL-3.0-or-later
#include "channel_views.h"
#include "board.h"
#include "chans.h"
#include "chmode.h"
#include "chrome.h"
#include "dmr.h"
#include "dpmr.h"
#include "draw.h"
#include "dstar.h"
#include "fonts.h"
#include "format.h"
#include "gps.h"
#include "icons.h"
#include "list.h"
#include "mini.h"
#include "name_entry.h"
#include "preferences.h"
#include "radio.h"
#include "rf.h"
#include "route.h"
#include "settings.h"
#include "ui.h"

// ---- channels and zones ----
static int ch_zone;
static void ch_row(int i, char *a, char *b)
{
	const chan_t *c = zone_chan(ch_zone, i);
	strncpy(a, c->name, 16); a[16] = 0;	// 1.7: the whole name (11 letters were shown, with nothing to say the rest was cut)
	char *p = put_freq(b, c->rx, 3);
	static const char *const dtag[10] = { "", " DMR", " NXDN", " P25", " NX96", " dPMR", " YSF", " M17", " DS", " TETRA" };	// EA7JRS: which mode (it showed " D"); 1.7: dPMR, NXDN96
	// 1.7: the name first: a mode tag that would cut it is left out ("NXDN N..  441.200 NXDN"; the home screen shows the mode)
	if (c->digital && gfx_text_w(&f_small, a) + gfx_text_w(&f_small, b) + gfx_text_w(&f_small, dtag[c->digital <= 9 ? c->digital : 5]) + 10 <= 188)
		p = put_s(p, dtag[c->digital <= 9 ? c->digital : 5]);
	if (c->digital != CHM_TETRA && radio_chan_skip(ch_zone, i)) put_s(p, "  skip");	// 1.3: left out of scans (4 changes it)
}
// 1.1.3: the zones the list shows (zmap): WaveX's own unless Settings hides it, Memories and Repeaters only with
// channels in them (GitHub #18: the zones that come with WaveX should go), old radio zones unless hidden (radio.c)
static uint8_t zmap[200]; static int zmap_n;
static int zone_shown(int z) { if (z == 0) return !ui_setting(SET_ZWX)->v; if (z == 1 || z == 2) return zone_len(z) > 0; return 1; }
int ui_zone_shown(int z) { return zone_shown(z); }	// 1.4.1: the PC lists the zones as the ZONES app does
static void zmap_build(void) { zmap_n = 0; for (int z = 0; z < zone_count() && zmap_n < 200; z++) if (zone_shown(z)) zmap[zmap_n++] = (uint8_t)z; if (!zmap_n) zmap[zmap_n++] = 0; }
static int zmap_pos(int z) { for (int i = 0; i < zmap_n; i++) if (zmap[i] == z) return i; return 0; }
static int zmap_step(int z, int d) { zmap_build(); int p = zmap_pos(z); return zmap[(p + d + zmap_n) % zmap_n]; }
static void zone_row(int i, char *a, char *b)
{
	int z = i < zmap_n ? zmap[i] : 0;
	strncpy(a, zone_name(z), 14); a[14] = 0;
	char *p = put_u(b, (uint32_t)zone_len(z), 1, ' ');
	put_s(p, zone_is_codeplug(z) ? " ch  old" : " ch");
}
// 1.3: channel mode. A box at the left of each zone: ticked (0 in the list), the zone is one of those Up / Down and
// the knob run through on the home screen, and that "My zones" scans
#define ZTICK_W 14
static void zone_tick_icon(int i, int x, int y, color_t bg)
{
	int z = i < zmap_n ? zmap[i] : 0;
	int checked = radio_zone_ch(z);
	color_t row[ZTICK_W];
	for (int line = 0; line < ZTICK_W; line++) {
		int edge = line < ZTICK_W / 2 ? line : ZTICK_W - 1 - line;
		gfx_round_row(row, ZTICK_W, 4, edge, checked ? C_GREEN : C_DIM, bg);
		if (!checked && edge >= 2) gfx_round_row(row + 2, ZTICK_W - 4, 3, edge - 2, bg, C_DIM);
		if (checked) {
			for (int k = 0; k < 3; k++) if (line == 7 + k || line == 8 + k) row[3 + k] = row[4 + k] = C_BG;
			for (int k = 0; k < 5; k++) if (line == 8 - k || line == 9 - k) row[6 + k] = row[7 + k] = C_BG;
		}
		gfx_row(x, y + line, row, ZTICK_W);
	}
}
static void zones_list_set(int sel) { list_set(ui_screen_list(), zmap_n, sel, zone_row); ui_screen_list()->icon = zone_tick_icon; ui_screen_list()->icon_width = ZTICK_W; }
static char ch_title[24];
static int ch_edit, ch_tap = -1, ch_tapi; static char ch_name[12]; static uint32_t ch_tap_ms;
void channels_open(int z)
{
	ch_zone = z;
	list_set(ui_screen_list(), zone_len(z), z == radio_zone() && !radio_is_vfo() ? radio_index() : 0, ch_row);
	strncpy(ch_title, zone_name(z), 16); ch_title[16] = 0;
}
void channels_draw(void)
{
	if (ch_edit) { app_title("Rename"); gfx_round(CARD_X, 120, CARD_W, 40, 12, C_CARD, C_BG); gfx_text(&f_med, 16, 128, ch_name[0] ? ch_name : "", C_TEXT, C_CARD);
		gfx_fill(16 + gfx_text_w(&f_med, ch_name) + 1, 130, 2, 20, C_BLUE);
		gfx_text_c(&f_tiny, SAFE_W / 2, 180, "Letters on 2-9, 0 space", C_DIM, C_BG); gfx_text_c(&f_tiny, SAFE_W / 2, 196, "OK: save   Back: delete / leave", C_DIM, C_BG); return; }
	list_draw(ui_screen_list(), ch_title, ch_zone == ZONE_MEM ? (ui_screen_list()->count ? (dmr_offer[0] ? "8: save the shared channel" : "OK: listen   *: delete   #: rename   0: share   4: scan skip") : "Tools > Save VFO adds channels")	// 1.7: the keys written out (two lines)
		: zone_is_mine(ch_zone) ? (ui_screen_list()->count ? "OK: listen   #: edit   5: add   *: delete   2 8: move" : "5: add a channel here") : ch_zone == 0 ? "OK: listen   4: scan skip   1: find" : "OK: listen   P1 P2: zone   1: find");
	if (!ui_screen_list()->count) empty_card(IC_CHANNELS, C_GREEN, "No channels yet", ch_zone == ZONE_MEM ? "Tools > Save VFO keeps what you hear" : zone_is_mine(ch_zone) ? "5 adds the one the radio is on" : "This zone is empty");	// 1.7: it was a blank page
}
static int zdel_z = -1;		// 1.1.3: * twice deletes a zone of yours (the second within 3 s: del_ms)
// 1.3: one of your zones renamed on the radio (7 in the zone list): letters on the keys as for a channel's name
static int zr_on, zr_z; static char zr_buf[17];
static void zren_draw(void)
{
	char t[80], *p = put_s(t, zr_buf); put_s(p, "_");
	app_title("Zone name");
	gfx_round(CARD_X, 70, CARD_W, 70, 14, C_CARD, C_BG);
	gfx_text_c(gfx_text_w(&f_med, t) <= CARD_W - 16 ? &f_med : &f_small, SAFE_W / 2, 94, t, C_TEXT, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 262, "0-9: letters   #: delete", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 278, "OK: save   Back: leave it", C_DIM, C_BG);
}
static const char *zone_hint(void)
{
	int z = ui_screen_list()->count && ui_screen_list()->selected < zmap_n ? zmap[ui_screen_list()->selected] : -1;
	return z >= 0 && zone_is_mine(z) ? (zdel_z == z ? "* again: delete this zone" : "OK: open   0: tick   #: new zone   *: delete   7: rename")	// 1.7: written out (two lines)
		: z >= 0 && zone_is_codeplug(z) ? "OK: open   0: tick   5: copy to my zones" : "OK: open   0: tick   #: new zone";
}
void zones_draw(void)
{
	if (zr_on) { zren_draw(); return; }
	list_draw(ui_screen_list(), "Zones", zone_hint());
}


int zones_edit_key(int k)
{
	if (zr_on) {		// 1.3: typing a zone's new name
		int n = (int)strlen(zr_buf);
		if (k >= K_0 && k <= K_9) ui_name_multitap(zr_buf, 16, k);
		else if (k == K_HASH) { if (n) zr_buf[n - 1] = 0; ui_name_multitap_reset(); }
		else if (k == K_BACK) zr_on = 0;
		else if (k == K_OK) {
			zr_on = 0;
			int ok = n && chans_rename_zone(zone_mine_index(zr_z), zr_buf);
			zones_draw();
			if (n) ui_toast(ok ? "Renamed" : "Not renamed");
			return 1;
		}
		else return 1;
		zones_draw();
		return 1;
	}
	return 0;
}

int channels_back(void)
{
	if (ch_edit) { int n = (int)strlen(ch_name); if (n) ch_name[n - 1] = 0; else ch_edit = 0; ch_tap = -1; channels_draw(); return 1; }
	return 0;
}

void zones_open(void) { zmap_build(); zdel_z = -1; zones_list_set(zmap_pos(radio_zone())); }

// ---- the channel editor (your zones): Up/Down field, P1 P2 / OK change, digits type, Back saves, * cancels ----
// 1.7: the rows follow the channel's mode, each digital mode with its own settings (chmode.h). "Default" is the
// radio's own setting (Contacts, Settings), so a field left alone works as before.
#include "chmode.h"
#include "dstar_refl.h"
#include "m17_refl.h"

enum { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_WIDE, EF_RXT, EF_TXT, EF_TG, EF_CC, EF_TS, EF_GRP, EF_RXG, EF_SQ, EF_POW, EF_SCAN,
	EF_ID, EF_NAC, EF_TNAC, EF_SEL, EF_RAN, EF_TRAN, EF_DCC, EF_DGTX, EF_DGRX, EF_ROOM,
	EF_CAN, EF_CANONLY, EF_M17TO, EF_M17REF, EF_M17MOD, EF_DSROUTE, EF_DSRPT, EF_DSUR, EF_DSREF, EF_DSNUM, EF_DSMOD, EF_YSFVW, EF_NET, EF_ZONE, EF_N };
static const char *const ef_label[EF_N] = { "Name", "Receive", "Transmit", "Mode", "Width", "RX tone", "TX tone", "Talk group", "Color code",
	"Timeslot", "Call", "RX list", "Squelch", "Power", "Scan",
	"My ID", "NAC", "TX NAC", "Hear", "RAN", "TX RAN", "Color code", "DG-ID TX", "DG-ID RX", "Room",
	"CAN", "Hear", "Talk to", "Reflector", "Module", "Route", "Repeater", "To (UR)", "Reflector", "Ref number", "Ref module", "Voice", "Listen to", "Zone" };
// 1.1.3: every mode (dPMR was missing), and AM / SSB receive (100 / 101 here: the record's flags, chan_t.am)
static const uint8_t ed_modes[] = { 0, 100, 101, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
#define ED_NMODES ((int)sizeof ed_modes)
static const char *ed_mode_txt(int m) { static const char *const n[] = { "FM", "DMR", "NXDN", "P25", "NXDN96", "dPMR", "YSF", "M17", "D-STAR", "TETRA (RX)" }; return m == 100 ? "AM (RX)" : m == 101 ? "SSB (RX)" : n[m >= 0 && m <= 9 ? m : 0]; }
static int ed_mode_of(const chan_t *c) { return c->digital ? c->digital : c->am == 1 ? 100 : c->am == 2 ? 101 : 0; }
static chan_t ed_c; static int ed_mz, ed_i, ed_typing; static char ed_buf[16];
static int ed_back_app;
static uint8_t ed_rows[20]; static int ed_nr;	// 1.7: the rows of this channel's mode
static chan_t ed_o;		// the channel as it was opened: its mode's settings come back if the mode is stepped away and back
static const char *ed_msg;	// a message for after the screen is drawn again (a toast drawn first would be drawn over)
static void ed_say(const char *s) { ed_msg = s; }
static int ed_dsk;	// the D-STAR reflector kind picked while its number isn't set yet
static void ed_row(int i, char *a, char *b);
static uint16_t tone_step(uint16_t t, int dir)	// Off, the 50 CTCSS tones, then the 208 DCS codes (normal, inverted)
{
	int i = 0;
	if (t & 0x8000) { for (int k = 0; k < 104; k++) if (dcs_codes[k] == (t & 0x1FF)) i = 51 + k + (t & 0x4000 ? 104 : 0); }
	else for (int k = 0; k < 51; k++) if (ctcss[k] == t) i = k;
	i = (i + dir + 259) % 259;
	if (i < 51) return ctcss[i];
	i -= 51; return (uint16_t)(0x8000 | (i >= 104 ? 0x4000 : 0) | dcs_codes[i % 104]);
}

// ---- the rows of each mode ----
#define END 0xFF
static const uint8_t er_fm[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_WIDE, EF_RXT, EF_TXT, EF_SQ, EF_POW, EF_SCAN, END };
static const uint8_t er_rx[] = { EF_NAME, EF_RX, EF_MODE, EF_WIDE, EF_SQ, EF_SCAN, END };	// AM, SSB: receive only
static const uint8_t er_dmr[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_CC, EF_TS, EF_TG, EF_GRP, EF_RXG, EF_ID, EF_POW, EF_SCAN, END };
static const uint8_t er_p25[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_NAC, EF_TNAC, EF_TG, EF_GRP, EF_RXG, EF_SEL, EF_ID, EF_POW, EF_SCAN, END };
static const uint8_t er_nxdn[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_RAN, EF_TRAN, EF_TG, EF_GRP, EF_RXG, EF_SEL, EF_ID, EF_POW, EF_SCAN, END };
static const uint8_t er_dpmr[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_DCC, EF_TG, EF_GRP, EF_RXG, EF_SEL, EF_ID, EF_POW, EF_SCAN, END };
static const uint8_t er_ysf[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_YSFVW, EF_DGTX, EF_DGRX, EF_ROOM, EF_POW, EF_SCAN, END };	// 1.7: Voice DN / VW
static const uint8_t er_m17[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_CAN, EF_CANONLY, EF_M17TO, EF_M17REF, EF_M17MOD, EF_POW, EF_SCAN, END };
static const uint8_t er_ds[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_DSROUTE, EF_DSRPT, EF_DSUR, EF_DSREF, EF_DSNUM, EF_DSMOD, EF_POW, EF_SCAN, END };
static const uint8_t er_tetra[] = { EF_NAME, EF_ZONE, EF_RX, EF_MODE, EF_NET, END };	// receive only, never in a scan
#define TETRA_NEW (-1)	// ed_mz: a new zone for it, made when it is saved
static uint8_t ed_tetra;	// from the TETRA app: the zone can be picked, and leaving goes back there
static int ed_shown(int f)	// a row that only matters with another's value
{
	char nm[8];
	switch (f) {
	case EF_DSRPT: { int r = chm_ds_route(&ed_c); return r >= 1 && r <= 26; }
	case EF_DSNUM: case EF_DSMOD: return DSREFL_KIND(chm_ds_refl(&ed_c)) != DSR_NONE || ed_dsk;
	case EF_M17MOD: return chm_m17_refl(&ed_c, nm, 0);
	case EF_ZONE: return ed_tetra;
	}
	return 1;
}
static void ed_build(void)	// the mode's rows; the row in use stays the same field where it can
{
	int cur = ui_screen_list()->count > 0 && ui_screen_list()->selected < ed_nr ? ed_rows[ui_screen_list()->selected] : EF_NAME, m = ed_mode_of(&ed_c);
	const uint8_t *r = m == 100 || m == 101 ? er_rx : m == CHM_DMR ? er_dmr : m == CHM_P25 ? er_p25 : m == CHM_NXDN || m == CHM_NXDN96 ? er_nxdn :
		m == CHM_DPMR ? er_dpmr : m == CHM_YSF ? er_ysf : m == CHM_M17 ? er_m17 : m == CHM_DSTAR ? er_ds : m == CHM_TETRA ? er_tetra : er_fm;
	ed_nr = 0;
	for (; *r != END; r++) if (ed_shown(*r)) ed_rows[ed_nr++] = *r;
	int sel = 0, top = ui_screen_list()->top, had = ui_screen_list()->count > 0; for (int i = 0; i < ed_nr; i++) if (ed_rows[i] == cur) sel = i;
	list_set(ui_screen_list(), ed_nr, sel, ed_row);
	if (had) {			// the same view where it can be (a row that comes or goes moves only the rows below it)
		if (top > ed_nr - list_visible(ui_screen_list())) top = ed_nr - list_visible(ui_screen_list());
		if (top < 0) top = 0;
		if (sel >= top && sel < top + list_visible(ui_screen_list())) ui_screen_list()->top = top;
	}
}
static int ed_kind(void)	// the talk group names that go with the mode (chans.h)
{
	switch (ed_c.digital) { case CHM_DMR: return TGN_DMR; case CHM_P25: return TGN_P25; case CHM_NXDN: case CHM_NXDN96: return TGN_NXDN; case CHM_DPMR: return TGN_DPMR; }
	return 0;
}
static int ed_dec(uint32_t hz) { return hz % 100 == 0 ? 4 : hz % 10 == 0 ? 5 : 6; }	// 1.7: 446.10625 shows whole (it showed 446.1062)
static char *put_named(char *p, int kind, uint32_t n)	// "3100 USA" (the saved name, if any)
{
	p = kind == TGN_DPMR ? dpmr_id_put(p, n) : put_u(p, n, 1, ' ');	// (1.7: dPMR's as a dPMR radio shows it, "123456*")
	const char *nm = kind ? chans_tg_name(kind, n) : 0;
	if (nm) { *p++ = ' '; p = put_s(p, nm); }
	return p;
}
static void ed_row(int i, char *a, char *b)
{
	int f = i < ed_nr ? ed_rows[i] : EF_NAME, m = ed_c.digital;
	const char *lab = ef_label[f];
	if (f == EF_TG) lab = m == CHM_DPMR ? "Talk to" : ed_c.group ? "Talk group" : "Private ID";	// 1.7: one word for each, every mode
	put_s(a, lab);
	if (ed_typing && i == ui_screen_list()->selected) { char *p = put_s(b, ed_buf); put_s(p, "_"); return; }
	char nm[8]; int v;
	if (f == EF_ID && m == CHM_DPMR && chm_own_id(&ed_c)) { dpmr_id_put(b, chm_own_id(&ed_c)); return; }	// 1.7: 7 digits, as a dPMR radio shows it (0000042)
	switch (f) {
	case EF_NAME: put_s(b, ed_c.name); break;
	case EF_RX: put_freq(b, ed_c.rx, ed_dec(ed_c.rx)); break;
	case EF_TX: if (!ed_c.tx) put_s(b, "RX only"); else if (ed_c.tx == ed_c.rx) put_s(b, "Same"); else put_freq(b, ed_c.tx, ed_dec(ed_c.tx)); break;
	case EF_MODE: put_s(b, ed_mode_txt(ed_mode_of(&ed_c))); break;
	case EF_WIDE: put_s(b, ed_c.wide ? "Wide" : "Narrow"); break;
	case EF_RXT: put_tone(b, ed_c.rx_tone); break;
	case EF_TXT: put_tone(b, ed_c.tx_tone); break;
	case EF_TG:
		if (!ed_c.tg) put_s(b, m == CHM_DMR ? "-" : "Default");
		else if (m == CHM_DPMR && ed_c.tg == 0xFFFFFF) put_s(b, "All call");
		else if ((m == CHM_P25 || m == CHM_NXDN || m == CHM_NXDN96) && ed_c.tg == 65535 && ed_c.group) put_s(b, "All call");
		else if (ed_c.group || m == CHM_DPMR) put_named(b, ed_kind(), ed_c.tg);
		else put_u(b, ed_c.tg, 1, ' ');
		break;
	case EF_CC: put_u(b, ed_c.cc, 1, ' '); break;
	case EF_TS: put_s(b, ed_c.ts == 2 ? "2" : "1"); break;
	case EF_GRP: put_s(b, ed_c.group ? "Group" : "Private"); break;
	case EF_RXG: if (!ed_c.rxg) put_s(b, "None"); else { char n9[9] = ""; char *p = put_u(b, ed_c.rxg, 1, ' '); chans_rxg(ed_c.rxg, n9, 0); if (n9[0]) { *p++ = ' '; put_s(p, n9); } } break;
	case EF_SQ: if (!ed_c.sq) put_s(b, "Default"); else put_u(b, (uint32_t)(ed_c.sq - 1), 1, ' '); break;
	case EF_POW: put_s(b, ed_c.power == 1 ? "Low" : ed_c.power == 2 ? "Mid" : ed_c.power == 3 ? "High" : "Default"); break;
	case EF_SCAN: put_s(b, ed_c.skip ? "Skip" : "On"); break;
	case EF_ID: if (!chm_own_id(&ed_c)) put_s(b, "Default"); else put_u(b, chm_own_id(&ed_c), 1, ' '); break;
	case EF_NAC: v = chm_nac_rx(&ed_c); if (v < 0) put_s(b, "Default"); else if (chm_nac_any(v)) put_s(b, v == 0xF7F ? "Any (F7F)" : "Any (F7E)"); else put_hex3(b, v); break;
	case EF_TNAC: v = chm_nac_tx(&ed_c); if (v < 0) put_s(b, "Same"); else put_hex3(b, v); break;
	case EF_SEL: put_s(b, chm_selective(&ed_c) ? "My calls" : "Every call"); break;
	case EF_RAN: v = chm_ran_rx(&ed_c); if (v < 0) put_s(b, "Default"); else if (!v) put_s(b, "Any (0)"); else put_u(b, (uint32_t)v, 1, ' '); break;
	case EF_TRAN: v = chm_ran_tx(&ed_c); if (v < 0) put_s(b, "Same"); else put_u(b, (uint32_t)v, 1, ' '); break;
	case EF_DCC: v = chm_dpmr_cc(&ed_c); if (v < 0) put_s(b, "Default"); else put_u(b, (uint32_t)v, 1, ' '); break;
	case EF_DGTX: v = chm_dgid_tx(&ed_c); if (v < 0) put_s(b, "Default"); else put_u(b, (uint32_t)v, 2, '0'); break;
	case EF_DGRX: v = chm_dgid_rx(&ed_c); if (!v) put_s(b, "Open (all)"); else put_u(b, (uint32_t)v, 2, '0'); break;
	case EF_ROOM: if (!chm_room(&ed_c)) put_s(b, "None"); else put_named(b, TGN_YSF, chm_room(&ed_c)); break;
	case EF_YSFVW: v = chm_ysf_vw(&ed_c); put_s(b, v < 0 ? (radio_ysf_vw_default() ? "Default (VW)" : "Default (DN)") : v ? "VW" : "DN"); break;
	case EF_NET: put_s(b, chm_tetra_direct(&ed_c) ? "Direct mode" : "Network"); break;
	case EF_ZONE: if (ed_mz == TETRA_NEW) tetra_zone_name(b, ed_c.rx); else put_s(b, zone_name(ed_mz + 3)); break;
	case EF_CAN: v = chm_can(&ed_c); if (v < 0) put_s(b, "Default"); else put_u(b, (uint32_t)v, 1, ' '); break;
	case EF_CANONLY: put_s(b, chm_can_only(&ed_c) ? "This CAN" : "Every CAN"); break;
	case EF_M17TO: v = chm_m17_to(&ed_c); put_s(b, v == M17TO_ALL ? "@ALL" : v == M17TO_ECHO ? "ECHO" : "Default"); break;
	case EF_M17REF: if (chm_m17_refl(&ed_c, nm, 0)) put_s(b, nm); else put_s(b, "None"); break;
	case EF_M17MOD: { char md; chm_m17_refl(&ed_c, nm, &md); b[0] = md ? md : '-'; b[1] = 0; break; }
	case EF_DSROUTE: v = chm_ds_route(&ed_c); if (!v) put_s(b, "Default"); else if (v == DS_DIRECT) put_s(b, "Direct"); else { char *p = put_s(b, "Repeater "); *p++ = (char)('A' + v - 1); *p = 0; } break;
	case EF_DSRPT: if (!chm_ds_rpt(&ed_c, nm)) put_s(b, "Default"); else put_s(b, nm); break;
	case EF_DSUR: v = chm_ds_ur(&ed_c); put_s(b, v == DSUR_CQ ? "CQCQCQ" : v == DSUR_ECHO ? "Echo" : "Default"); break;
	case EF_DSREF: { uint32_t r = chm_ds_refl(&ed_c); int k = r ? DSREFL_KIND(r) : ed_dsk; put_s(b, k == DSR_REF ? "REF" : k == DSR_XRF ? "XRF" : k == DSR_DCS ? "DCS" : "None"); break; }
	case EF_DSNUM: { uint32_t r = chm_ds_refl(&ed_c); if (!r) put_s(b, "-"); else put_u(b, (uint32_t)DSREFL_NUM(r), 3, '0'); break; }
	case EF_DSMOD: { uint32_t r = chm_ds_refl(&ed_c); b[0] = r ? (char)('A' + DSREFL_MOD(r) - 1) : '-'; b[1] = 0; break; }
	}
}
// the keys line follows the typing (1.7 test2: dPMR's '*' in Talk to was found by nobody: the line kept saying
// "*: cancel", which it does only before typing starts)
static const char *ched_keys(void)
{
	int f = ui_screen_list()->selected < ed_nr ? ed_rows[ui_screen_list()->selected] : EF_NAME;
	// (1.7 test2: where the lists themselves are made and changed was found by nobody: Contacts' RX lists page)
	if (!ed_typing && f == EF_RXG) return "OK P1 P2: pick a list   Back: save   *: cancel   Lists: Contacts > RX lists";
	if (!ed_typing) return "OK P1 P2: change   0-9: type   Back: save   *: cancel";
	if (f == EF_TG && ed_c.digital == CHM_DPMR) return "OK: done   Back: delete   *: any digit from here (765432*)";
	if (f == EF_RX || f == EF_TX) return "OK: done   Back: delete   *: the point";
	return "OK: done   Back: delete";
}
void ched_draw(void) { list_draw(ui_screen_list(), ed_i < 0 ? "New channel" : "Edit channel", ched_keys()); }
static void ched_open(int z, int i, const chan_t *src)		// i < 0: a new channel (src: what to start from)
{
	ed_tetra = 0;
	ed_mz = zone_mine_index(z); ed_i = i; ed_typing = 0; ed_dsk = 0;
	ed_c = *src; ed_o = ed_c; ed_msg = 0;
	if (i < 0) { if (!ed_c.cc) ed_c.cc = 1; if (!ed_c.ts) ed_c.ts = 1; ed_c.group = 1; }
	open_app(A_CHEDIT);
	ui_screen_list()->count = 0; ed_build();
	ched_draw();
}
void tetra_zone_name(char *t, uint32_t hz)	// (470 MHz itself is the end of the last band)
{
	uint32_t lo = (hz >= 470000000u ? 460000000u : hz) / 10000000u * 10u;
	t = put_s(t, "TETRA "); t = put_u(t, lo, 3, ' '); *t++ = '-'; put_u(t, lo + 10u, 3, ' ');
}
int tetra_zone(uint32_t hz)
{
	char t[20];
	tetra_zone_name(t, hz);
	for (int k = 0; k < chans_zones(); k++) if (!strcmp(chans_zone_name(k), t)) return k;
	return -1;
}
void ched_new_tetra(const chan_t *c)
{
	int z = tetra_zone(c->rx);		// (-1 is TETRA_NEW)
	ed_back_app = -1;
	ched_open(3, -1, c);
	ed_mz = z; ed_tetra = 1;
	ed_build(); ched_draw();
}
// the typed text: letters for names and callsigns (multi-tap), hex for a NAC, digits otherwise
static int ed_letters(int f) { return f == EF_NAME || f == EF_M17REF || f == EF_DSRPT; }
static int ed_typable(int f)
{
	return ed_letters(f) || f == EF_RX || f == EF_TX || f == EF_TG || f == EF_CC || f == EF_ID || f == EF_NAC || f == EF_TNAC || f == EF_RAN || f == EF_TRAN ||
		f == EF_DCC || f == EF_DGTX || f == EF_DGRX || f == EF_ROOM || f == EF_CAN || f == EF_DSNUM;
}
static uint32_t ed_num(void) { uint32_t v = 0; for (int i = 0; ed_buf[i]; i++) if (ed_buf[i] >= '0' && ed_buf[i] <= '9') v = v * 10 + (uint32_t)(ed_buf[i] - '0'); return v; }
static int ed_hex(void) { int v = 0; for (int i = 0; ed_buf[i]; i++) { char ch = ed_buf[i]; v = v * 16 + (ch >= 'A' ? ch - 'A' + 10 : ch - '0'); } return v; }
static void ched_commit_typing(void)
{
	if (!ed_typing) return;
	ed_typing = 0;
	int f = ui_screen_list()->selected < ed_nr ? ed_rows[ui_screen_list()->selected] : EF_NAME;
	if (f == EF_NAME) { if (ed_buf[0]) { memset(ed_c.name, 0, sizeof ed_c.name); strncpy(ed_c.name, ed_buf, 14); } return; }
	if (f == EF_M17REF) { if (!chm_set_m17_refl(&ed_c, ed_buf, 0)) ed_say("Not a reflector name"); else if (!ed_buf[0]) ed_say("No reflector"); ed_build(); return; }
	if (f == EF_DSRPT) { if (!chm_set_ds_rpt(&ed_c, ed_buf)) ed_say("7 letters at most"); return; }
	if (!ed_buf[0]) { if (f == EF_TX) ed_c.tx = ed_c.rx; return; }
	if (f == EF_RX || f == EF_TX) {
		uint32_t hz = ui_parse_mhz(ed_buf);
		if (hz < 16000000 || hz > 1300000000) { ed_say("Not a frequency"); return; }
		if (f == EF_RX) { int same = ed_c.tx == ed_c.rx; ed_c.rx = hz; if (same) ed_c.tx = hz; } else ed_c.tx = hz;
		return;
	}
	if (f == EF_TG && ed_c.digital == CHM_DPMR) {	// 1.7: a dPMR ID as a dPMR radio has it: 7 digits, or '*' for the rest
		uint32_t id = dpmr_id_parse(ed_buf);
		if (id == 0xFFFFFFFFu) ed_say("Not a dPMR ID: * can follow\n1 digit or 3 to 6");
		else { ed_c.tg = id; if (id >= 10000000u) ed_c.group = 1; }	// (a '*': a talk group)
		return;
	}
	if (f == EF_ID && ed_c.digital == CHM_DPMR && ed_num() > 9999999u) { ed_say("dPMR IDs have 7 digits"); return; }
	uint32_t v = ed_num();
	switch (f) {
	case EF_TG: {
		uint32_t mx = ed_c.digital == CHM_DMR ? 16777215 : ed_c.digital == CHM_P25 && !ed_c.group ? 16777215 : 65535;
		ed_c.tg = v > mx ? mx : v; break; }
	case EF_CC: ed_c.cc = (uint8_t)(v > 15 ? 15 : v); break;
	case EF_ID: chm_set_own_id(&ed_c, v); if (v && !chm_own_id(&ed_c)) ed_say("NXDN unit IDs: 1 to 65519"); break;
	case EF_NAC: chm_set_nac_rx(&ed_c, ed_hex() & 0xFFF); break;
	case EF_TNAC: chm_set_nac_tx(&ed_c, ed_hex() & 0xFFF); break;
	case EF_RAN: chm_set_ran_rx(&ed_c, v > 63 ? 63 : (int)v); break;
	case EF_TRAN: chm_set_ran_tx(&ed_c, v > 63 ? 63 : (int)v); break;
	case EF_DCC: chm_set_dpmr_cc(&ed_c, v > 63 ? 63 : (int)v); break;
	case EF_DGTX: chm_set_dgid_tx(&ed_c, v > 99 ? 99 : (int)v); break;
	case EF_DGRX: chm_set_dgid_rx(&ed_c, v > 99 ? 99 : (int)v); break;
	case EF_ROOM: chm_set_room(&ed_c, v > 99999 ? 99999 : v); break;
	case EF_CAN: chm_set_can(&ed_c, v > 15 ? 15 : (int)v); break;
	case EF_DSNUM: {
		uint32_t r = chm_ds_refl(&ed_c); int k = r ? DSREFL_KIND(r) : ed_dsk ? ed_dsk : DSR_REF, md = r ? DSREFL_MOD(r) : 3;
		if (v < 1 || v > 999) { ed_say("001 to 999"); break; }
		chm_set_ds_refl(&ed_c, DSREFL(k, v, md)); ed_dsk = 0; break; }
	}
}
static void ed_mode_set(int nm)		// a new mode: the old mode's own settings go (they mean something else in the new one)
{
	int was = ed_c.digital;
	ed_c.digital = (uint8_t)(nm >= 100 ? 0 : nm); ed_c.am = (uint8_t)(nm == 100 ? 1 : nm == 101 ? 2 : 0);
	if (ed_c.digital == ed_o.digital && ed_c.am == ed_o.am) {	// back on the mode it had: its settings as they were
		ed_c.tg = ed_o.tg; ed_c.group = ed_o.group; ed_c.rxg = ed_o.rxg; ed_c.rx_tone = ed_o.rx_tone; ed_c.tx_tone = ed_o.tx_tone;
		memcpy(ed_c.xt, ed_o.xt, sizeof ed_c.xt); memcpy(ed_c.xb, ed_o.xb, sizeof ed_c.xb); ed_c.x28 = ed_o.x28; ed_dsk = 0;
	} else if (ed_c.digital != was) {
		chm_reset(&ed_c); ed_dsk = 0;
		if (!(chm_has_tg(was) && chm_has_tg(ed_c.digital))) ed_c.tg = 0;	// (YSF's DG-ID, a DMR talk group: not the same thing)
		if (!chm_has_rxg(ed_c.digital)) ed_c.rxg = 0;
		if (ed_c.digital) ed_c.rx_tone = ed_c.tx_tone = 0;
		if (ed_c.digital == CHM_TETRA) ed_c.tx = 0; else if (was == CHM_TETRA && ed_c.tx == 0) ed_c.tx = ed_o.tx;
		if (!ed_c.tg) ed_c.group = 1;
	}
	ed_build();
}
// a value that steps: -1 "the radio's" first, then lo..hi, round
static int step_r(int v, int dir, int lo, int hi) { v += dir; if (v > hi) return -1; if (v < -1) return hi; if (v >= 0 && v < lo) return dir > 0 ? lo : -1; return v; }
static void ed_change(int f, int dir)	// OK (dir 1) and P1 / P2 on a row that steps through its values
{
	int v; char nm[8], md;
	switch (f) {
	case EF_MODE: { int i = 0, cur = ed_mode_of(&ed_c); for (int m = 0; m < ED_NMODES; m++) if (ed_modes[m] == cur) i = m;
		ed_mode_set(ed_modes[(i + dir + ED_NMODES) % ED_NMODES]); return; }
	case EF_RXG: ed_c.rxg = (uint8_t)((ed_c.rxg + dir + CH_RXG + 1) % (CH_RXG + 1)); break;	// 1.1.3
	case EF_SQ: ed_c.sq = (uint8_t)((ed_c.sq + dir + 11) % 11); break;
	case EF_POW: ed_c.power = (uint8_t)((ed_c.power + dir + 4) % 4); break;
	case EF_SCAN: ed_c.skip = !ed_c.skip; break;
	case EF_WIDE: ed_c.wide = !ed_c.wide; break;
	case EF_RXT: ed_c.rx_tone = tone_step(ed_c.rx_tone, dir); break;
	case EF_TXT: ed_c.tx_tone = tone_step(ed_c.tx_tone, dir); break;
	case EF_CC: ed_c.cc = (uint8_t)((ed_c.cc + dir + 16) % 16); break;
	case EF_TS: ed_c.ts = ed_c.ts == 2 ? 1 : 2; break;
	case EF_GRP: ed_c.group = !ed_c.group; break;
	case EF_TG: {			// the mode's saved talk groups (Contacts), in number order
		uint32_t n = chans_tg_step(ed_kind(), ed_c.tg, dir);
		if (n) { ed_c.tg = n; ed_c.group = 1; }
		else if (ed_c.digital == CHM_DPMR) ed_c.tg = ed_c.tg == 0xFFFFFF ? 0 : 0xFFFFFF;	// (dPMR: the all call)
		else ed_say("Type it, or save talk groups\nin Contacts");
		break; }
	case EF_ID: chm_set_own_id(&ed_c, 0); ed_say("Type an ID, or 0 for the radio's"); break;
	case EF_NAC: v = chm_nac_rx(&ed_c); chm_set_nac_rx(&ed_c, v < 0 ? (dir > 0 ? 0xF7E : 0x293) : v == 0xF7E || v == 0xF7F ? (dir > 0 ? 0x293 : -1) : v == 0x293 ? (dir > 0 ? -1 : 0xF7E) : -1); break;
	case EF_TNAC: v = chm_nac_tx(&ed_c); chm_set_nac_tx(&ed_c, v < 0 ? 0x293 : -1); break;
	case EF_SEL: chm_set_selective(&ed_c, !chm_selective(&ed_c)); break;
	case EF_RAN: chm_set_ran_rx(&ed_c, step_r(chm_ran_rx(&ed_c), dir, 0, 63)); break;
	case EF_TRAN: chm_set_ran_tx(&ed_c, step_r(chm_ran_tx(&ed_c), dir, 0, 63)); break;
	case EF_DCC: chm_set_dpmr_cc(&ed_c, step_r(chm_dpmr_cc(&ed_c), dir, 0, 63)); break;
	case EF_DGTX: chm_set_dgid_tx(&ed_c, step_r(chm_dgid_tx(&ed_c), dir, 0, 99)); break;
	case EF_DGRX: v = chm_dgid_rx(&ed_c) + dir; chm_set_dgid_rx(&ed_c, v < 0 ? 99 : v > 99 ? 0 : v); break;
	case EF_ROOM: { uint32_t n = chans_tg_step(TGN_YSF, chm_room(&ed_c), dir); if (n) chm_set_room(&ed_c, n); else ed_say("Type a room number"); break; }
	case EF_YSFVW: v = chm_ysf_vw(&ed_c) + 1 + dir; chm_set_ysf_vw(&ed_c, (v + 3) % 3 - 1); break;	// Default, DN, VW
	case EF_CAN: chm_set_can(&ed_c, step_r(chm_can(&ed_c), dir, 0, 15)); break;
	case EF_NET: chm_set_tetra_direct(&ed_c, !chm_tetra_direct(&ed_c)); break;
	case EF_ZONE: { int n = chans_zones() + 1; ed_mz = (ed_mz + 1 + dir + n) % n - 1; break; }	// (TETRA_NEW, then yours)
	case EF_CANONLY: chm_set_can_only(&ed_c, !chm_can_only(&ed_c)); if (chm_can_only(&ed_c) && chm_can(&ed_c) < 0) ed_say("Set the channel's CAN first"); break;
	case EF_M17TO: chm_set_m17_to(&ed_c, (chm_m17_to(&ed_c) + dir + 3) % 3); break;
	case EF_M17REF: {		// the M17 Project's reflectors, in order (m17_refl.h); OK types one
		int i = -1; chm_m17_refl(&ed_c, nm, &md);
		for (int k = 0; k < M17REF_N && nm[0] && i < 0; k++) { char s[9]; memcpy(s, m17_refl[k], 8); s[8] = 0; if (!strcmp(s, nm)) i = k; }
		i = (i + dir + M17REF_N + 1) % (M17REF_N + 1);	// (the step past the last: none; from none, the first or the last)
		if (i == M17REF_N) chm_set_m17_refl(&ed_c, 0, 0); else { char s[9]; memcpy(s, m17_refl[i], 8); s[8] = 0; chm_set_m17_refl(&ed_c, s, md ? md : 'A'); }
		ed_build(); return; }
	case EF_M17MOD: chm_m17_refl(&ed_c, nm, &md); md = (char)(md ? md + dir : 'A'); if (md > 'Z') md = 'A'; if (md < 'A') md = 'Z'; chm_set_m17_refl(&ed_c, nm, md); break;
	case EF_DSROUTE: {		// Default, Direct, then a repeater's module A..Z
		static const uint8_t order[] = { 0, DS_DIRECT, 2, 3, 1, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26 };	// (B, C, A first: 70 cm, 2 m, 23 cm)
		int r = chm_ds_route(&ed_c), i = 0; for (int k = 0; k < (int)sizeof order; k++) if (order[k] == r) i = k;
		chm_set_ds_route(&ed_c, order[(i + dir + (int)sizeof order) % (int)sizeof order]); ed_build(); return; }
	case EF_DSRPT: chm_set_ds_rpt(&ed_c, 0); ed_say("The gateway's callsign\n(OK types one)"); break;
	case EF_DSUR: chm_set_ds_ur(&ed_c, (chm_ds_ur(&ed_c) + dir + 3) % 3); break;
	case EF_DSREF: {		// None, REF, XRF, DCS: a reflector of that kind (the number and module stay)
		uint32_t r = chm_ds_refl(&ed_c); int k = r ? DSREFL_KIND(r) : ed_dsk; k = (k + dir + 4) % 4;
		if (!k) { chm_set_ds_refl(&ed_c, 0); ed_dsk = 0; }
		else if (r) chm_set_ds_refl(&ed_c, DSREFL(k, DSREFL_NUM(r), DSREFL_MOD(r)));
		else { int first = k == DSR_REF ? 0 : k == DSR_XRF ? DREF_N_REF : DREF_N_REF + DREF_N_XRF; const char *s = dstar_refl[first]; int n = (s[0] - '0') * 100 + (s[1] - '0') * 10 + (s[2] - '0');
			chm_set_ds_refl(&ed_c, DSREFL(k, n ? n : 1, 3)); }
		ed_build(); return; }
	case EF_DSNUM: {		// the gateways' list of that kind (dstar_refl.h), in order
		uint32_t r = chm_ds_refl(&ed_c); if (!r) return;
		int k = DSREFL_KIND(r), first = k == DSR_REF ? 0 : k == DSR_XRF ? DREF_N_REF : DREF_N_REF + DREF_N_XRF, n = k == DSR_REF ? DREF_N_REF : k == DSR_XRF ? DREF_N_XRF : DREF_N_DCS;
		int i = 0, cur = DSREFL_NUM(r);
		for (int j = 0; j < n; j++) { const char *s = dstar_refl[first + j]; if ((s[0] - '0') * 100 + (s[1] - '0') * 10 + (s[2] - '0') == cur) i = j; }
		for (int t = 0; t < n; t++) {
			i = (i + dir + n) % n; const char *s = dstar_refl[first + i]; int num = (s[0] - '0') * 100 + (s[1] - '0') * 10 + (s[2] - '0');
			if (num >= 1) { chm_set_ds_refl(&ed_c, DSREFL(k, num, DSREFL_MOD(r))); break; }
		}
		break; }
	case EF_DSMOD: { uint32_t r = chm_ds_refl(&ed_c); if (!r) return; int md = (DSREFL_MOD(r) - 1 + dir + 26) % 26 + 1; chm_set_ds_refl(&ed_c, DSREFL(DSREFL_KIND(r), DSREFL_NUM(r), md)); break; }
	default: break;
	}
}
static void ched_leave(int save)
{
	ched_commit_typing();
	if (save && ed_c.digital == CHM_TETRA) {
		if (ed_c.rx < 380000000 || ed_c.rx > 470000000) { ui_toast("TETRA: 380 to 470 MHz"); return; }	// (still in the editor: * leaves it)
		ed_c.tx = 0;
	}
	if (ed_tetra && !save) { open_app(A_TETRA); return; }
	int ok = 1, z = ed_mz + 3;
	if (save && ed_mz == TETRA_NEW) {
		char nm[20];
		tetra_zone_name(nm, ed_c.rx);
		if ((ed_mz = tetra_zone(ed_c.rx)) < 0) ed_mz = radio_new_zone(nm);	// (there already: that one)
		z = ed_mz + 3;
		if (ed_mz < 0) { ui_toast("Not saved: no room for a zone"); return; }
	}
	if (save) {
		if (!ed_c.rx) { ed_msg = "No receive frequency: not saved"; save = 0; }
		else ok = ed_i < 0 ? chans_add(ed_mz, ui_screen_list()->count >= 0 ? ed_back_app : -1, &ed_c) : chans_set(ed_mz, ed_i, &ed_c);
	}
	channels_open(z);
	if (save && ed_i >= 0) { ui_screen_list()->selected = ed_i; ui_screen_list()->top = ui_screen_list()->selected >= list_visible(ui_screen_list()) ? ui_screen_list()->selected - list_visible(ui_screen_list()) + 1 : 0; }
	if (save && ed_i < 0 && ok) { int n = zone_len(z), at = ed_back_app < 0 || ed_back_app > n - 1 ? n - 1 : ed_back_app; ui_screen_list()->selected = at; ui_screen_list()->top = ui_screen_list()->selected >= list_visible(ui_screen_list()) ? ui_screen_list()->selected - list_visible(ui_screen_list()) + 1 : 0; }
	ui_switch_app_view(A_CHANNELS); channels_draw();
	if (save) ui_toast(!ok ? "Not saved: flash full or busy" : ed_msg ? ed_msg : "Saved");
	else if (ed_msg) ui_toast(ed_msg);
	ed_msg = 0;
}
static void ed_show(int all)	// the screen after a change: the rows (or only this one), then any message
{
	if (all) ched_draw(); else { list_row(ui_screen_list(), ui_screen_list()->selected); list_hint(ui_screen_list(), ched_keys()); }	// (the keys: typing may have ended)
	if (ed_msg) { ui_toast(ed_msg); ed_msg = 0; }
}
void ched_key(int k)
{
	int f = ui_screen_list()->selected < ed_nr ? ed_rows[ui_screen_list()->selected] : EF_NAME;
	if (k == K_BACK) { if (ed_typing) { int n = (int)strlen(ed_buf); if (n) ed_buf[n - 1] = 0; else { ed_typing = 0; list_hint(ui_screen_list(), ched_keys()); } list_row(ui_screen_list(), ui_screen_list()->selected); return; } ched_leave(1); return; }
	if (k == K_STAR && !ed_typing) { ched_leave(0); ui_toast("Not changed"); return; }
	if (k == K_UP || k == K_DOWN) {
		if (ed_typing) {
			int n = ed_nr; uint8_t was[20]; memcpy(was, ed_rows, sizeof was);
			ched_commit_typing(); ed_build();
			if (n != ed_nr || memcmp(was, ed_rows, sizeof was)) ched_draw(); else { list_row(ui_screen_list(), ui_screen_list()->selected); list_hint(ui_screen_list(), ched_keys()); }
		}
		{ const char *h0 = ched_keys(); list_key(ui_screen_list(), k); if (ched_keys() != h0) list_hint(ui_screen_list(), ched_keys()); }	// (the RX list row's own line)
		if (ed_msg) { ui_toast(ed_msg); ed_msg = 0; }
		return;
	}
	if (ed_typing && k == K_OK) { ched_commit_typing(); ed_build(); ed_show(1); return; }
	if (k >= K_0 && k <= K_9 && ed_typable(f)) {
		if (!ed_typing) { ed_typing = 1; ed_buf[0] = 0; ui_name_multitap_reset(); list_hint(ui_screen_list(), ched_keys()); }
		int n = (int)strlen(ed_buf), d = k - K_0;
		if (ed_letters(f)) ui_name_multitap(ed_buf, f == EF_NAME ? 13 : 7, k);
		else if (f == EF_NAC || f == EF_TNAC) {	// hex: 2 also A B C, 3 also D E F (pressed again in a second)
			static const char *const hx[10] = { "0", "1", "2ABC", "3DEF", "4", "5", "6", "7", "8", "9" };
			if (ui_name_entry_repeat(d) && n && hx[d][1]) { const char *s = hx[d]; int j = 0; while (s[j] && s[j] != ed_buf[n - 1]) j++; ed_buf[n - 1] = s[s[j] && s[j + 1] ? j + 1 : 0]; }
			else if (n < 3) { ed_buf[n] = (char)('0' + d); ed_buf[n + 1] = 0; }
			ui_name_entry_note(d);
		}
		else if (n < 11) { ed_buf[n] = (char)('0' + d); ed_buf[n + 1] = 0; }
		list_row(ui_screen_list(), ui_screen_list()->selected); return;
	}
	if (k == K_STAR && ed_typing && (f == EF_RX || f == EF_TX)) { int n = (int)strlen(ed_buf); if (n < 11) { ed_buf[n] = '.'; ed_buf[n + 1] = 0; } list_row(ui_screen_list(), ui_screen_list()->selected); return; }
	if (k == K_STAR && ed_typing && f == EF_TG && ed_c.digital == CHM_DPMR) {	// 1.7: dPMR's '*', any digit from here on
		int n = (int)strlen(ed_buf); if (n < 7 && (!n || ed_buf[n - 1] != '*')) { ed_buf[n] = '*'; ed_buf[n + 1] = 0; } list_row(ui_screen_list(), ui_screen_list()->selected); return;
	}
	if (k == K_HASH && f == EF_TX) { ed_c.tx = ed_c.tx ? 0 : ed_c.rx; list_row(ui_screen_list(), ui_screen_list()->selected); return; }	// #: receive only / back
	if (k == K_OK || k == K_P1 || k == K_P2) {
		int dir = k == K_P1 ? -1 : 1;
		if (ed_typing) ched_commit_typing();	// (P1 / P2 while typing: what was typed first)
		if (k == K_OK && (f == EF_NAME || f == EF_RX || f == EF_TX || f == EF_TG || f == EF_ID || f == EF_ROOM || f == EF_M17REF || f == EF_DSRPT || f == EF_DSNUM)) {
			ed_typing = 1; ed_buf[0] = 0; ui_name_multitap_reset(); list_row(ui_screen_list(), ui_screen_list()->selected); list_hint(ui_screen_list(), ched_keys()); return;	// OK types these (P1 / P2 step)
		}
		int n = ed_nr; uint8_t was[20]; memcpy(was, ed_rows, sizeof was);
		if (f != EF_NAME && f != EF_RX && f != EF_TX) ed_change(f, dir);
		ed_build();
		ed_show(n != ed_nr || memcmp(was, ed_rows, sizeof was));
	}
}

// ---- your zones in the channel list: # edit, * delete (twice), 2 / 8 move, 5 add here, 7 priority, 1 find, 3 / 9 page ----
static uint32_t del_ms = 999999; static int del_i = -1;
static int channels_key11(int k)	// 1: handled
{
	int mine = zone_is_mine(ch_zone);
	if (k == K_1) { open_app(A_FIND); return 1; }
	if ((k == K_3 || k == K_9) && ui_screen_list()->count) {	// a page up / down
		int step = k == K_9 ? list_visible(ui_screen_list()) : -list_visible(ui_screen_list());
		ui_screen_list()->selected = ui_screen_list()->selected + step < 0 ? 0 : ui_screen_list()->selected + step >= ui_screen_list()->count ? ui_screen_list()->count - 1 : ui_screen_list()->selected + step;
		ui_screen_list()->top = ui_screen_list()->selected < ui_screen_list()->top ? ui_screen_list()->selected : ui_screen_list()->selected >= ui_screen_list()->top + list_visible(ui_screen_list()) ? ui_screen_list()->selected - list_visible(ui_screen_list()) + 1 : ui_screen_list()->top;
		channels_draw(); return 1;
	}
	if (k == K_7 && ui_screen_list()->count) {
		if (zone_chan(ch_zone, ui_screen_list()->selected)->digital == CHM_TETRA) { ui_toast("Not on a TETRA channel"); return 1; }
		int pz, pi; if (radio_prio(&pz, &pi) && pz == ch_zone && pi == ui_screen_list()->selected) { radio_set_prio(-1, 0); ui_toast("Priority channel off"); }
		else { radio_set_prio(ch_zone, ui_screen_list()->selected); ui_toast(ui_setting(SET_PRIOW)->v ? "Priority channel set" : "Priority set: turn on Settings >\nScan & more > Priority ch."); }
		return 1;
	}
	if (k == K_4 && ui_screen_list()->count) {		// 1.3: left out of scans for good, or back in
		if (zone_chan(ch_zone, ui_screen_list()->selected)->digital == CHM_TETRA) { ui_toast("Scans skip TETRA channels"); return 1; }
		int on = !radio_chan_skip(ch_zone, ui_screen_list()->selected);
		if (radio_chan_skip_set(ch_zone, ui_screen_list()->selected, on)) { list_row(ui_screen_list(), ui_screen_list()->selected); ui_toast(on ? "Left out of scans" : "Back in the scans"); }
		else ui_toast("Yours, Memories and WaveX's channels only");
		return 1;
	}
	if (!mine) return 0;
	if (k == K_HASH && ui_screen_list()->count) { ched_open(ch_zone, ui_screen_list()->selected, zone_chan(ch_zone, ui_screen_list()->selected)); return 1; }
	if (k == K_5) {				// a new channel after this one: what the radio is on now
		chan_t c; memset(&c, 0, sizeof c);
		if (radio_is_vfo()) {
			static const uint8_t rec[9] = { 0, 1, 3, 2, 4, 5, 6, 7, 8 };	// the card's modes (FM DMR P25 NXDN NXDN96 dPMR YSF M17 D-STAR) as the record's
			c.rx = rv.hz; c.tx = radio_tx_hz(); c.rx_tone = radio_tone(); c.tx_tone = radio_tx_tone(); c.wide = (uint8_t)radio_wide();
			c.digital = rv.mode <= 8 ? rec[rv.mode] : 0;	// 1.4: the VFO's mode (only DMR was kept: a P25 or NXDN frequency became an FM channel)
			if (!c.digital && (rv.mode == 9 || rv.am)) c.am = rv.mode == 9 ? 2 : 1;	// SSB / AM (the air band): receive only
			strcpy(c.name, "New");
		}
		else c = *zone_chan(radio_zone(), radio_index());
		c.cc = c.cc ? c.cc : 1; c.ts = c.ts ? c.ts : 1;
		ed_back_app = ui_screen_list()->count ? ui_screen_list()->selected + 1 : 0;
		ched_open(ch_zone, -1, &c); return 1;
	}
	if (k == K_STAR && ui_screen_list()->count) {
		if (del_i == ui_screen_list()->selected && del_ms < 2000) {
			del_i = -1;
			int ok = chans_remove(zone_mine_index(ch_zone), ui_screen_list()->selected);
			int keep = ui_screen_list()->selected; channels_open(ch_zone); ui_screen_list()->selected = keep < ui_screen_list()->count ? keep : ui_screen_list()->count - 1; if (ui_screen_list()->selected < 0) ui_screen_list()->selected = 0; ui_screen_list()->top = ui_screen_list()->selected >= list_visible(ui_screen_list()) ? ui_screen_list()->selected - list_visible(ui_screen_list()) + 1 : 0;
			channels_draw(); ui_toast(ok ? "Deleted" : "Not deleted"); return 1;
		}
		del_i = ui_screen_list()->selected; del_ms = 0; ui_toast("Press * again to delete"); return 1;
	}
	if ((k == K_2 || k == K_8) && ui_screen_list()->count > 1) {
		int to = ui_screen_list()->selected + (k == K_8 ? 1 : -1);
		if (to < 0 || to >= ui_screen_list()->count) return 1;
		if (chans_move(zone_mine_index(ch_zone), ui_screen_list()->selected, to)) { ui_screen_list()->selected = to; ui_screen_list()->top = ui_screen_list()->selected < ui_screen_list()->top ? ui_screen_list()->selected : ui_screen_list()->selected >= ui_screen_list()->top + list_visible(ui_screen_list()) ? ui_screen_list()->selected - list_visible(ui_screen_list()) + 1 : ui_screen_list()->top; channels_draw(); }
		else ui_toast("Not moved");
		return 1;
	}
	return 0;
}
static int zones_key11(int k)
{
	if (k != K_HASH) return 0;
	char nm[80] = "My channels"; int n = chans_zones();
	if (n) { char *p = put_s(nm, "Zone "); put_u(p, (uint32_t)n + 1, 1, ' '); }
	int z = radio_new_zone(nm);	// 1.2: the zone in use keeps its place (radio_channels_reload took it back to WaveX)
	if (z < 0) { ui_toast("No room for another zone"); return 1; }
	channels_open(3 + z); ui_switch_app_view(A_CHANNELS); channels_draw();
	ui_toast("New zone: 5 adds a channel"); return 1;
}

// ---- Find: type part of a name (letters on 2-9); every zone is searched ----
#define NFOUND 40
static char fd_q[13]; static int fd_n; static uint8_t fd_z[NFOUND]; static uint16_t fd_i[NFOUND]; static int fd_dirty;
static int has_text(const char *s, const char *q)
{
	for (; *s; s++) {
		int i = 0;
		while (q[i] && s[i]) { char a = s[i], b = q[i]; if (a >= 'a' && a <= 'z') a = (char)(a - 32); if (a != b) break; i++; }
		if (!q[i]) return 1;
	}
	return 0;
}
static void find_run(void)
{
	fd_n = 0;
	if (!fd_q[0]) return;
	for (int z = 0; z < zone_count() && fd_n < NFOUND; z++)
		for (int i = 0, n = zone_len(z); i < n && fd_n < NFOUND; i++)
			if (has_text(zone_chan(z, i)->name, fd_q)) { fd_z[fd_n] = (uint8_t)z; fd_i[fd_n] = (uint16_t)i; fd_n++; }
}
static void find_row(int i, char *a, char *b)
{
	const chan_t *c = zone_chan(fd_z[i], fd_i[i]);
	strncpy(a, c->name, 12); a[12] = 0;
	put_freq(b, c->rx, 3);
}
void find_draw(void)
{
	app_title("Find");
	gfx_round(CARD_X, LIST_Y - 6, CARD_W, 30, 10, C_CARD, C_BG);
	gfx_fill(16, LIST_Y, 190, 18, C_CARD);
	gfx_text(&f_small, 16, LIST_Y, fd_q[0] ? fd_q : "Type a name: keys 2-9", fd_q[0] ? C_TEXT : C_DIM, C_CARD);	// 1.7: it ran out of its box
	gfx_fill(0, LIST_Y + 30, SAFE_W, list_visible(ui_screen_list()) * list_row_height(ui_screen_list()) - 30 + 30, C_BG);
	int save_top = ui_screen_list()->top;
	// the results under the search box: four rows
	int rows = fd_n - ui_screen_list()->top < 4 ? fd_n - ui_screen_list()->top : 4;
	for (int r = 0; r < rows; r++) {
		int i = ui_screen_list()->top + r, y = LIST_Y + 32 + r * 40, sel = i == ui_screen_list()->selected;
		char a[64] = "", b[64] = "";
		find_row(i, a, b);
		fit_dots(&f_small, a, 204 - gfx_text_w(&f_small, b) - 8 - 16);	// 1.7: a long name stops short of the frequency
		gfx_round(6, y, 208, 38, 10, sel ? C_SELBG : C_CARD, C_BG);
		gfx_text(&f_small, 16, y + 10, a, sel ? C_SELTX : C_TEXT, sel ? C_SELBG : C_CARD);
		gfx_text_r(&f_small, 204, y + 10, b, sel ? C_SELTX : C_DIM, sel ? C_SELBG : C_CARD);
	}
	if (fd_q[0] && !fd_n) gfx_text_c(&f_small, SAFE_W / 2, LIST_Y + 60, "Nothing found", C_DIM, C_BG);
	ui_screen_list()->top = save_top;
	gfx_text_c(&f_tiny, SAFE_W / 2, 276, "OK: listen   Up Dn: pick   Back: delete", C_DIM, C_BG);
}
void find_open(void) { fd_q[0] = 0; fd_n = 0; ui_screen_list()->selected = ui_screen_list()->top = 0; ui_screen_list()->count = 0; ui_name_multitap_reset(); }
void find_key(int k)
{
	if (k >= K_0 && k <= K_9) { ui_name_multitap(fd_q, 12, k); fd_dirty = 1; find_run(); ui_screen_list()->selected = ui_screen_list()->top = 0; find_draw(); return; }
	if (k == K_OK && fd_n) { radio_select(fd_z[ui_screen_list()->selected], fd_i[ui_screen_list()->selected]); ui_open_home(); return; }
	if ((k == K_UP || k == K_DOWN) && fd_n) {
		ui_screen_list()->selected = (ui_screen_list()->selected + (k == K_DOWN ? 1 : fd_n - 1)) % fd_n;
		if (ui_screen_list()->selected < ui_screen_list()->top) ui_screen_list()->top = ui_screen_list()->selected;
		if (ui_screen_list()->selected >= ui_screen_list()->top + 4) ui_screen_list()->top = ui_screen_list()->selected - 3;
		find_draw();
	}
}
int find_back(void) { int n = (int)strlen(fd_q); if (!n) return 0; fd_q[n - 1] = 0; ui_name_multitap_reset(); find_run(); ui_screen_list()->selected = ui_screen_list()->top = 0; find_draw(); return 1; }


void channels_key(int k)
{
	if (ch_edit) {				// renaming a memory: multi-tap letters
		int n = (int)strlen(ch_name);
		if (k >= K_0 && k <= K_9) {
			static const char *const nt[10] = { " 0", "-/1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };
			int d = k - K_0, m = (int)strlen(nt[d]);
			if (d == ch_tap && ch_tap_ms < 1000 && n) { ch_tapi = (ch_tapi + 1) % m; ch_name[n - 1] = nt[d][ch_tapi]; }
			else if (n < 11) { ch_tapi = 0; ch_name[n] = nt[d][0]; ch_name[n + 1] = 0; }
			ch_tap = d; ch_tap_ms = 0;
		} else if (k == K_OK) { if (n) radio_rename(ui_screen_list()->selected, ch_name); ch_edit = 0; channels_open(ZONE_MEM); ui_toast("Renamed"); }
		channels_draw(); return;
	}
	if (channels_key11(k)) return;
	if (k == K_8 && ch_zone == ZONE_MEM && dmr_offer[0]) {	// save the channel someone shared
		char nm[17] = ""; uint32_t v[5] = { 0 }; int f = 0, n = 0; const char *s = dmr_offer;
		while (*s && *s != '|' && n < 12) nm[n++] = *s++;
		nm[n] = 0;
		while (*s && f < 5) { s++; uint32_t x = 0; while (*s >= '0' && *s <= '9') x = x * 10 + (uint32_t)(*s++ - '0'); v[f++] = x; }
		int w = *s == '|' ? s[1] == '1' : 1;
		if (f >= 2 && radio_mem_add(nm, v[0], v[1], (uint16_t)v[2], (uint16_t)v[3], w)) { dmr_offer[0] = 0; channels_open(ZONE_MEM); ui_toast("Shared channel saved"); }
		else ui_toast("Memories full or bad channel");
		channels_draw(); return;
	}
	if (k == K_0 && ui_screen_list()->count) {			// share this channel over DMR (to the talk group you're on)
		const chan_t *c = zone_chan(ch_zone, ui_screen_list()->selected);
		char t[80], *p = put_s(t, "#WXH ");
		for (int i = 0; i < 12 && c->name[i]; i++) *p++ = c->name[i] == '|' ? ' ' : c->name[i];
		*p++ = '|'; p = put_u(p, c->rx, 1, ' '); *p++ = '|'; p = put_u(p, c->tx, 1, ' '); *p++ = '|'; p = put_u(p, c->rx_tone, 1, ' ');
		*p++ = '|'; p = put_u(p, c->tx_tone, 1, ' '); *p++ = '|'; *p++ = c->wide ? '1' : '0'; *p = 0;
		if (rv.mode != 1) { ui_toast("Sharing goes over DMR: switch to DMR"); return; }
		ui_toast(radio_text_send(t) ? "Channel shared" : radio_tx_why());
		return;
	}
	if (k == K_HASH && ch_zone == ZONE_MEM && ui_screen_list()->count) { ch_edit = 1; ch_name[0] = 0; ch_tap = -1; channels_draw(); return; }
	if (k == K_OK && ui_screen_list()->count) { radio_select(ch_zone, ui_screen_list()->selected); ui_open_home(); return; }
	if (k == K_STAR && ch_zone == ZONE_MEM && ui_screen_list()->count) {
		radio_delete(ZONE_MEM, ui_screen_list()->selected);
		channels_open(ZONE_MEM); channels_draw(); ui_toast("Deleted"); return;
	}
	if ((k == K_P1 || k == K_P2) && zone_count() > 1) {
		channels_open(zmap_step(ch_zone, k == K_P2 ? 1 : -1));	// 1.1.3: the shown zones only
		channels_draw(); return;
	}
	list_key(ui_screen_list(), k);
}

void zones_key(int k)
{
	if (zones_key11(k)) return;
	if (k == K_OK && ui_screen_list()->count) { channels_open(zmap[ui_screen_list()->selected]); ui_switch_app_view(A_CHANNELS); channels_draw(); return; }
	if (k == K_STAR && ui_screen_list()->count && zone_is_mine(zmap[ui_screen_list()->selected])) {	// 1.1.3: delete one of your zones (* twice)
		int z = zmap[ui_screen_list()->selected];
		if (zdel_z != z || del_ms > 3000) { zdel_z = z; del_ms = 0; zones_draw(); return; }
		ui_toast("Deleting...");
		int ok = radio_delete_zone(z);	// 1.2: the zone in use follows the numbers
		zdel_z = -1;
		zmap_build(); zones_list_set(ui_screen_list()->selected < zmap_n ? ui_screen_list()->selected : zmap_n - 1);
		ui_toast(ok ? "Zone deleted" : "Couldn't delete it"); zones_draw(); return;
	}
	if (k == K_0 && ui_screen_list()->count) {		// 1.3: in channel mode, or out of it
		int z = zmap[ui_screen_list()->selected], on = !radio_zone_ch(z);
		zdel_z = -1;
		if (!radio_zone_ch_set(z, on)) { ui_toast("Couldn't save that"); return; }
		// 1.3.1: ticked while the radio is on a zone that isn't ticked (or on the VFO): the radio goes to it, its
		// first channel, so home shows the zone just picked (it stayed on the old zone before)
		int moved = on && zone_len(z) && (radio_is_vfo() || !radio_zone_ch(radio_zone()));
		if (moved) radio_select(z, 0);
		zones_draw();
		ui_toast(!on ? "Out of channel mode" : moved ? "In channel mode: on this zone now" : radio_zone_ch_count() > 1 ? "In channel mode with the others" : zone_len(z) ? "In channel mode" : "In channel mode (no channels yet)");
		return;
	}
	if (k == K_7 && ui_screen_list()->count && zone_is_mine(zmap[ui_screen_list()->selected])) {	// 1.3: rename one of your zones
		zr_z = zmap[ui_screen_list()->selected]; zr_on = 1; ui_name_multitap_reset();
		strncpy(zr_buf, zone_name(zr_z), 16); zr_buf[16] = 0;
		zones_draw(); return;
	}
	if (k == K_STAR && ui_screen_list()->count) {		// 1.3: not one of yours: say why * does nothing here
		int z = zmap[ui_screen_list()->selected];
		ui_toast(z == 0 ? "Built in. Settings can hide it" : z == ZONE_MEM ? "Open it: * deletes a memory" : z == ZONE_RPT ? "Loaded from the PC page"
			: zone_is_codeplug(z) ? "Old zone: 5 copies it" : "Part of this firmware");
		return;
	}
	if (k == K_5 && ui_screen_list()->count && zone_is_codeplug(zmap[ui_screen_list()->selected])) {	// 1.1.3: an old radio zone into your zones
		ui_toast("Copying...");
		int nz = radio_copy_zone(zmap[ui_screen_list()->selected]);
		zmap_build(); zones_list_set(nz >= 0 ? zmap_pos(nz) : ui_screen_list()->selected);
		ui_toast(nz >= 0 ? "Copied to your zones" : "No room for another zone"); zones_draw(); return;
	}
	zdel_z = -1;
	list_key(ui_screen_list(), k);
	if (k == K_UP || k == K_DOWN) list_hint(ui_screen_list(), zone_hint());
}

void channel_delete_elapsed(uint32_t ms) { del_ms += ms; }
void channel_name_elapsed(uint32_t ms) { ch_tap_ms += ms; }
