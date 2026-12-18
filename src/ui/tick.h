// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

void ui_tick_start(uint32_t ms);
void ui_tick_input_and_inbox(uint32_t ms);
void ui_tick_activity(uint32_t ms);
void ui_tick_radio_feedback(uint32_t ms);
void ui_tick_fm_rds(uint32_t ms);
void ui_tick_idle(uint32_t ms);
void ui_tick_clock_app(uint32_t ms);
void ui_tick_location(uint32_t ms);
void ui_tick_tx_display(uint32_t ms);
void ui_tick_toast(uint32_t ms);
void ui_tick_status(uint32_t ms);
void ui_tick_live(uint32_t ms);
void ui_tick_second(uint32_t ms);
