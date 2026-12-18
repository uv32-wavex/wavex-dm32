// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

void settings_draw(void);
void settings_key(int key);
void settings_reset_view(void);
void quick_open(void);
void about_draw(void);
#ifdef WAVEX_VOX
void settings_vox_tick(uint32_t ms);
#endif
