// SPDX-License-Identifier: GPL-3.0-or-later
#include "list.h"
#include "chrome.h"
#include "draw.h"
#include "fonts.h"
#include "mini.h"
#include "ui.h"

void list_tall(ui_list_t *list)	// 1.6: the list just set shows messages: three tall rows (Inbox, Pager)
{
	list->tall = 1;
	if (list->selected >= list->top + list_visible(list)) list->top = list->selected - list_visible(list) + 1;
}
// 1.7: a row's name fits beside its value in the big size. The rows of a list are all in one size: the big one while
// every row seen so far fits, then the small one for all of them until the list is opened again (it was chosen row by
// row: in a zone's list "70CM CALL" stood smaller than "APRS" under it)
static int list_fits_med(ui_list_t *list, const char *a, const char *b, int timer)
{
	int more = b[0] == '>' && !b[1], wb = (more ? 6 : gfx_text_w(&f_small, b)) + timer, tx = list->icon ? 14 + list->icon_width + 6 : 16;
	return gfx_text_w(&f_med, a) + wb + 14 <= 204 - tx;
}
// #284: a value that ends in LIST_TIMER has a stopwatch after it, in orange
static int cut_timer(char *b) { int n = (int)strlen(b); if (!n || b[n - 1] != LIST_TIMER[0]) return 0; b[n - 1] = 0; return TIMER_W + 6; }
void list_row(ui_list_t *list, int i)
{
	int r = i - list->top;
	if (r < 0 || r >= list_visible(list) || i >= list->count) return;
	int y = LIST_Y + r * list_row_height(list), sel = i == list->selected, last = i + 1 >= list->count || r + 1 >= list_visible(list);
	color_t bg = sel ? C_SELBG : C_CARD;
	char a[224], b[64];	// 1.3: room to spare (24 each was enough only by a few characters for some rows); 1.6: a page (200)
	a[0] = b[0] = 0;
	list->row(i, a, b);
	if (list->tall) {		// 1.6: who and when on the first line, the text below it on two lines ("left" is "who\ntext")
		char *nl = a, l1[80], l2[80];
		while (*nl && *nl != '\n') nl++;
		const char *tx = *nl ? nl + 1 : "";
		*nl = 0;
		wrap2(&f_small, tx, 188, l1, l2);
		int wt = gfx_text_w(&f_tiny, b), dim = i < 32 && (list->dimmed >> i & 1);
		a[60] = 0; fit_dots(&f_small, a, 188 - wt - 8);
		color_t hc = SEL_TX(dim ? C_DIM : C_CYAN, sel), tc = SEL_TX(dim ? C_DIM : C_TEXT, sel), rc = sel ? C_SELTX : C_DIM;
		gfx_item_t it[4] = { { &f_small, 16, 6, hc, a }, { &f_tiny, 204 - wt, 9, rc, b }, { &f_small, 16, 29, tc, l1 }, { &f_small, 16, 50, tc, l2 } };
		color_t row[208];
		for (int line = 0; line < list_row_height(list); line++) {
			menu_line(row, line, list_row_height(list), !r, last, sel);
			gfx_text_row(row, 6, line, 208, it, 4);
			if (line == list_row_height(list) - 1 && !sel && !last && i + 1 != list->selected)
				for (int px = 16; px < 206; px++) row[px - 6] = C_SEP;
			gfx_row(6, y + line, row, 208);
		}
		return;
	}
	color_t nc = SEL_TX(i < 32 && (list->dimmed >> i & 1) ? C_DIM : C_TEXT, sel);
	int timer = cut_timer(b), more = b[0] == '>' && !b[1], wb = (more ? 6 : gfx_text_w(&f_small, b)) + timer, tx = 16;	// 1.5: ">" is the chevron
	int icon_top = (list_row_height(list) - list->icon_width) / 2;
	if (list->icon) tx = 14 + list->icon_width + 6;
	if (!list->small && !list_fits_med(list, a, b, timer)) { list->small = 1; list_rows(list); return; }	// 1.7: the page in one size (list_rows)
	int med = !list->small;
	if (!med && gfx_text_w(&f_small, a) + wb + 10 > 204 - tx) fit_dots(&f_small, a, 204 - tx - wb - 10);	// 1.7: a name too long for its row ends in ".." (it ran into the value)
	color_t right = sel ? C_SELTX : C_DIM;
	gfx_item_t items[2] = { { med ? &f_med : &f_small, tx, med ? 10 : 12, nc, a }, { &f_small, 204 - wb, 12, right, b } };
	color_t row[208];
	for (int line = 0; line < list_row_height(list); line++) {
		menu_line(row, line, list_row_height(list), !r, last, sel);
		gfx_text_row(row, 6, line, 208, items, more ? 1 : 2);
		int arrow = line - (list_row_height(list) - 11) / 2;
		int sign = line - (list_row_height(list) - TIMER_H) / 2;
		if (timer && sign >= 0 && sign < TIMER_H) timer_row(row + 198 - TIMER_W, sign, C_ORANGE, bg);
		if (more && arrow >= 0 && arrow < 11) chevron_row(row + 192, arrow, right, bg);
		if (line == list_row_height(list) - 1 && !sel && !last && i + 1 != list->selected)
			for (int px = 16; px < 206; px++) row[px - 6] = C_SEP;
		if (list->icon && line >= icon_top && line < icon_top + list->icon_width) {
			gfx_row(6, y + line, row, 8);
			gfx_row(14 + list->icon_width, y + line, row + 8 + list->icon_width, 200 - list->icon_width);
		} else gfx_row(6, y + line, row, 208);
	}
	if (list->icon) list->icon(i, 14, y + icon_top, bg);
}
void list_rows(ui_list_t *list)
{
	if (!list->small && !list->tall)	// 1.7: one size for the page (list_fits_med)
		for (int i = list->top; i < list->top + list_visible(list) && i < list->count; i++) {
			char a[224], b[64]; a[0] = b[0] = 0;
			list->row(i, a, b);
			int timer = cut_timer(b);
			if (!list_fits_med(list, a, b, timer)) { list->small = 1; break; }
		}
	for (int i = list->top; i < list->top + list_visible(list) && i < list->count; i++) list_row(list, i);
	if (list->count > list_visible(list)) scroll_bar(LIST_Y, list_visible(list) * list_row_height(list), list->top, list_visible(list), list->count);	// 1.7: how long the list is
}
// 1.7: a hint too wide for one line goes on two, broken where the keys are spaced out ("   ") nearest the middle, else
// at a space; the abbreviations it was squeezed into ("OK 0tick #new *del 7name") are written out
void list_hint(ui_list_t *list, const char *hint)
{
	int y = LIST_Y + list_visible(list) * list_row_height(list) + 8;
	list->hint_y = y;			// (PR #162: when a toast goes, the lines round the keys are cleared, not the keys)
	char l1[80], *l2 = 0;
	strncpy(l1, hint, 79); l1[79] = 0;
	if (gfx_text_w(&f_tiny, l1) > SAFE_W - 8) {
		int n = (int)strlen(l1), best = -1, bd = 999;
		for (int pass = 0; pass < 2 && best < 0; pass++)
			for (int i = 1; i < n - 1; i++)
				if (l1[i] == ' ' && (pass || (l1[i - 1] == ' ' && l1[i + 1] == ' '))) { int d = i > n / 2 ? i - n / 2 : n / 2 - i; if (d < bd) { bd = d; best = i; } }
		if (best > 0) { l1[best] = 0; l2 = l1 + best + 1; while (*l2 == ' ') l2++; for (int k = best - 1; k > 0 && l1[k] == ' '; k--) l1[k] = 0; }
	}
	gfx_text_box(&f_tiny, 0, y, SAFE_W, f_tiny.h, SAFE_W / 2 - gfx_text_w(&f_tiny, l1) / 2, 0, l1, C_DIM, C_BG);
	if (l2 || list->hint_two_lines) gfx_text_box(&f_tiny, 0, y + 15, SAFE_W, f_tiny.h, SAFE_W / 2 - gfx_text_w(&f_tiny, l2 ? l2 : "") / 2, 0, l2 ? l2 : "", C_DIM, C_BG);
	list->hint_two_lines = l2 != 0;
}
void list_draw(ui_list_t *list, const char *title, const char *hint)
{
	app_title(title);
	list->hint_two_lines = 0;
	list_rows(list);
	if (*hint) list_hint(list, hint);
}
int list_key(ui_list_t *list, int k)
{
	int old = list->selected;
	if (!list->count) return 0;
	if (k == K_DOWN) list->selected = (list->selected + 1) % list->count;
	else if (k == K_UP) list->selected = (list->selected + list->count - 1) % list->count;
	else return 0;
	if (old == list->selected) return 0;
	if (list->selected < list->top || list->selected >= list->top + list_visible(list)) {
		list->top = list->selected < list->top ? list->selected : list->selected - list_visible(list) + 1;
		list_rows(list);
	} else {
		if (old > list->top && old - 1 != list->selected) menu_separator(LIST_Y + (old - list->top) * list_row_height(list) - 1, 16, 1);
		if (list->selected > list->top && list->selected - 1 != old) menu_separator(LIST_Y + (list->selected - list->top) * list_row_height(list) - 1, 16, 0);
		list_row(list, old); list_row(list, list->selected);
	}
	return 1;
}
void list_set(ui_list_t *list, int n, int sel, ui_list_row_fn f)
{
	list->count = n; list->row = f; list->small = 0; list->icon = 0; list->dimmed = 0; list->tall = 0;
	list->selected = sel < n ? sel : 0;
	list->top = list->selected >= list_visible(list) ? list->selected - list_visible(list) + 1 : 0;
}
