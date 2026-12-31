// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "gfx.h"

typedef struct {
	uint32_t remaining_ms;
	uint8_t sequence;
	color_t color;
	int16_t y, w, h;	// the one showing (w 0: none, or the home screen's, always one size)
	char text[80];
} ui_toast_t;

void toast_show(ui_toast_t *toast, int home, const char *text, color_t color);
void toast_repaint(ui_toast_t *toast, int home);
int toast_expired(ui_toast_t *toast, uint32_t ms);
void toast_c(const char *text, color_t color);
void ui_overlay_hold(uint32_t ms);
int ui_overlay_visible(void);
uint8_t ui_overlay_sequence(void);
void toast_again(void);
