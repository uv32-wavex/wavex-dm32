// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

void call_open(void);
void call_key(int key);
void call_away(void);		// the app closed for the home screen (Blackout)
void call_tick(uint32_t ms);
void call_dial_recent(uint32_t id);
void call_log_missed(uint32_t id);
void ui_prepare_call_interrupt(void);
