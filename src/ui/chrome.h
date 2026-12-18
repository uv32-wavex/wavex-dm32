// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ui.h"

#define CARD_X 4
#define CARD_W 212

typedef struct {
	const radio_view_t *radio;
	int locked;
	uint8_t unread_texts, missed_calls;
} ui_status_bar_t;

void status_bar(void);
void chrome_status_draw(const ui_status_bar_t *bar);
void app_title(const char *title);
void ui_repaint_app(void (*draw)(int full));
int ui_app_repainting(void);
