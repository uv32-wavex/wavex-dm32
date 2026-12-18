// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

typedef enum { PIN_STAY, PIN_CANCEL, PIN_SAVED, PIN_UNLOCKED } ui_pin_result_t;

int pin_enabled(void);
void pin_begin(int setup);
int pin_requires_unlock(void);
void pin_draw(void);
void pin_part(void);
ui_pin_result_t pin_key(int key);
