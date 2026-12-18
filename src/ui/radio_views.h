// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

void keytest_draw(void);
void keytest_raw(int key);
void keytest_key(int key);

void scan_draw_part(int full);
void scan_key(int key);
void dual_init(void);
void dual_set(int on);
void dual_draw(void);
void dual_key(int key);
void dual_star_arm(void);
void dual_star_tick(uint32_t ms, int held_key);

void repeaters_open(void);
void repeaters_draw(void);
void repeaters_key(int key);
void recent_open(void);
void recent_draw(void);
void recent_key(int key);
