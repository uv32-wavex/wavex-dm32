// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

void contacts_open(void);
void contacts_draw(void);
void contacts_key(int key);
int contacts_back(void);
void contacts_tick(uint32_t ms);

void gw_open(void);
void gw_draw_full(void);
void gw_leave(void);
void gw_key(int key);
int gw_back(void);
void gw_tick(uint32_t ms);
