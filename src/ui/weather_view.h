// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

void weather_open(void);
void weather_draw(void);
void weather_key(int key);
int weather_back(void);
void weather_tick(uint32_t ms);
void weather_alert_draw(void);
void weather_alert_dismiss(void);
void weather_alert_tick(uint32_t ms);
void ui_show_weather_alert(void);
