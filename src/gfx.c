// SPDX-License-Identifier: GPL-3.0-or-later
#include "gfx.h"

color_t gfx_pal[6] = { RGB(0, 0, 0), RGB(28, 28, 30), RGB(44, 44, 46), RGB(58, 58, 60), RGB(255, 255, 255), RGB(142, 142, 147) };
void gfx_theme(int t)
{
	static const color_t th[9][6] = {
		{ RGB(0, 0, 0), RGB(28, 28, 30), RGB(44, 44, 46), RGB(58, 58, 60), RGB(255, 255, 255), RGB(142, 142, 147) },	// WaveX
		{ RGB(0, 0, 0), RGB(34, 0, 0), RGB(56, 4, 4), RGB(76, 12, 12), RGB(255, 48, 40), RGB(160, 36, 30) },		// Night red
		{ RGB(0, 0, 0), RGB(24, 16, 6), RGB(44, 30, 10), RGB(64, 42, 14), RGB(255, 152, 24), RGB(176, 104, 24) },	// Black/orange
		{ RGB(242, 242, 247), RGB(255, 255, 255), RGB(229, 229, 234), RGB(205, 205, 212), RGB(0, 0, 0), RGB(108, 108, 114) },	// Light
		{ RGB(2, 10, 28), RGB(10, 28, 58), RGB(18, 44, 84), RGB(30, 62, 110), RGB(230, 244, 255), RGB(120, 160, 200) },	// Deep sea
		{ RGB(18, 18, 18), RGB(40, 40, 42), RGB(58, 58, 60), RGB(80, 80, 84), RGB(255, 170, 60), RGB(150, 150, 154) },	// Graphite
		{ RGB(255, 255, 255), RGB(232, 232, 232), RGB(208, 208, 208), RGB(176, 176, 176), RGB(0, 0, 0), RGB(30, 30, 30) },	// High contrast
		{ RGB(255, 236, 244), RGB(255, 250, 252), RGB(255, 214, 232), RGB(240, 170, 205), RGB(110, 20, 70), RGB(190, 90, 140) },	// Pink
		{ RGB(0, 8, 2), RGB(4, 26, 8), RGB(8, 40, 14), RGB(14, 58, 22), RGB(64, 255, 110), RGB(34, 160, 66) },		// 1.2: Green
	};
	if (t < 0 || t > 8) t = 0;
	for (int i = 0; i < 6; i++) gfx_pal[i] = th[t][i];
}

color_t gfx_blend(color_t fg, color_t bg, unsigned a)	// a: 0..15
{
	if (a == 0) return bg;
	if (a >= 15) return fg;
	unsigned r = ((fg >> 11) * a + (bg >> 11) * (15 - a)) / 15;
	unsigned g = (((fg >> 5) & 63) * a + ((bg >> 5) & 63) * (15 - a)) / 15;
	unsigned b = ((fg & 31) * a + (bg & 31) * (15 - a)) / 15;
	return (color_t)((r << 11) | (g << 5) | b);
}

static int clip(int *x, int *y, int *w, int *h)
{
	if (*x < 0) { *w += *x; *x = 0; }
	if (*y < 0) { *h += *y; *y = 0; }
	if (*x + *w > SAFE_W) *w = SAFE_W - *x;
	if (*y + *h > SAFE_H) *h = SAFE_H - *y;
	return *w > 0 && *h > 0;
}

void gfx_fill(int x, int y, int w, int h, color_t c)
{
	if (!clip(&x, &y, &w, &h)) return;
	disp_window(SAFE_X + x, SAFE_Y + y, w, h);
	disp_color(c, (uint32_t)w * h);
}

void gfx_clear(color_t c)
{
	disp_window(0, 0, LCD_W, LCD_H);
	disp_color(c, (uint32_t)LCD_W * LCD_H);
}

// A filled rectangle with round corners; the corners' edge pixels blended into bg for a smooth curve
void gfx_round(int x, int y, int w, int h, int r, color_t c, color_t bg)
{
	gfx_round2(x, y, w, h, r, c, bg, bg);
}

static void round_any(int x, int y, int w, int h, int r, color_t c, color_t bg_top, color_t bg_bot, int top, int bot);
// Row i (from the edge) of a w-wide rectangle with corners of radius r: c, the corners' pixels blended into bg by
// 4 x 4 sampling of the circle
void gfx_round_row(color_t *row, int ww, int r, int i, color_t c, color_t bg)
{
	for (int k = 0; k < ww; k++) row[k] = c;
	if (i >= r) return;			// between the corners
	for (int k = 0; k < r; k++) {
		int in = 0;
		for (int sy = 0; sy < 4; sy++)
			for (int sx = 0; sx < 4; sx++) {
				int dx = 8 * r - (8 * k + 2 * sx + 1), dy = 8 * r - (8 * i + 2 * sy + 1);	// 1/8 px from centre
				if (dx * dx + dy * dy <= 64 * r * r) in++;
			}
		color_t p = gfx_blend(c, bg, (unsigned)(in * 15 + 8) / 16);
		row[k] = p;
		row[ww - 1 - k] = p;
	}
}
void gfx_round2(int x, int y, int w, int h, int r, color_t c, color_t bg_top, color_t bg_bot)
{
	round_any(x, y, w, h, r, c, bg_top, bg_bot, 1, 1);
}
void gfx_round_tb(int x, int y, int w, int h, int r, color_t c, color_t bg, int top, int bottom)
{
	round_any(x, y, w, h, r, c, bg, bg, top, bottom);
}
static void round_any(int x, int y, int w, int h, int r, color_t c, color_t bg_top, color_t bg_bot, int top, int bot)
{
	if (2 * r > h) r = h / 2;
	if (2 * r > w) r = w / 2;
	color_t row[LCD_W];
	for (int pass = 0; pass < 2; pass++)
	for (int i = 0; i < r && (pass ? bot : top); i++) {
		color_t bg = pass ? bg_bot : bg_top;
		// coverage of each pixel of row i in the corner, by 4x4 sampling of the circle
		int ww = w > LCD_W ? LCD_W : w;
		gfx_round_row(row, ww, r, i, c, bg);
		{
			int xx = x, cw = ww, cy = pass ? y + h - 1 - i : y + i, ch = 1, skip = 0;
			if (xx < 0) skip = -xx;
			if (clip(&xx, &cy, &cw, &ch)) {
				disp_window(SAFE_X + xx, SAFE_Y + cy, cw, 1);
				disp_push(row + skip, (uint32_t)cw);
			}
		}
	}
	gfx_fill(x, y + (top ? r : 0), w, h - (top ? r : 0) - (bot ? r : 0), c);
}

static const glyph_t *find(const font_t *f, char ch)
{
	for (int i = 0; i < f->n; i++)
		if (f->g[i].ch == (uint8_t)ch) return &f->g[i];
	return f->n ? &f->g[0] : 0;
}

int gfx_text_w(const font_t *f, const char *s)
{
	int w = 0;
	for (; *s; s++) { const glyph_t *g = find(f, *s); if (g) w += g->adv; }
	return w;
}

int gfx_text(const font_t *f, int x, int y, const char *s, color_t fg, color_t bg)
{
	color_t px[64];
	color_t lut[16];
	for (int a = 0; a < 16; a++) lut[a] = gfx_blend(fg, bg, (unsigned)a);
	for (; *s; s++) {
		const glyph_t *g = find(f, *s);
		if (!g) continue;
		int gx = x + g->x0, stride = (g->w + 1) / 2;
		const uint8_t *b = f->bits + g->off;
		for (int row = 0; row < f->h; row++) {
			int yy = y + row;
			if (yy < 0 || yy >= SAFE_H) continue;
			int x0 = gx, n = g->w, skip = 0;
			if (x0 < 0) { skip = -x0; n -= skip; x0 = 0; }
			if (x0 + n > SAFE_W) n = SAFE_W - x0;
			if (n <= 0 || n > 64) continue;
			for (int k = 0; k < n; k++) {
				int c = k + skip;
				uint8_t v = b[row * stride + c / 2];
				px[k] = lut[(c & 1) ? (v & 15) : (v >> 4)];
			}
			disp_window(SAFE_X + x0, SAFE_Y + yy, n, 1);
			disp_push(px, (uint32_t)n);
		}
		x += g->adv;
	}
	return x;
}

// Copyright (C) 2026 Manuel - EA7JRS: text drawn without clearing first (issue #74). The panel has no frame buffer and
// is written while it refreshes, so a clear followed by the text shows as a blink: each row here is made in RAM with its
// background and the glyphs over it, and the rectangle goes to the panel in one window
void gfx_text_round(int x, int y, int w, int h, int r, color_t c, color_t bg, const gfx_item_t *it, int n)
{
	if (2 * r > h) r = h / 2;
	if (2 * r > w) r = w / 2;
	if (w > SAFE_W) w = SAFE_W;
	int x0 = x, y0 = y, cw = w, ch = h;
	if (!clip(&x0, &y0, &cw, &ch)) return;
	color_t row[SAFE_W];
	disp_window(SAFE_X + x0, SAFE_Y + y0, cw, ch);
	for (int yy = y0; yy < y0 + ch; yy++) {
		int i = yy - y, j = y + h - 1 - yy;		// rows from the top and from the bottom
		if (i < r) gfx_round_row(row, w, r, i, c, bg);
		else if (j < r) gfx_round_row(row, w, r, j, c, bg);
		else for (int k = 0; k < w; k++) row[k] = c;
		for (int m = 0; m < n; m++) {
			const font_t *f = it[m].f;
			int fr = yy - it[m].y;
			if (!f || !it[m].s || fr < 0 || fr >= f->h) continue;
			int gx0 = it[m].x;
			for (const char *s = it[m].s; *s && gx0 < x + w; s++) {
				const glyph_t *g = find(f, *s);
				if (!g) continue;
				int gx = gx0 + g->x0, stride = (g->w + 1) / 2;
				const uint8_t *b = f->bits + g->off + fr * stride;
				for (int k = 0; k < g->w; k++) {
					int px = gx + k - x;
					if (px < 0 || px >= w) continue;
					uint8_t v = b[k / 2], a = (k & 1) ? (v & 15) : (v >> 4);
					if (a) row[px] = gfx_blend(it[m].fg, row[px], a);
				}
				gx0 += g->adv;
			}
		}
		disp_push(row + (x0 - x), (uint32_t)cw);
	}
}
void gfx_row(int x, int y, const color_t *px, int w)	// one row of pixels made by the caller
{
	int x0 = x, y0 = y, h = 1;
	if (!clip(&x0, &y0, &w, &h)) return;
	disp_window(SAFE_X + x0, SAFE_Y + y0, w, 1);
	disp_push(px + (x0 - x), (uint32_t)w);
}
void gfx_text_panel(int x, int y, int w, int h, color_t bg, const gfx_item_t *it, int n)
{
	gfx_text_round(x, y, w, h, 0, bg, bg, it, n);
}
void gfx_text_box(const font_t *f, int x, int y, int w, int h, int tx, int ty, const char *s, color_t fg, color_t bg)
{
	gfx_item_t it = { f, (int16_t)(x + tx), (int16_t)(y + ty), fg, s };
	gfx_text_panel(x, y, w, h, bg, &it, 1);
}

int gfx_text_c(const font_t *f, int cx, int y, const char *s, color_t fg, color_t bg)
{
	return gfx_text(f, cx - gfx_text_w(f, s) / 2, y, s, fg, bg);
}

int gfx_text_r(const font_t *f, int rx, int y, const char *s, color_t fg, color_t bg)
{
	return gfx_text(f, rx - gfx_text_w(f, s), y, s, fg, bg);
}

// A size x size icon, 4-bit coverage, rows packed two pixels a byte
void gfx_icon(int x, int y, const uint8_t *mask, int size, color_t fg, color_t bg)
{
	color_t lut[16], px[64];
	for (int a = 0; a < 16; a++) lut[a] = gfx_blend(fg, bg, (unsigned)a);
	int stride = (size + 1) / 2;
	for (int row = 0; row < size; row++) {
		for (int k = 0; k < size && k < 64; k++) {
			uint8_t v = mask[row * stride + k / 2];
			px[k] = lut[(k & 1) ? (v & 15) : (v >> 4)];
		}
		int xx = x, yy = y + row, w = size, h = 1;
		if (!clip(&xx, &yy, &w, &h)) continue;
		disp_window(SAFE_X + xx, SAFE_Y + yy, w, 1);
		disp_push(px + (xx - x), (uint32_t)w);
	}
}
