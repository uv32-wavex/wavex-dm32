// SPDX-License-Identifier: GPL-3.0-or-later
#include "route.h"
#include "stdint.h"

#pragma once

int pc_progress_active(ui_screen_t screen);
void pc_progress_note(ui_screen_t *screen, const char *what, uint32_t done, uint32_t total, int fin);
void pc_progress_redraw(void);
void pc_progress_key(ui_screen_t *screen);
void pc_progress_tick(ui_screen_t *screen);
