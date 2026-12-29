// SPDX-License-Identifier: GPL-3.0-or-later
#include "pin.h"
#include "chrome.h"
#include "fonts.h"
#include "icons.h"
#include "mini.h"
#include "preferences.h"
#include "settings.h"

static struct {
	int phase, count;
	char attempt[5], first[5];
} pin;

int pin_enabled(void) { return ui_setting(SET_PIN)->v && saved.x[200] == 0xA5; }
void pin_begin(int setup) { pin.phase = setup; pin.count = 0; }
int pin_requires_unlock(void) { return !pin.phase; }

// ---- the power-on PIN: four digits, asked at power-on (Settings > Power-on PIN; set when it is switched on).
// Forgotten: the PC page's "Reset settings" clears it ----
void pin_part(void)		// what changes as digits are typed: each part painted whole, nothing cleared first
{
	const char *q = pin.phase == 1 ? ui_tr(TXT_PIN_CHOOSE) : pin.phase == 2 ? ui_tr(TXT_PIN_REPEAT) : ui_tr(TXT_PIN_ENTER);
	gfx_text_box(&f_med, 0, 122, SAFE_W, 28, (SAFE_W - gfx_text_w(&f_med, q)) / 2, 2, q, C_TEXT, C_BG);
	for (int i = 0; i < 4; i++) gfx_round(56 + i * 30, 170, 18, 18, 9, i < pin.count ? C_TEXT : C_SEP, C_BG);	// (a dot over itself)
	const char *h = pin.phase ? ui_tr(TXT_PIN_CANCEL_HINT) : ui_tr(TXT_PIN_DELETE_HINT);
	gfx_text_box(&f_tiny, 0, 268, SAFE_W, 18, (SAFE_W - gfx_text_w(&f_tiny, h)) / 2, 2, h, C_DIM, C_BG);
	gfx_fill(0, 286, SAFE_W, SAFE_H - 286, C_BG);	// (a toast's place)
}
void pin_draw(void)
{
	gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG);
	status_bar();
	gfx_round(80, 50, 60, 60, 16, C_BLUE, C_BG);
	gfx_icon(95, 65, icons[IC_TOOLS], ICON_SIZE, C_WHITE, C_BLUE);
	pin_part();
}
ui_pin_result_t pin_key(int k)
{
	if (k == K_BACK) {
		if (pin.count) pin.count--;
		else if (pin.phase) { ui_setting(SET_PIN)->v = 0; *slot(SET_PIN) = 0; settings_dirty(); return PIN_CANCEL; }
		pin_part(); return PIN_STAY;
	}
	if (k < K_0 || k > K_9 || pin.count >= 4) return PIN_STAY;
	pin.attempt[pin.count++] = (char)('0' + k - K_0);
	if (pin.count < 4) { pin_part(); return PIN_STAY; }	// (the fourth isn't drawn: the dots empty again at once, it only blinked)
	pin.attempt[4] = 0; pin.count = 0;
	if (pin.phase == 1) { memcpy(pin.first, pin.attempt, 5); pin.phase = 2; pin_part(); return PIN_STAY; }
	if (pin.phase == 2) {
		if (memcmp(pin.first, pin.attempt, 4)) { pin.phase = 1; pin_part(); ui_toast(ui_tr(TXT_PIN_MISMATCH)); return PIN_STAY; }
		saved.x[200] = 0xA5; memcpy(&saved.x[201], pin.attempt, 4); *slot(SET_PIN) = 1; settings_dirty();
		pin.phase = 0; return PIN_SAVED;
	}
	if (!memcmp(&saved.x[201], pin.attempt, 4)) { return PIN_UNLOCKED; }
	pin_part(); ui_toast(ui_tr(TXT_PIN_WRONG));
	return PIN_STAY;
}
