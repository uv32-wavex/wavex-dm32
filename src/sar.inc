// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// ---- Tools > Distress beacons: Cospas-Sarsat 406 MHz EPIRB / ELT / PLB (first generation, b406.c), as the APRS LoRa+
// app's 406 MHz receiver, and 121.5 MHz homing. The radio listens on 406.031 MHz (P1 / P2: 406.025 / 406.037), lists
// the beacons heard (an alert in red, a self-test in grey), and a beacon's card has its identification, protocol,
// position (with distance and bearing from your GPS) and GO TO. *: 121.5 MHz (AM, the air band) with a large signal
// bar and its peak, to home in on the beacon's homing transmitter. Included by ui.c ----
static const uint32_t sar_hz[] = { 406031000, 406025000, 406037000 };
#define NSAR ((int)(sizeof sar_hz / sizeof sar_hz[0]))
static int sar_fi, sar_moved, sar_pv, sar_pz, sar_pi, sar_sel, sar_view = -1, sar_homing; static uint32_t sar_ph;
static int16_t sar_peak = -999; static uint32_t sar_peak_ms, sar_s, sar_ms;
static int sar_order[NB406];		// the list newest first

static int sar_sort(void)
{
	int n = nb406;
	for (int i = 0; i < n; i++) sar_order[i] = i;
	for (int i = 1; i < n; i++) { int v = sar_order[i], j = i; while (j > 0 && b406_list[sar_order[j - 1]].last_s < b406_list[v].last_s) { sar_order[j] = sar_order[j - 1]; j--; } sar_order[j] = v; }
	return n;
}
static char *sar_age(char *p, uint32_t s)	// "12 s ago", "3 min ago", "2 h ago"
{
	uint32_t a = sar_s - s;
	if (a < 60) { p = put_u(p, a, 1, ' '); return put_s(p, " s ago"); }
	if (a < 3600) { p = put_u(p, a / 60, 1, ' '); return put_s(p, " min ago"); }
	p = put_u(p, a / 3600, 1, ' '); return put_s(p, " h ago");
}
static char *sar_where(char *p, const b406_msg_t *m)	// "12.3 km 245°" from here, or the position
{
	if (!m->has_pos) return put_s(p, "no position");
	if (gps.fix || gps.had_fix) {
		uint32_t km10 = geo_metres_e5(gps.lat_e5, gps.lon_e5, m->lat_e5, m->lon_e5) / 100u;
		p = put_dist10(p, km10); *p++ = ' '; p = put_u(p, (uint32_t)geo_bearing_e5(gps.lat_e5, gps.lon_e5, m->lat_e5, m->lon_e5), 3, '0');
		return p;
	}
	p = put_coord(p, m->lat_e5, 0); *p++ = ' '; return put_coord(p, m->lon_e5, 1);
}
static color_t sar_col(const b406_msg_t *m) { return b406_distress(m) ? C_RED : m->selftest || m->test ? C_DIM : C_ORANGE; }
static void sar_status(void)
{
	char t[48], *p = put_freq(t, rv.hz, 3);
	p = put_s(p, sar_homing ? " MHz  AM  homing" : " MHz  FM  listening");
	gfx_text_panel(10, 50, 200, 16, C_BG, (gfx_item_t[]){ { &f_tiny, SAFE_W / 2 - gfx_text_w(&f_tiny, t) / 2, 52, sar_homing ? C_ORANGE : C_CYAN, t } }, 1);
}
static void sar_list_draw(void)
{
	app_title("BEACONS 406");
	sar_status();
	int n = sar_sort();
	if (!n) {
		gfx_round(6, 70, 208, 150, 14, C_CARD, C_BG);
		gfx_text_c(&f_small, SAFE_W / 2, 100, "Listening for", C_DIM, C_CARD);
		gfx_text_c(&f_small, SAFE_W / 2, 122, "EPIRB, ELT and PLB", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 154, "406 MHz, first generation", C_DIM, C_CARD);
		char t[40], *p = put_s(t, "syncs "); p = put_u(p, b406_syncs, 1, ' '); p = put_s(p, "  BCH errors "); put_u(p, b406_bad, 1, ' ');
		gfx_text_c(&f_tiny, SAFE_W / 2, 180, t, C_DIM, C_CARD);
	}
	if (sar_sel >= n) sar_sel = n ? n - 1 : 0;
	int top = sar_sel > 2 ? sar_sel - 2 : 0;
	for (int r = 0; r < 3 && top + r < n; r++) {
		const b406_beacon_t *b = &b406_list[sar_order[top + r]];
		const b406_msg_t *m = &b->m;
		int y = 70 + r * 60, sel = top + r == sar_sel;
		color_t bg = sel ? C_SEP : C_CARD, c = sar_col(m);
		char a[48], l2[48], l3[48], *p;
		p = put_s(a, m->type[0] ? m->type : "Beacon"); p = put_s(p, " "); put_s(p, m->hexid);
		p = put_s(l2, m->id[0] ? m->id : m->proto); if (m->selftest) put_s(p, "  SELF-TEST");
		p = sar_where(l3, m); p = put_s(p, "  "); p = put_u(p, b->bursts, 1, ' '); p = put_s(p, "x  "); sar_age(p, b->last_s);
		gfx_item_t it[4] = { { &f_small, 18, y + 4, c, a }, { &f_tiny, 18, y + 25, C_TEXT, l2 }, { &f_tiny, 18, y + 39, C_DIM, l3 } };
		gfx_text_round(6, y, 208, 54, 12, bg, C_BG, it, 3);
		gfx_fill(6 + 5, y + 10, 3, 34, c);
	}
	gfx_text_c(&f_tiny, SAFE_W / 2, 274, "OK: card   *: 121.5 homing", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 290, "P1/P2: 406.031 / .025 / .037", C_DIM, C_BG);
}
static void sar_card_draw(void)
{
	const b406_beacon_t *b = &b406_list[sar_order[sar_view]];
	const b406_msg_t *m = &b->m;
	color_t c = sar_col(m);
	app_title(b406_distress(m) ? "DISTRESS" : m->selftest ? "SELF-TEST" : "BEACON");
	char r[10][48], *p;
	p = put_s(r[0], m->type[0] ? m->type : "Beacon"); p = put_s(p, "  "); put_s(p, m->hexid);
	put_s(r[1], m->proto);
	p = put_s(r[2], m->id[0] ? m->id : "-"); p = put_s(p, "   country "); put_u(p, m->country, 1, ' ');
	if (m->has_pos) { p = put_coord(r[3], m->lat_e5, 0); *p++ = ' '; put_coord(p, m->lon_e5, 1); } else put_s(r[3], "No position");
	p = put_s(r[4], m->src == 1 ? "Internal GNSS" : m->src == 2 ? "External GNSS" : "");
	if (m->homing) { p = put_s(p, m->src ? "  " : ""); put_s(p, m->homing == 2 ? "121.5 homing" : "no homing"); }
	p = put_s(r[5], "From here: "); if (m->has_pos && (gps.fix || gps.had_fix)) sar_where(p, m); else put_s(p, m->has_pos ? "no GPS fix" : "-");
	p = put_u(r[6], b->bursts, 1, ' '); p = put_s(p, " bursts, last "); sar_age(p, b->last_s);
	p = put_s(r[7], "first "); sar_age(p, b->first_s); if (m->fixed) { p = put_s(r[7] + strlen(r[7]), "  "); p = put_u(p, m->fixed, 1, ' '); put_s(p, " bits fixed"); }
	strncpy(r[8], m->hex, 15); r[8][15] = 0; put_s(r[9], strlen(m->hex) > 15 ? m->hex + 15 : "");
	const int Y = 52;
	gfx_item_t it[10] = { { &f_small, 18, Y + 6, c, r[0] }, { &f_tiny, 18, Y + 30, C_TEXT, r[1] }, { &f_tiny, 18, Y + 46, C_TEXT, r[2] },
		{ &f_small, 18, Y + 66, C_TEXT, r[3] }, { &f_tiny, 18, Y + 90, C_DIM, r[4] }, { &f_small, 18, Y + 108, C_CYAN, r[5] },
		{ &f_tiny, 18, Y + 132, C_DIM, r[6] }, { &f_tiny, 18, Y + 146, C_DIM, r[7] }, { &f_tiny, 18, Y + 164, C_DIM, r[8] }, { &f_tiny, 18, Y + 178, C_DIM, r[9] } };
	gfx_text_round(6, Y, 208, 196, 14, C_CARD, C_BG, it, 10);
	gfx_fill(6 + 5, Y + 10, 3, 30, c);
	gfx_text_c(&f_tiny, SAFE_W / 2, 256, m->has_pos ? "OK: GO TO   Back: the list" : "Back: the list", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 272, "*: 121.5 MHz homing", C_DIM, C_BG);
}
static void sar_homing_draw(int full)	// a big signal bar and its peak (held 5 s), the dBm
{
	if (full) {
		app_title("HOMING 121.5");
		gfx_text_c(&f_tiny, SAFE_W / 2, 250, "Turn and walk where it peaks", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 266, "a directional antenna helps", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 290, "*: back to 406   0: peak reset", C_DIM, C_BG);
	}
	sar_status();
	int d = rf.dbm, lo = -130, hi = -40, w = 180;
	if (d > sar_peak) { sar_peak = (int16_t)d; sar_peak_ms = 0; }
	int x = (d - lo) * w / (hi - lo), xp = (sar_peak - lo) * w / (hi - lo);
	x = x < 0 ? 0 : x > w ? w : x; xp = xp < 0 ? 0 : xp > w ? w : xp;
	color_t c = rv.level >= 9 ? C_RED : rv.level >= 7 ? C_ORANGE : rv.level >= 4 ? C_YELLOW : C_CYAN;
	char t[24], *p = put_s(t, d < 0 ? "-" : ""); p = put_u(p, (uint32_t)(d < 0 ? -d : d), 1, ' '); put_s(p, " dBm");
	char pk[24]; p = put_s(pk, "peak "); p = put_s(p, sar_peak < 0 ? "-" : ""); p = put_u(p, (uint32_t)(sar_peak < 0 ? -sar_peak : sar_peak), 1, ' '); put_s(p, " dBm");
	gfx_item_t it[2] = { { &f_big, 20, 84, C_TEXT, t }, { &f_small, 20, 126, C_ORANGE, pk } };
	gfx_text_round(6, 70, 208, 92, 14, C_CARD, C_BG, it, 2);
	for (int y = 0; y < 40; y++) {
		color_t row[200];
		for (int k = 0; k < 200; k++) row[k] = C_BG;
		for (int k = 0; k < w; k++) row[10 + k] = k < x ? c : C_SEP;
		if (xp >= 2) { row[10 + xp - 1] = C_ORANGE; row[10 + xp - 2] = C_ORANGE; }
		gfx_row(10, 176 + y, row, 200);
	}
}
static void sar_draw(void) { if (sar_homing) sar_homing_draw(1); else if (sar_view >= 0 && sar_view < nb406) sar_card_draw(); else { sar_view = -1; sar_list_draw(); } }
static void sar_tune(void)
{
	if (sar_homing) { radio_b406(0); radio_vfo(121500000); }
	else { radio_vfo(sar_hz[sar_fi]); radio_b406(1); }
}
static void sar_open(void)
{
	if (!sar_moved) { sar_moved = 1; sar_pv = radio_is_vfo(); sar_pz = radio_zone(); sar_pi = radio_index(); sar_ph = rv.hz; }
	sar_view = -1; radio_force_fm(1); sar_tune(); sar_draw();
}
static void sar_leave(void)
{
	radio_b406(0);
	radio_force_fm(0);
	if (!sar_moved) return;
	sar_moved = 0;
	if (rf.hz != sar_hz[sar_fi] && rf.hz != 121500000) return;
	if (sar_pv) radio_vfo(sar_ph); else radio_select(sar_pz, sar_pi);
}
static int sar_back(void)	// Back inside the app: from a card or homing to the list
{
	if (sar_homing) { sar_homing = 0; sar_tune(); sar_draw(); return 1; }
	if (sar_view >= 0) { sar_view = -1; sar_draw(); return 1; }
	return 0;
}
static void sar_key(int k)
{
	if (k == K_STAR) { sar_homing = !sar_homing; sar_peak = -999; sar_tune(); sar_draw(); return; }
	if (sar_homing) { if (k == K_0) { sar_peak = -999; sar_homing_draw(0); } return; }
	if (sar_view >= 0) {
		const b406_msg_t *m = &b406_list[sar_order[sar_view]].m;
		if (k == K_OK && m->has_pos) { char nm[12]; strncpy(nm, m->hexid, 11); nm[11] = 0; nav_goto(2, nm, m->lat_e5, m->lon_e5); }
		return;
	}
	if (k == K_P1 || k == K_P2) { sar_fi = (sar_fi + (k == K_P2 ? 1 : NSAR - 1)) % NSAR; sar_tune(); sar_draw(); return; }
	if (k == K_DOWN && nb406) { sar_sel = (sar_sel + 1) % nb406; sar_list_draw(); return; }
	if (k == K_UP && nb406) { sar_sel = (sar_sel + nb406 - 1) % nb406; sar_list_draw(); return; }
	if (k == K_OK && nb406) { sar_view = sar_sel; sar_draw(); return; }
}
// every 100 ms, the app open or not: beacons heard; an alert opens its card (and the alert window, ui.c)
static int sar_tick(uint32_t ms)
{
	if ((sar_ms += ms) >= 1000) { sar_ms -= 1000; sar_s++; b406_tick_s(sar_s); }
	int f = b406_new();
	if (screen == S_APP && app_id == A_SAR) {
		if (sar_homing) { static uint32_t t; if ((t += ms) >= 200) { t = 0; if ((sar_peak_ms += 200) >= 5000) { sar_peak = (int16_t)rf.dbm; sar_peak_ms = 0; } sar_homing_draw(0); } }
		else if (f >= 0 && sar_view < 0) sar_list_draw();
		else { static uint32_t t; if ((t += ms) >= 5000 && sar_view < 0) { t = 0; sar_list_draw(); } }	// the ages
	}
	return f;
}
