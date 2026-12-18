// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "list.h"

void vor_open(void);
void vor_draw(ui_list_t *list);
void vor_tick(ui_list_t *list, uint32_t ms);
int vor_back(ui_list_t *list);
void vor_key(ui_list_t *list, int key);
void vor_leave(void);

void fcount_open(void);
void fcount_draw(void);
void fcount_tick(uint32_t ms);
void fcount_key(int key);
void fcount_leave(void);
