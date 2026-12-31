// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "gfx.h"

void fit_dots(const font_t *f, char *s, int w);
void wrap2(const font_t *f, const char *s, int w, char *l1, char *l2);
int text_fit(const font_t *f, int x, int y, const char *s, color_t fg, color_t bg, int right);
void fit_item(gfx_item_t *it, char *buf, const font_t *f, int x, int y, const char *s, color_t fg, int right);
void line_c(const font_t *f, int py, int ph, int ty, const char *text, color_t fg);
color_t ink_on(color_t color);
color_t mode_color(int mode);
extern const color_t s_col[15];
void tiny_num(int x, int y, const char *s, color_t c);
void line(int x0, int y0, int x1, int y1, int width, color_t color);
void circle(int cx, int cy, int diameter, color_t color, color_t bg);
void nav_tri(int x0, int y0, int x1, int y1, int x2, int y2, color_t color);
void empty_card_at(int y, int icon, color_t color, const char *l1, const char *l2, const char *l3);
void empty_card(int icon, color_t color, const char *l1, const char *l2);
int text_wrap(const char *text, char lines[3][52]);
void scroll_bar(int y, int h, int top, int shown, int n);
void chevron_row(color_t *row, int line, color_t fg, color_t bg);
#define TIMER_W 13
#define TIMER_H 14
void timer_row(color_t *row, int line, color_t fg, color_t bg);	// a stopwatch: skipped by the scan until power-off (#284)
void menu_line(color_t *row, int line, int height, int first, int last, int selected);
void menu_separator(int y, int start, int visible);
void settings_icon_line(color_t *row, int line, int icon, color_t col, color_t bg);
