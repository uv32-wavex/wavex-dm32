// SPDX-License-Identifier: GPL-3.0-or-later
// Blackout: a RAM-only overlay. Saved brightness, theme, LED and beep settings are not changed.
#pragma once

int blackout_on(void);
void blackout_set(int on);
void blackout_toggle(void);
void blackout_ui(void);			// on: home screen and keys locked; off: keys unlocked
