// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "list.h"

void tools_list(void);
void tools_draw(void);
void tools_key(int key);
void dvapps_draw(void);
void dvapps_key(int key);
void dvapps_back(int app);
void tetra_open(void);
void tetra_draw(void);
void tetra_key(int key);
void tetra_tick(uint32_t ms);
int tetra_back(void);
void tetra_leave(void);
void images_draw(void);
void images_key(int key);
void images_back(int app);

void ref_draw(void);
void ref_key(int key);
void cb_open(void);
void cb_draw(void);
void cb_key(int key);
void clone_draw(void);
void clone_key(int key);
void dtmf_draw(int full);
void dtmf_key(int key);
int dtmf_back(void);
void net_draw(int full);
void net_key(int key);
void net_view_refresh(void);
void light_draw(void);

void smeter_draw(int full);
void smeter_key(int key);
void smeter_tick(uint32_t ms);
void graph_draw(int full);
void graph_key(int key);
void graph_tick(uint32_t ms);
void tone_draw(int full);
void tone_open(void);
void tone_key(int key);
void tone_tick(uint32_t ms);
void tone_leave(int keep);

void wiresx_open(void);
void wiresx_draw(int full);
void wiresx_key(int key);
int wiresx_back(void);
void wiresx_tick(int ms);

void waypt_open(void);
void waypt_draw(int full);
void waypt_key(int key);
void waypt_tick(uint32_t ms);
int waypt_back(void);
void trackapp_draw(void);
void trackapp_key(int key);
void trackapp_elapsed(uint32_t ms);
void trackapp_refresh(uint32_t ms);
void pass_alarm_tick(uint32_t ms);
void sleep11_tick(uint32_t ms);
