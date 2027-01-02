// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "list.h"

void gps_draw(void);
void gps_draw_part(int full);
void gps_key(int key);
void nav_goto(int kind, const char *name, int32_t lat, int32_t lon);
void nav_show(void);		// the compass page, with the destination it has
int have_pos(void);
double jd_now(void);
double obs_lat(void);
double obs_lon(void);

void sats_launch(ui_list_t *list);
void sats_draw(ui_list_t *list);
void sats_refresh(ui_list_t *list);
int sats_back(ui_list_t *list);
void sats_key(ui_list_t *list, int key);
void sat_work(void);
void sats_check_tuning(void);
