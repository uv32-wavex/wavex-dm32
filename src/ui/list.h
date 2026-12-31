// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "gfx.h"

#define LIST_Y 52

typedef void (*ui_list_row_fn)(int i, char *left, char *right);
typedef void (*ui_list_icon_fn)(int i, int x, int y, color_t bg);

typedef struct {
	int selected, top, count;
	ui_list_row_fn row;
	ui_list_icon_fn icon;
	int icon_width;
	uint32_t dimmed;
	int small, tall;
	int hint_y, hint_two_lines;
} ui_list_t;

static inline int list_visible(const ui_list_t *list) { return list->tall ? 3 : 5; }
static inline int list_row_height(const ui_list_t *list) { return list->tall ? 73 : 44; }

void list_set(ui_list_t *list, int n, int sel, ui_list_row_fn row);
void list_tall(ui_list_t *list);
void list_draw(ui_list_t *list, const char *title, const char *hint);
void list_rows(ui_list_t *list);
#define LIST_TIMER "\001"	// at the end of a row's value: a stopwatch (#284)
void list_row(ui_list_t *list, int i);
void list_hint(ui_list_t *list, const char *hint);
int list_key(ui_list_t *list, int key);
ui_list_t *ui_screen_list(void);
