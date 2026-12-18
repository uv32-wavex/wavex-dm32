// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

void ui_name_multitap(char *text, int max, int key);
void ui_name_multitap_reset(void);
void ui_name_entry_tick(uint32_t ms);
int ui_name_entry_repeat(int digit);
void ui_name_entry_note(int digit);
char ui_name_entry_cycle(int digit, const char *choices);
