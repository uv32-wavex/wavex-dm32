// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ysf.h"

void scope_app_open(void);
void scope_app_draw(void);
void scope_app_key(int key);
void scope_app_refresh(void);

void hunt_open(void);
void hunt_draw(void);
void hunt_key(int key);
void hunt_refresh(void);
void hunt_leave(void);
int hunt_is_sweeping(void);
void hunt_guard_attenuator(void);
void hunt_detection_tick(uint32_t ms);

ysf_wx_list_t *ui_wiresx_rooms(void);
