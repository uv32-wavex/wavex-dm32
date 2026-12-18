// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

const char *morse_alnum(char symbol);
const char *cwb_code(char symbol);
int morse_wpm(void);
void morse_draw(int full);
void morse_key(int key);
int morse_back(void);
void morse_elapsed(uint32_t ms);
void morse_tick(uint32_t ms);
int cwb_wait(uint32_t ms);
int cwb_key(const char *text);
void cwb_expand(char *out, int max, const char *text);
