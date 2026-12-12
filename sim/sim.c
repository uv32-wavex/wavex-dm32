// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 simulator: the firmware's screens on a PC. Usage: sim "key key ..." out.rgb565
// Keys: 0-9 * # ok back up down p1 p2 sk1 sk2. Writes the 240 x 320 panel as RGB565, little endian.
#include "../src/pcread.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../src/gfx.h"
#include "../src/ui.h"
#include "../src/gps.h"
#include "../src/radio.h"
#include "../src/settings.h"
#include "../src/p25.h"
void gps_power(int on) { (void)on; }
void gps_poll(void) {}

static color_t fb[LCD_H][LCD_W];
static int wx, wy, ww, wh, cx, cy;

void disp_init(void) { memset(fb, 0, sizeof fb); }
void disp_window(int x, int y, int w, int h) { wx = x; wy = y; ww = w; wh = h; cx = x; cy = y; }
static void put(color_t c)
{
	if (cx >= 0 && cx < LCD_W && cy >= 0 && cy < LCD_H) fb[cy][cx] = c;
	if (++cx >= wx + ww) { cx = wx; cy++; }
}
void disp_color(color_t c, uint32_t n) { while (n--) put(c); }
void disp_push(const color_t *px, uint32_t n) { while (n--) put(*px++); }

static int key_of(const char *s)
{
	static const char *names[K_COUNT] = { "", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "*", "#",
		"ok", "back", "up", "down", "p1", "p2", "sk1", "sk2", "ptt" };
	for (int k = 1; k < K_COUNT; k++) if (!strcmp(s, names[k])) return k;
	return 0;
}

int main(int argc, char **argv)
{
	disp_init();
	settings_load();
#ifndef WASM
	if (getenv("SIM_POKE")) {	// tests: saved bytes before the first screen, "v0=0,x254=1,x230=3,f=1"
		char pk[512]; strncpy(pk, getenv("SIM_POKE"), sizeof pk - 1); pk[sizeof pk - 1] = 0;
		for (char *t = strtok(pk, ","); t; t = strtok(0, ",")) {
			int i = atoi(t + 1); char *e = strchr(t, '='); if (!e) continue;
			if (t[0] == 'v' && i >= 0 && i < 24) saved.v[i] = (uint8_t)atoi(e + 1);
			if (t[0] == 'x' && i >= 0 && i < 255) saved.x[i] = (uint8_t)atoi(e + 1);
			if (t[0] == 'f') saved.vfo = (uint8_t)atoi(e + 1);		// f=1: the radio starts on the VFO (with the offset and tone poked)
			if (t[0] == 'm' && i >= 0 && i < NMEM) {	// a memory: m3=146520000
				mem_t *m = &saved.mem[i]; memset(m, 0, sizeof *m); sprintf(m->name, "M%d", i); m->rx = m->tx = (uint32_t)atol(e + 1); m->wide = 1; m->used = 1;
			}
		}
	}
#endif
#ifndef WASM
	if (getenv("SIM_TGN")) {	// tests: talk group names, "1:91=My world,2:100=Dispatch" (kind:number=name)
		extern unsigned char *sim_ch_mem(void); int sim_ch_hit(uint32_t, uint32_t);
		static struct { uint32_t key; char name[13]; } e[64]; int n = 0;
		char tg[1024]; strncpy(tg, getenv("SIM_TGN"), sizeof tg - 1); tg[sizeof tg - 1] = 0;
		for (char *t = strtok(tg, ","); t && n < 64; t = strtok(0, ",")) {
			char *c = strchr(t, ':'), *q = strchr(t, '='); if (!c || !q) continue;
			e[n].key = (uint32_t)atoi(t) << 24 | (uint32_t)atol(c + 1); strncpy(e[n].name, q + 1, 12); n++;
		}
		for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (e[j].key < e[i].key) { __typeof__(e[0]) x = e[i]; e[i] = e[j]; e[j] = x; }
		sim_ch_hit(0xF80000u, 1);
		unsigned char *m = sim_ch_mem() + 46 * 4096;
		memcpy(m, "WXTN", 4); m[4] = (unsigned char)n; m[5] = 0; m[6] = 16; m[7] = 0; memset(m + 8, 0, 8);
		for (int i = 0; i < n; i++) { unsigned char *r = m + 16 + 16 * i; r[0] = (unsigned char)e[i].key; r[1] = (unsigned char)(e[i].key >> 8); r[2] = (unsigned char)(e[i].key >> 16); r[3] = (unsigned char)(e[i].key >> 24); memset(r + 4, 0, 12); memcpy(r + 4, e[i].name, strlen(e[i].name)); }
	}
#endif
	ui_init();
	radio_init();
	ui_redraw();
	{ const char *radio_boot_note(void); void ui_toast(const char *); const char *n = radio_boot_note(); if (n) ui_toast(n); }
#ifdef WAVEX_NORPT
	{ int n = radio_boot_clean();	// a personal build kept clean: its one-time clean-up ran (radio.c)
	  if (n >= 0) {
		static char t[64] = "Repeaters and offsets removed\n";
		char *q = t + 30, d[6]; int k = 0;
		do { d[k++] = (char)('0' + n % 10); n /= 10; } while (n && k < 5);
		while (k) *q++ = d[--k];
		for (const char *w = " channels taken out"; *w;) *q++ = *w++;
		*q = 0;
		void ui_toast(const char *); ui_clean_start(); ui_redraw(); ui_toast(t);
	  } }
#endif
	if (argc > 1) {
		char *buf = strdup(argv[1]);	// (a script of any length: 1023 characters were all that ran before)
		for (char *t = strtok(buf, " "); t; t = strtok(0, " ")) {
			if (!strcmp(t, "gps") || !strcmp(t, "gps2d")) {	// a fix in New York, ten satellites
				// APRS+: four constellations, GSA with the satellites of the fix (gps2d: a poor 2D fix)
				int d2 = !strcmp(t, "gps2d");
				const char *n[] = {
					d2 ? "$GNGGA,083015.00,4042.7680,N,07400.3600,W,1,03,6.8,,M,,,,*00" : "$GNGGA,083015.00,4042.7680,N,07400.3600,W,1,11,0.9,184.0,M,,,,*00",
					d2 ? "$GNGSA,A,2,02,13,18,,,,,,,,,,9.9,6.8,1.0,1*00" : "$GNGSA,A,3,02,05,07,13,18,24,,,,,,,1.5,0.9,1.2,1*00",
					d2 ? "$GNGSA,A,2,,,,,,,,,,,,,9.9,6.8,1.0,3*00" : "$GNGSA,A,3,04,11,19,,,,,,,,,,1.5,0.9,1.2,3*00",
					d2 ? "$GNGSA,A,2,,,,,,,,,,,,,9.9,6.8,1.0,4*00" : "$GNGSA,A,3,21,27,,,,,,,,,,,1.5,0.9,1.2,4*00",
					"$GPGSV,2,1,08,02,65,045,42,05,40,120,38,07,22,200,31,09,12,300,18*00",
					"$GPGSV,2,2,08,13,70,250,44,18,55,160,40,24,35,010,33,29,15,270,*00",
					"$GLGSV,1,1,03,68,48,310,29,77,25,085,21,83,09,190,*00",
					"$GAGSV,1,1,04,04,58,205,39,11,33,060,35,19,27,335,30,36,06,140,14*00",
					"$BDGSV,1,1,03,21,44,275,36,27,19,115,27,30,07,020,*00",
					"$GNRMC,083015.00,A,4042.7680,N,07400.3600,W,0.0,0.0,061226,,,A*00" };
				for (unsigned i = 0; i < sizeof n / sizeof n[0]; i++) {	// checksums filled in here
					char line[128]; strcpy(line, n[i]);
					unsigned char x = 0; char *p = line + 1; while (*p != '*') x ^= (unsigned char)*p++;
					sprintf(p, "*%02X\r\n", x);
					for (char *q = line; *q; q++) gps_byte(*q);
				}
				rv.battery = 84; rv.battery_mv = 8120;
				ui_tick(1000); ui_redraw(); continue;
			}
			if (!strcmp(t, "gpsmove")) {	// APRS+: under way, 12.4 knots on 228
				const char *l = "$GNRMC,083016.00,A,4042.7680,N,07400.3600,W,12.4,228.0,061226,,,A*00"; char b[100]; unsigned char x = 0; for (const char *q = l + 1; *q != '*'; q++) x ^= (unsigned char)*q;
				sprintf(b, "%.*s*%02X\r\n", (int)(strchr(l, '*') - l), l, x); for (char *q = b; *q; q++) gps_byte(*q);
				ui_tick(1000); ui_redraw(); continue;
			}
			if (!strncmp(t, "gpslost:", 8)) {	// APRS+: the fix lost so many seconds ago
				const char *l = "$GNRMC,083016.00,V,,,,,,,061226,,,N*6E\r\n"; for (const char *q = l; *q; q++) gps_byte(*q);
				gps_tick((uint32_t)atoi(t + 8) * 1000u); ui_tick(1000); ui_redraw(); continue;
			}
			if (!strcmp(t, "logo")) { void boot_logo(void); void boot_jingle(int, int); boot_logo(); boot_jingle(0, 1); continue; }
			if (!strncmp(t, "sig:", 4)) { void sim_sig(char k); sim_sig(t[4]); continue; }
			if (!strncmp(t, "open:", 5)) { void ui_demo_open(int); ui_demo_open(atoi(t + 5)); continue; }	// an app by its tile
			if (!strcmp(t, "mycall")) { strcpy(saved.call, "N0CALL"); saved.ssid = 9; continue; }	// APRS+: a callsign for the APRS demo
			if (!strcmp(t, "aprsdemo")) {	// APRS+: APRS stations, a message and an object, as if heard
				void aprs_inject(const char *tnc2, int kind);
				static const char *const demo[] = {
					"EA7URC-3>APMI06,WIDE2-1:!4045.12NS07357.80W#PHG5130 Digipeater W3",
					"K2ABC-9>APDR16,EA7URC-3*,WIDE2-1:=4048.30N/07402.10W>210/045/A=000312 APRSdroid",
					"W2XYZ-7>T2SP0W,WIDE1-1:`c0ol!O[/>Monitoring 145.500=",
					"N2WX>APRS:!4038.50N/07410.20W_220/004g010t068r000p000P000h55b10132WX station",
					"K2ABC-9>APDR16,WIDE1-1::N0CALL-9 :Hello from APRSdroid, are you around?{12",
					"N2OEM>APDW17,WIDE2-1:;EOC      *101830z4041.00N/07359.00Wo Emergency Ops Center",
					"KD2FX-5>APZWVX,WIDE1-1:=4044.00N/07355.00W[FX.25 test",
				};
				for (unsigned i = 0; i < sizeof demo / sizeof demo[0]; i++) { aprs_inject(demo[i], i == 6 ? 1 : i == 3 ? 2 : 0); for (int ms = 0; ms < 200; ms += 10) { radio_tick(10); ui_tick(10); } }
				continue;
			}
			if (!strcmp(t, "aprsenv") && getenv("SIM_APRS")) {	// pictures: your own APRS lines, SIM_APRS="line|line|..."
				void aprs_inject(const char *tnc2, int kind);
				static char ev[2048]; strncpy(ev, getenv("SIM_APRS"), sizeof ev - 1);
				for (char *l = ev, *e; l && *l; l = e) {
					e = strchr(l, '|'); if (e) *e++ = 0;
					aprs_inject(l, 0); for (int ms = 0; ms < 200; ms += 10) { radio_tick(10); ui_tick(10); }
				}
				continue;
			}
			if (!strcmp(t, "aprsemerg")) { void aprs_inject(const char *, int); aprs_inject("EA7SOS-9>APZWVX:=4046.00N/07358.00W>EMERGENCY accident", 0); for (int ms = 0; ms < 300; ms += 10) { radio_tick(10); ui_tick(10); } continue; }
			if (!strcmp(t, "banner")) { void ui_demo_banner(void); ui_demo_banner(); continue; }
			if (!strcmp(t, "holdback")) { ui_key_raw(K_BACK); for (int ms = 0; ms < 1600; ms += 10) ui_tick(10); ui_key_raw(0); continue; }
			if (!strncmp(t, "hold:", 5)) {	// a key held for 0.9 s, then let go: hold:sk1
				int hk = key_of(t + 5);
				ui_key_raw(hk); ui_key(hk);
				for (int ms = 0; ms < 900; ms += 10) { radio_tick(10); ui_tick(10); }
				ui_key_raw(0);
				for (int ms = 0; ms < 100; ms += 10) { radio_tick(10); ui_tick(10); }
				continue;
			}
			if (!strncmp(t, "tap:", 4)) {	// a short press and release (the keys that act on release): tap:*
				int tk = key_of(t + 4);
				ui_key_raw(tk); ui_key(tk);
				for (int ms = 0; ms < 100; ms += 10) { radio_tick(10); ui_tick(10); }
				ui_key_raw(0);
				for (int ms = 0; ms < 100; ms += 10) { radio_tick(10); ui_tick(10); }
				continue;
			}
			if (!strncmp(t, "p25call:", 8)) {	// tests: a P25 group call heard on this talk group
				extern p25_state_t p25; p25.lc_ok = 1; p25.group = 1; p25.tg = (uint16_t)atoi(t + 8); p25.src = 1234567; p25.nac = 0x293; p25.active = 1;
				rv.rx = 1; ui_redraw(); for (int ms = 0; ms < 300; ms += 10) ui_tick(10);
				continue;
			}
			if (!strncmp(t, "ssdvair:", 8)) {	// APRS+ (EA7JRS): SSDV packets (a file of 256-byte ones) sent as the APRS LoRa+
				// tracker sends them in FSK (preamble, 2D D4, the packet without its 0x55; 4800 Bd, ramps of about a bit),
				// as the discriminator's 8 kHz audio into the receiver, the app taking them as they come
				void sim_ssdv_air(const char *f); sim_ssdv_air(t + 8); continue;
			}
			if (!strncmp(t, "tz:", 3)) { void ui_demo_tz(int); ui_demo_tz(atoi(t + 3)); continue; }	// pictures: a time zone by its number (6 Eastern)
			if (!strcmp(t, "crash")) { void ui_crash_screen(uint32_t, uint32_t); ui_crash_screen(2, 0x0301ABCDu); continue; }	// what a crash shows
			if (!strcmp(t, "quiet")) { void sim_stations(int n); sim_stations(0); continue; }	// tests: nothing on the air
			if (!strncmp(t, "pcnote:", 7)) {	// pictures: what the PC is doing over the cable (1.3.1), pcnote:w12 r5 s f c
				void ui_pc_note(const char *, uint32_t, uint32_t, int); char k = t[7]; uint32_t v = (uint32_t)atoi(t + 8);
				if (k == 'w') ui_pc_note("writing channels", v, 47, 0); else if (k == 'r') ui_pc_note("reading channels", v, 48, 0);
				else if (k == 'f') ui_pc_note("Channels written", 0, 0, 1); else if (k == 'c') ui_pc_note("Settings saved\nTurn the radio off and on", 0, 0, 1);
				else ui_pc_note("writing settings", 0, 0, 0);
				continue;
			}
			if (!strcmp(t, "dstartx")) { extern char sim_dstar_ur[9], sim_dstar_rpt1[9]; printf("%s|%s|", sim_dstar_rpt1, sim_dstar_ur); continue; }
			if (!strcmp(t, "gwtx")) { extern char sim_m17_dst[10]; extern uint32_t sim_gw_dst; extern int sim_gw_grp; printf("%s|%u%s|", sim_m17_dst, sim_gw_dst, sim_gw_grp ? "" : "p"); continue; }	// tests: the last M17 / TG destination	// tests: the last D-STAR header sent (EA7JRS)
			if (!strcmp(t, "who")) { printf("%s|", rv.name); continue; }	// tests: the channel the radio is on
			if (!strcmp(t, "PTT")) { ui_ptt(1); continue; }
			if (!strcmp(t, "PTTUP")) { ui_ptt(0); continue; }
			if (!strncmp(t, "t:", 2)) {	// let time pass: t:500 = half a second
				for (int ms = atoi(t + 2); ms > 0; ms -= 10) { radio_tick(10); ui_tick(10); }
				continue;
			}
			if (!strncmp(t, "rx:", 3)) { rv.rx = 1; rv.level = (uint8_t)atoi(t + 3); ui_redraw(); continue; }
			int k = key_of(t);
			if (k) ui_key(k);
			// a key that can wait to see whether it is held (the side keys, P1 / P2) acts when it is let go: one tick
			// with no key down, so that "sk1 sk1 sk1" is three presses as on the radio and not one held key
			if (k == K_SK1 || k == K_SK2 || k == K_P1 || k == K_P2) { radio_tick(10); ui_tick(10); }
		}
	}
	FILE *f = fopen(argc > 2 ? argv[2] : "out.rgb565", "wb");
	fwrite(fb, sizeof fb, 1, f);
	fclose(f);
#ifndef WASM
	if (getenv("SIM_CRC")) {	// tests (1.4.1): 'h' as the PC gets it, and the channel area it was taken from
		static uint8_t w[4096], o[256]; int len = pcread_crcs(0, w, o);
		printf("crc len=%d n=%d", len, o[1]); for (int s = 0; s < o[1]; s++) printf(" %08x", (unsigned)(o[2 + 4 * s] | o[3 + 4 * s] << 8 | o[4 + 4 * s] << 16 | (unsigned)o[5 + 4 * s] << 24)); printf("\n");
		FILE *cf = fopen(getenv("SIM_CRC"), "wb"); if (cf) { for (uint32_t s = 0; s < 48; s++) { flash_read(0xF80000u + 4096u * s, w, 4096); fwrite(w, 1, 4096, cf); } fclose(cf); }
	}
	if (getenv("SIM_PCREAD")) {	// tests (1.4.1): what the PC reads with 'k' and 'c', page by page as it asks (pcread.c)
		static uint8_t o[1100]; int first = 0, total = 0, zn[200], nz = 0;
		do {
			pcread_zones(first, o); total = o[0]; int k = o[2];
			for (int j = 0; j < k && nz < 200; j++) {
				const uint8_t *e = o + 3 + PCR_ZENT * j;
				printf("zone %d kind=%d flags=%d n=%d name=%s\n", first + j, e[0], e[1], e[2] | e[3] << 8, (const char *)e + 4);
				zn[nz++] = e[2] | e[3] << 8;
			}
			if (!k) break;
			first += k;
		} while (first < total);
		for (int z = 0; z < nz; z++) {
			int got = 0, bad = 0;
			for (int i0 = 0; ; ) {
				pcread_chans(z, i0, o); int k = o[3];
				if (o[0] != z || (o[1] | o[2] << 8) != i0) bad++;
				for (int j = 0; j < k; j++) {
					const uint8_t *r = o + 4 + 40 * j; char nm[15]; memcpy(nm, r, 14); nm[14] = 0;
					uint32_t rx = (uint32_t)(r[14] | r[15] << 8 | r[16] << 16 | (uint32_t)r[17] << 24);
					if (atoi(getenv("SIM_PCREAD")) > 1 || got + j < 3 || got + j == zn[z] - 1) printf("  z%d ch%d %s%c%c %u mode=%d skip=%d\n", z, got + j, nm, r[35] ? r[35] : ' ', r[36] ? r[36] : ' ', rx, r[27], r[26] >> 6 & 1);
				}
				got += k; if (!k || got >= zn[z]) break;
				i0 = got;
			}
			printf("zone %d channels read=%d of %d%s\n", z, got, zn[z], bad ? " BAD PAGES" : "");
		}
	}
	if (getenv("SIM_DUMP")) {	// tests: the saved bytes named, "x151,x230,v5", one per line
		char pk[512]; strncpy(pk, getenv("SIM_DUMP"), sizeof pk - 1); pk[sizeof pk - 1] = 0;
		for (char *t = strtok(pk, ","); t; t = strtok(0, ",")) {
			int i = atoi(t + 1);
			if (t[0] == 'v' && i >= 0 && i < 24) printf("v%d=%d\n", i, saved.v[i]);
			if (t[0] == 'x' && i >= 0 && i < 255) printf("x%d=%d\n", i, saved.x[i]);
		}
	}
#endif
	return 0;
}

// APRS+ (EA7JRS): the FSK of the ssdvair: token. 96 kHz NRZ, three one-bit moving averages (close to the Gaussian
// BT 0.5 shaping), every 12th sample (8 kHz) into the receiver; the UI runs every 10 ms of audio
#include "../src/ssdv.h"
void sim_ssdv_air(const char *fn)
{
	FILE *f = fopen(fn, "rb"); if (!f) return;
	static uint8_t pk[112 * 256]; int np = (int)(fread(pk, 256, 112, f)); fclose(f);
	static uint8_t bits[112 * 300 * 8]; int nb = 0;
	for (int i = 0; i < 200; i++) bits[nb++] = (uint8_t)(i & 1);
	for (int k = 0; k < np; k++) {
		uint8_t fr[5 + 2 + 255]; memset(fr, 0xAA, 5); fr[5] = 0x2D; fr[6] = 0xD4; memcpy(fr + 7, pk + 256 * k + 1, 255);
		for (int i = 0; i < (int)sizeof fr; i++) for (int b = 7; b >= 0; b--) bits[nb++] = (fr[i] >> b) & 1;
		for (int i = 0; i < 40; i++) bits[nb++] = (uint8_t)(i & 1);
	}
	int up = 20, n96 = nb * up;
	static float a[112 * 300 * 8 * 20], c[112 * 300 * 8 * 20];
	for (int i = 0; i < n96; i++) a[i] = bits[i / up] ? 4000.0f : -4000.0f;
	for (int pass = 0; pass < 3; pass++) {
		float acc = 0;
		for (int i = 0; i < n96; i++) { acc += a[i]; if (i >= up) acc -= a[i - up]; c[i] = acc / up; }
		memcpy(a, c, sizeof(float) * (size_t)n96);
	}
	int16_t blk[80]; int nblk = 0;
	for (int i = 0; i < n96; i += 12) {
		blk[nblk++] = (int16_t)a[i];
		if (nblk == 80) { ssdvrx_samples(blk, nblk); nblk = 0; ui_tick(10); }
	}
	if (nblk) ssdvrx_samples(blk, nblk);
	ui_tick(10); ui_redraw();
}
