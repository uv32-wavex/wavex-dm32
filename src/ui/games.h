// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

void games_open(void);
void games_draw(void);
void games_tick(uint32_t ms);
void games_key(int key);
int games_back(void);
int games_playing(void);
