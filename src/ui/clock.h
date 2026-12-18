// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

void clock_draw(void);
void clock_key(int key);
int clock_confirm_key(int key);
void clock_second_refresh(void);

void clock_init(void);
int clock_has_time(void);
int clock_dst_active(void);
void local_time(void);
void ui_time_sync(void);
int clock_update_time(uint32_t ms);
void time_text(char *text);
char *put_hm(char *p, int hour, int minute);
