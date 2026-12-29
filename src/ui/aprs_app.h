// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "list.h"

void aprs_ui_init(ui_list_t *list);
void aprs_draw(void);
void aprs_open(void);
void aprs_restore(void);
void aprs_show_card(int station);
void aprs_open_msgs(void);
int aprs_back_key(void);
void aprs_key(int key);
void aprs_ui_tick(uint32_t idle_ms);
void aprs_star_tick(uint32_t ms, int held_key);	// * and # in Messages: pressed or held
void aprs_note_banner(const char *heading, const char *text, color_t bg, int chimes);
