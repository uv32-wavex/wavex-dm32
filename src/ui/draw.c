// SPDX-License-Identifier: GPL-3.0-or-later
#include "draw.h"
#include "chrome.h"
#include "list.h"
#include "fonts.h"
#include "icons.h"
#include "mini.h"

// Return a byte limit that never splits a UTF-8 character.
static int utf8_boundary(const char *s, int n)
{
    while (n > 0 && ((uint8_t)s[n] & 0xC0) == 0x80)
        n--;
    return n;
}

int utf8_prefix_len(const char *s, int max_bytes)
{
    int n = 0;
    while (n < max_bytes && s[n]) n++;
    return utf8_boundary(s, n);
}

// A whole UTF-8 character, or a single byte for invalid input.
int ui_utf8_char_bytes(const char *s)
{
    uint8_t c = (uint8_t)*s;
    int n = c >= 0xC2 && c <= 0xDF ? 2 : c >= 0xE0 && c <= 0xEF ? 3 :
            c >= 0xF0 && c <= 0xF4 ? 4 : 1;
    for (int i = 1; i < n; i++)
        if (((uint8_t)s[i] & 0xC0) != 0x80) return 1;
    return n;
}

// Remove one complete UTF-8 character from the end of a string.
static int utf8_pop(char *s, int n)
{
    n = utf8_boundary(s, n - 1);
    s[n] = 0;
    return n;
}

void line_c(const font_t *f, int py, int ph, int ty, const char *t, color_t fg)
{
	gfx_text_box(f, 0, py, SAFE_W, ph, (SAFE_W - gfx_text_w(f, t)) / 2, ty - py, t, fg, C_BG);
}

int text_fit(const font_t *f, int x, int y, const char *s, color_t fg, color_t bg, int right)
{
	char t[64];
	if (f == &f_med && x + gfx_text_w(f, s) > right) { f = &f_small; y += 3; }
	int n = utf8_prefix_len(s, 60);
	memcpy(t, s, (size_t)n); t[n] = 0;
	if (x + gfx_text_w(f, t) > right) {
		while (n > 0 && x + gfx_text_w(f, t) + gfx_text_w(f, "..") > right)
    		n = utf8_pop(t, n);
		while (n > 0 && t[n - 1] == ' ') t[--n] = 0;
		t[n] = '.'; t[n + 1] = '.'; t[n + 2] = 0;
	}
	return gfx_text(f, x, y, t, fg, bg);
}

void scroll_bar(int y, int h, int top, int shown, int n)
{
	int th = n > shown ? h * shown / n : h, ty = n > shown ? (h - th) * top / (n - shown) : 0;
	if (th < 14) th = 14;
	if (ty > h - th) ty = h - th;
	if (n <= shown) { gfx_fill(SAFE_W - 4, y, 3, h, C_BG); return; }
	if (ty > 0) gfx_fill(SAFE_W - 4, y, 3, ty, C_BG);
	gfx_round(SAFE_W - 4, y + ty, 3, th, 1, C_DIM, C_BG);
	if (ty + th < h) gfx_fill(SAFE_W - 4, y + ty + th, 3, h - ty - th, C_BG);
}

// 1.5 (Discord, Eric): a thin chevron for "more", in place of the font's ">": 6 x 11 pixels, each with its alpha (0-15)
void chevron_row(color_t *row, int line, color_t fg, color_t bg)
{
	static const uint32_t a[11] = { 0x150000, 0x5f6000, 0x0bf400, 0x01ce20, 0x002ec1, 0x0007f6, 0x002ec1, 0x01ce20, 0x0bf400, 0x5f6000, 0x150000 };
	for (int k = 0; k < 6; k++) row[k] = gfx_blend(fg, bg, (a[line] >> (20 - 4 * k)) & 15);
}
void menu_line(color_t *row, int line, int height, int first, int last, int selected)
{
	int bottom = height - 1 - line;
	int edge = first && line < 14 ? line : last ? bottom : 14;
	gfx_round_row(row, 208, 14, edge, C_CARD, C_BG);
	if (selected && line >= 2 && bottom >= 2)
		gfx_round_row_over(row + 2, 204, 12, (line < bottom ? line : bottom) - 2, C_SELBG);
}
void menu_separator(int y, int start, int visible)
{
	gfx_fill(start, y, 206 - start, 1, visible ? C_SEP : C_CARD);
}
void settings_icon_line(color_t *row, int line, int icon, color_t col, color_t bg)
{
	gfx_round_row(row, 30, 8, line < 15 ? line : 29 - line, col, bg);
	if (line < 5 || line >= 5 + ICON_SMALL) return;
	const uint8_t *mask = icons_small[icon] + (line - 5) * (ICON_SMALL / 2);
	for (int k = 0; k < ICON_SMALL; k++) {
		uint8_t bits = mask[k / 2];
		row[5 + k] = gfx_blend(C_WHITE, col, (k & 1) ? bits & 15 : bits >> 4);
	}
}
// 1.6: s cut to w pixels with ".." when it is wider (s has room for two more)
void fit_dots(const font_t *f, char *s, int w)
{
    if (gfx_text_w(f, s) <= w) return;

    int n = (int)strlen(s);

    while (n > 0 && gfx_text_w(f, s) + gfx_text_w(f, "..") > w)
        n = utf8_pop(s, n);

    s[n] = '.';
    s[n + 1] = '.';
    s[n + 2] = 0;
}

// 1.6: a text on two lines of at most w pixels, broken between words; ".." ends the second when there is more
void wrap2(const font_t *f, const char *s, int w, char *l1, char *l2)
{
	char *o[2] = { l1, l2 };
	for (int ln = 0; ln < 2; ln++) {
		char *t = o[ln]; int k = 0, sp = 0;
		while (*s == ' ') s++;
		t[0] = 0;
		while (s[k] && k < 76) {
			int end = k + 1;
			while (((uint8_t)s[end] & 0xC0) == 0x80) end++;
			if (end > 76) break;
			memcpy(t + k, s + k, end - k); t[end] = 0;
			if (gfx_text_w(f, t) > w) break;
			if (s[k] == ' ') sp = k;
			k = end;
		}
		if (s[k] && sp) k = sp;			// over the width: back to the last space
		t[k] = 0; s += k;
		if (ln == 1) {
			while (*s == ' ') s++;
			if (*s) { int n = (int)strlen(t); while (n > 0 && gfx_text_w(f, t) + gfx_text_w(f, "..") > w) n = utf8_pop(t, n); t[n] = '.'; t[n + 1] = '.'; t[n + 2] = 0; }	// more than two lines
		}
	}
}

// 1.5 (Discord: white on the teal "CH" note and on the yellow-orange SQ pill was hard to read): the word on a coloured
// pill or note is black on the light colours (orange, green, yellow, teal, cyan, grey) and white on the dark ones (red,
// blue, purple, pink). The APRS+ themes keep white: they change the fixed colours to their own scale (darker ones on the
// light theme, the text colour on the night ones), and white is what reads on those
color_t ink_on(color_t c)
{
	if (gfx_out_mode) return C_WHITE;
	unsigned r = (unsigned)(c >> 11) << 3, g = (unsigned)((c >> 5) & 63) << 2, b = (unsigned)(c & 31) << 3;
	return (77 * r + 150 * g + 29 * b) >> 8 > 140 ? RGB(0, 0, 0) : C_WHITE;
}

void fit_item(gfx_item_t *it, char *buf, const font_t *f, int x, int y, const char *s, color_t fg, int right)
{
	if (f == &f_med && x + gfx_text_w(f, s) > right) { f = &f_small; y += 3; }
	int n = utf8_prefix_len(s, 60);
	memcpy(buf, s, (size_t)n); buf[n] = 0;
	if (x + gfx_text_w(f, buf) > right) {
		while (n > 0 && x + gfx_text_w(f, buf) + gfx_text_w(f, "..") > right)
    		n = utf8_pop(buf, n);
		while (n > 0 && buf[n - 1] == ' ') buf[--n] = 0;
		buf[n] = '.'; buf[n + 1] = '.'; buf[n + 2] = 0;
	}
	*it = (gfx_item_t){ f, (int16_t)x, (int16_t)y, fg, buf };
}

color_t mode_color(int m) { static const color_t c[] = { C_GREEN, C_BLUE, C_PURPLE, C_ORANGE, C_ORANGE, C_TEAL, C_PINK, C_RED, C_CYAN, C_YELLOW }; return c[m >= 0 && m < 10 ? m : 0]; }

const color_t s_col[15] = {
	RGB(0x4F, 0xC3, 0xE0), RGB(0x52, 0xD4, 0xC0), RGB(0x5B, 0xDF, 0xA0), RGB(0x72, 0xE6, 0x88), RGB(0x96, 0xEA, 0x74),
	RGB(0xD4, 0xE6, 0x50), RGB(0xF2, 0xDE, 0x3E), RGB(0xFF, 0xCF, 0x33), RGB(0xFF, 0x9A, 0x2E),
	RGB(0xFF, 0x5A, 0x3C), RGB(0xFF, 0x46, 0x36), RGB(0xFF, 0x3A, 0x33), RGB(0xFF, 0x30, 0x30), RGB(0xFF, 0x2A, 0x2A), RGB(0xFF, 0x24, 0x24),
};
void tiny_num(int x, int y, const char *s, color_t c)	// 3 x 5 pixel digits and '+', for the meter's scale
{
	static const uint16_t g[11] = { 075557, 026222, 071747, 071717, 055711, 074717, 074757, 071122, 075757, 075717, 002720 };
	for (; *s; s++, x += 4) {
		uint16_t b = g[*s == '+' ? 10 : *s - '0'];
		for (int r = 0; r < 5; r++) for (int k = 0; k < 3; k++) if (b >> (14 - 3 * r - k) & 1) gfx_fill(x + k, y + r, 1, 1, c);
	}
}
// EA7JRS (#76): transmitting FM, the meter shows the microphone (the FD6818's mic amplitude, 6 dB a segment) in the
// S-meter's colours, so you can see when you are too loud; -1: not FM, the power level as before. 1.5 (#76): the
// digital modes too, from the loudest mic sample of the last 100 ms (the samples the vocoder gets, 6 dB a segment)

void line(int x0, int y0, int x1, int y1, int w, color_t c)
{
	int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1, sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx - dy;
	for (;;) {
		gfx_fill(x0 - w / 2, y0 - w / 2, w, w, c);
		if (x0 == x1 && y0 == y1) break;
		int e2 = 2 * e;
		if (e2 > -dy) { e -= dy; x0 += sx; }
		if (e2 < dx) { e += dx; y0 += sy; }
	}
}

void circle(int cx, int cy, int d, color_t c, color_t bg)	// a filled disc, row by row (no corner stubs)
{
	(void)bg;
	int r2 = d * d;					// in half pixels: (2dy+1)^2 + (2dx+1)^2 <= d^2
	for (int y = 0; y < d; y++) {
		int dy = 2 * y + 1 - d, w = 0;
		while (w < d && (2 * w + 1 - d) * (2 * w + 1 - d) + dy * dy > r2) w++;
		if (w < d) gfx_fill(cx - d / 2 + w, cy - d / 2 + y, d - 2 * w, 1, c);
	}
}

void nav_tri(int x0, int y0, int x1, int y1, int x2, int y2, color_t c)	// a filled triangle, row by row
{
	int t;
	if (y0 > y1) { t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }
	if (y1 > y2) { t = y1; y1 = y2; y2 = t; t = x1; x1 = x2; x2 = t; }
	if (y0 > y1) { t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }
	for (int y = y0; y <= y2; y++) {
		int xa = y2 == y0 ? x0 : x0 + (x2 - x0) * (y - y0) / (y2 - y0);
		int xb = y < y1 ? (y1 == y0 ? x1 : x0 + (x1 - x0) * (y - y0) / (y1 - y0)) : (y2 == y1 ? x1 : x1 + (x2 - x1) * (y - y1) / (y2 - y1));
		if (xa > xb) { t = xa; xa = xb; xb = t; }
		gfx_fill(xa, y, xb - xa + 1, 1, c);
	}
}

int text_wrap(const char *s, char out[3][52])	// word wrap into up to 3 lines of a bubble (184 pixels)
{
	int n = 0, len = (int)strlen(s), i = 0;
	while (i < len && n < 3) {
		while (s[i] == ' ') i++;
		int end = i, brk = -1;
		char ln[52];
		while (end < len && end - i < 50) {
			int next = end + ui_utf8_char_bytes(s + end);
			if (next - i > 50) break;
			memcpy(ln, s + i, (size_t)(next - i)); ln[next - i] = 0;
			if (gfx_text_w(&f_tiny, ln) > 184) break;
			if (s[end] == ' ') brk = end;
			end = next;
		}
		if (end < len && brk > i && n < 2) end = brk;	// break at the last space that fits
		memcpy(out[n], s + i, (size_t)(end - i)); out[n][end - i] = 0;
		n++; i = end;
	}
	return n ? n : (out[0][0] = 0, 1);
}
// An empty screen, iPhone style: the app's tile in a card with a line or two about what will show here
void empty_card_at(int y, int icon, color_t col, const char *l1, const char *l2, const char *l3)
{
	gfx_round(CARD_X, y, CARD_W, l3 ? 166 : 150, 14, C_CARD, C_BG);
	gfx_round(SAFE_W / 2 - 27, y + 18, 54, 54, 14, col, C_CARD);
	gfx_icon(SAFE_W / 2 - 15, y + 30, icons[icon], ICON_SIZE, C_WHITE, col);
	gfx_text_c(&f_small, SAFE_W / 2, y + 86, l1, C_TEXT, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, y + 112, l2, C_DIM, C_CARD);
	if (l3) gfx_text_c(&f_tiny, SAFE_W / 2, y + 128, l3, C_DIM, C_CARD);
}
void empty_card(int icon, color_t col, const char *l1, const char *l2) { empty_card_at(LIST_Y, icon, col, l1, l2, 0); }
