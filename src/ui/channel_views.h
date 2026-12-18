// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

void channels_open(int zone);
void channels_draw(void);
void channels_key(int key);
int channels_back(void);
void zones_open(void);
void zones_draw(void);
void zones_key(int key);
int zones_edit_key(int key);
void find_open(void);
void find_draw(void);
void find_key(int key);
int find_back(void);
void ched_draw(void);
void ched_key(int key);
void channel_delete_elapsed(uint32_t ms);
void channel_name_elapsed(uint32_t ms);
