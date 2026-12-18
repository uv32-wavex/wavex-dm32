// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "list.h"
#include "route.h"

void ui_app_draw(ui_app_t app, ui_list_t *list);
void ui_app_key(ui_app_t app, ui_list_t *list, int key);
