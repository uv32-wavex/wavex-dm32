// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX for the Baofeng DM-32: the board, the screen, the keys, GPS and battery, and the WaveX screens.
#include <stdint.h>
#include "mini.h"
#include "knob.h"
#include "msgkeep.h"		// 1.8: messages kept over power-off
#include "hw.h"
#include "board.h"
#include "gfx.h"
#include "gps.h"
#include "voice.h"
#include "rf.h"
#include "radio.h"
#include "led.h"
#include "port.h"
#include "version.h"
#include "cal.h"
#include "c7000.h"
#include "settings.h"
#include "codec.h"
#include "ui.h"
#include "track.h"
#include "boot.h"

extern uint32_t __data_start, __data_end, __data_load, __bss_start, __bss_end, __noinit_end;

int main(void);

void reset_c(void)
{
	uint32_t *s = &__data_load, *d = &__data_start;
	while (d < &__data_end) *d++ = *s++;
	for (d = &__bss_start; d < &__bss_end; ) *d++ = 0;
	// 1.3: the spare RAM between the data (and the crash log after it) and the stack is painted, so Radio check can say how much of it the stack
	// has never touched (board_stack_free)
	{ volatile uint32_t here = 0; uint32_t stop = (uint32_t)&here - 128; for (d = &__noinit_end; (uint32_t)d < stop; ) *d++ = 0xA5A5A5A5u; (void)here; }
	main();
	for (;;) {}
}
uint32_t board_stack_free(void)		// bytes of RAM the stack has not reached since power-on
{
	extern uint32_t __stack_top;
	const uint32_t *q = &__noinit_end; uint32_t n = 0;	// (the crash log sits between the data and this)
	while (q < &__stack_top && *q == 0xA5A5A5A5u) { q++; n += 4; }
	return n;
}

// EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): the stack's high-water mark, every 5 s. The painted RAM it has never
// reached (board_stack_free) is under STACK_WARN: the least ever is kept in the crash log (over a restart, so one that
// overflows into a crash is still told) and said once, for Tools > Radio check. RAM is short: a warning before a fault
static void stack_watch(void)
{
	static uint8_t told;
	if (crash_log.magic != CRASH_MAGIC) { crash_log.magic = CRASH_MAGIC; crash_log.count = 0; crash_log.quick = 0; crash_log.wd_quick = 0; crash_log.stack_low = 0xFFFF; }
	if (crash_log.stack_low > 8192u && crash_log.stack_low != 0xFFFF) crash_log.stack_low = 0xFFFF;	// (a log from before this field)
	uint32_t f = board_stack_free();
	if (f >= STACK_WARN || f >= crash_log.stack_low) return;
	crash_log.stack_low = (uint16_t)f;
	if (!told) { told = 1; ui_toast("Stack nearly full: Tools > Radio check"); }
}
static void read_battery(void)
{
	int mv = battery_mv();
	if (mv > 1000) mv += ui_batt_trim_mv();	// Settings > Lock & power > Battery trim
	rv.battery_raw = (int16_t)battery_raw; rv.battery_ok = (uint8_t)battery_flag;
	if (mv < 4000 || mv > 10000) return;		// not a plausible 2-cell pack: keep the last value
	rv.battery_mv = (uint16_t)mv;
	int pct = (mv - 6600) * 100 / (8300 - 6600);	// 6.6 V empty .. 8.3 V full
	rv.battery = (uint8_t)(pct < 0 ? 0 : pct > 100 ? 100 : pct);
}

typedef struct {
	int lit, encoder_b;
	int ptt_down, ptt_scans;
	int held_key, key_scans;
	uint32_t held_ms, idle_ms;
} front_panel_t;

static int panel_wake(front_panel_t *panel)
{
	if (panel->lit) return 0;
	panel->lit = 1;
	if (ui_pc_active()) backlight(1);
	else { disp_wake(); ui_redraw(); backlight(1); }	// 1.8 (#215): a key on a dark screen also brings the picture back
	return 1;
}

// The channel knob, read on every pass (not by interrupt), its steps told from the two contacts by knob.h (#214, queztor;
// PR #245, wvunderground). 1.8 test6 (PR #245): also read from inside the slow work (lcd.c's pixel loops, flash.c's erase
// wait), so the clicks that come while a step is handled (a retune and a redraw, or the settings save) wait instead of
// being lost; they are handed over together (ui_knob_n: on the VFO, one retune and one redraw). The GPS is read there
// too (#282): its bytes were lost the same way
static knob_t kn = { -1, -1, 0, 0 };
static volatile int knob_pend;
void knob_sample(void)
{
	int d = knob_feed(&kn, pin_get(PIN_ENC_A) ? 1 : 0, pin_get(PIN_ENC_B) ? 1 : 0);
	if (d) knob_pend += d;
	gps_sample();
}
static void panel_poll_knob(front_panel_t *panel)
{
	knob_sample();
	int n = knob_pend;
	if (!n) return;
	knob_pend = 0;
	panel->idle_ms = 0;
	if (!panel_wake(panel)) ui_knob_n(n);
}

static int panel_scan(front_panel_t *panel)
{
	int key = keys_scan();
	ui_key_raw(key);
	// PTT has its own pin, shared with the cable's RX line. Two scans confirm a change.
	int down = !pin_get(PIN_PTT) && !port_ptt_masked();
	if (down == panel->ptt_down) panel->ptt_scans = 0;
	else if (++panel->ptt_scans >= 2) {
		panel->ptt_down = down;
		panel->ptt_scans = 0;
		if (down) panel_wake(panel);
		ui_ptt(down);
	}
	return key == K_PTT ? K_NONE : key;
}

static void panel_update_backlight(front_panel_t *panel, int key, uint32_t ms)
{
	uint32_t limit = ui_backlight_ms();
	if (!panel->lit && rv.rx && ui_wake_on_signal()) { panel_wake(panel); panel->idle_ms = 0; }
	if (ui_pc_active()) { panel->idle_ms = 0; panel_wake(panel); }
	if (ui_page_wake()) { panel_wake(panel); panel->idle_ms = 0; }
	if (key != K_NONE || panel->ptt_down) panel->idle_ms = 0;
	else {
		panel->idle_ms += ms;
		if (panel->lit && limit && panel->idle_ms > limit) { panel->lit = 0; backlight(0); }
	}
}

static void panel_update_leds(const front_panel_t *panel, uint32_t ms)
{
	static int g_on, r_on;
	int f = ui_led_flags(), g, r;
	led_in_t in = { (uint8_t)ui_led_mode(), rv.tx, rv.rx, rv.blocked, (uint8_t)(f & 1), (uint8_t)((f >> 1) & 1), (uint8_t)radio_scanning(),
		(uint8_t)(rv.battery_mv && rv.battery < 15), (uint8_t)panel->lit };
	led_step(&in, ms, &g, &r);
	if (r != r_on) { r_on = r; pin_out(PIN_LED_RED, r); }
	if (g != g_on) { g_on = g; pin_out(PIN_LED_GREEN, g); }
}

static void panel_dispatch_key(front_panel_t *panel, int key, uint32_t ms)
{
	if (key != panel->held_key) {
		panel->held_key = key;
		panel->key_scans = 0;
	} else if (key != K_NONE && ++panel->key_scans == 2) {
		if (!panel_wake(panel)) ui_key(key);
		panel->held_ms = 0;
	} else if (key == K_UP || key == K_DOWN || key == K_P1 || key == K_P2) {
		panel->held_ms += ms;
		if (panel->held_ms > 500 && panel->key_scans % 8 == 0 && panel->lit) ui_key(key);
	}
}

int main(void)
{
	board_init();
	dbg_puts("\nWaveX DM-32 " WAVEX_VERSION "\n");
#ifdef WAVEX_RTC_PROBE
	board_rtc_probe();
#endif
	disp_init();
	int own_pic = boot_screen();	// your own picture, if the PC page put one in
	if (!own_pic) boot_logo();	// else the WaveX one
	settings_load();	// the saved settings (data flash): before ui_init, which applies them
	ui_init();
	// 1.7 (Eric, PR #157): the time kept by the radio's battery-backed clock (RTC), so the clock is right before the GPS
	// gives one (or with the GPS off); the GPS takes over when it has the time
	uint8_t rtc[7];
	if (board_rtc_read(rtc) && ui_seed_rtc_local(rtc)) dbg_puts("RTC restore: local time loaded\n");
	else dbg_puts("RTC restore: no valid time\n");
	cal_load();		// the factory calibration: TX center, PA drive, deviation
	c7_init(cal_tx_center());
	codec_start();		// the voice codec from the slot to RAM (if the installer put one there)
	rf_init();		// the receiver: which RF section, then idle
	boot_jingle(ui_boot_sound(), !own_pic);	// the WaveX notes (Settings > Start-up sound), the waves over our picture
	radio_init();		// the codeplug's channels, the receiver on the first channel
	port_init();		// the cable: PC link, hotspot or KISS
	read_battery();
	gps_power(ui_gps_on());
	voice_tick = gps_sample; voice_init();	// #282: the GPS read every 2 ms, whatever the main loop is at
	ui_redraw();
	backlight(1);
	// 1.1: a restart after a crash says so; the watchdog (Settings > Watchdog) unless SK2 is held at power-on
	if (crash_log.magic == CRASH_MAGIC && crash_log.fresh) { crash_log.fresh = 0; ui_toast("Restarted after a crash: Tools > Radio check"); }
	{ const char *n = radio_boot_note(); if (n) ui_toast(n); }
#ifdef WAVEX_NORPT
	{ int n = radio_boot_clean();	// a personal build kept clean: its one-time clean-up ran (radio.c)
	  if (n >= 0) {
		static char t[64] = "Repeaters and offsets removed\n";
		char *q = t + 30, d[6]; int k = 0;
		do { d[k++] = (char)('0' + n % 10); n /= 10; } while (n && k < 5);
		while (k) *q++ = d[--k];
		for (const char *w = " channels taken out"; *w;) *q++ = *w++;
		*q = 0;
		ui_clean_start(); ui_redraw(); ui_toast(t);
	  } }
#endif
	if (ui_watchdog_on() && keys_scan() != K_SK2) wd_start();
	uint32_t up_ms = 0;

	front_panel_t panel = { .lit = 1, .encoder_b = -1, .held_key = K_NONE };
	int off_scans = 0;
	uint32_t last = millis(), batt_ms = 0, apo_ms = 0;
	for (;;) {
		gps_poll();
		port_poll();
		panel_poll_knob(&panel);
		uint32_t now = millis(), dt = now - last;
		{ static uint32_t pk; if (now - pk >= 3) { pk = now; rf_sub_peek(); } }	// 1.2.1: tone / code flags, every 3 ms
		if (dt < 10) continue;
		last = now;
		wd_feed();
		if (up_ms < 10000 && (up_ms += dt) >= 10000) wd_up_10s();
		gps_tick(dt);
		panel_poll_knob(&panel);		// 1.8 (#214): also between the slower jobs
		radio_tick(dt);
		panel_poll_knob(&panel);
		ui_tick(dt);
		batt_ms += dt;
		if (batt_ms >= 5000) { batt_ms = 0; read_battery(); stack_watch(); }
		off_scans = pin_get(PIN_PWR_SENSE) ? off_scans + 1 : 0;
		if (off_scans > 30) { if (rf_transmitting()) radio_ptt(0); track_flush(); msgkeep_flush(); settings_flush(); power_off(); }	// knob off 0.3 s
		settings_tick(dt);
		msgkeep_tick(dt);
		int key = panel_scan(&panel);
		panel_update_backlight(&panel, key, dt);
		panel_update_leds(&panel, dt);
		if (key != K_NONE || panel.ptt_down || rv.rx) apo_ms = 0;
		else if (ui_apo_ms() && (apo_ms += dt) > ui_apo_ms()) { track_flush(); msgkeep_flush(); settings_flush(); power_off(); }
		if (ui_sleep_due() && !rf_transmitting()) { track_flush(); msgkeep_flush(); settings_flush(); power_off(); }	// 1.1: the sleep timer
		track_tick(dt);
		panel_dispatch_key(&panel, key, dt);
	}
}
