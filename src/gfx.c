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

static void round_any(int x, int y, int w, int h, int r, color_t c, color_t bg_top, color_t bg_bot, int top, int bot, int preserve_corners);
void gfx_round2(int x, int y, int w, int h, int r, color_t c, color_t bg_top, color_t bg_bot)
{
	round_any(x, y, w, h, r, c, bg_top, bg_bot, 1, 1, 0);
}
void gfx_round_tb(int x, int y, int w, int h, int r, color_t c, color_t bg, int top, int bottom)
{
	round_any(x, y, w, h, r, c, bg, bg, top, bottom, 0);
}
static void round_any(int x, int y, int w, int h, int r, color_t c, color_t bg_top, color_t bg_bot, int top, int bot, int preserve_corners)
{
	if (2 * r > h) r = h / 2;
	if (2 * r > w) r = w / 2;
	color_t row[LCD_W];
	for (int pass = 0; pass < 2; pass++)
	for (int i = 0; i < r && (pass ? bot : top); i++) {
		color_t bg = pass ? bg_bot : bg_top;
		// coverage of each pixel of row i in the corner, by 4x4 sampling of the circle
		int ww = w > LCD_W ? LCD_W : w, trim = 0;
		for (int k = 0; k < ww; k++) row[k] = c;
		for (int k = 0; k < r; k++) {
			int in = 0;
			for (int sy = 0; sy < 4; sy++)
				for (int sx = 0; sx < 4; sx++) {
					int dx = 8 * r - (8 * k + 2 * sx + 1), dy = 8 * r - (8 * i + 2 * sy + 1);	// 1/8 px from centre
					if (dx * dx + dy * dy <= 64 * r * r) in++;
				}
			if (preserve_corners && !in) trim = k + 1;
			color_t p = gfx_blend(c, bg, (unsigned)(in * 15 + 8) / 16);
			row[k] = p;
			row[ww - 1 - k] = p;
		}
		{
			int xx = x + trim, cw = ww - 2 * trim, cy = pass ? y + h - 1 - i : y + i, ch = 1, skip = trim;
			if (xx < 0) skip -= xx;
			if (clip(&xx, &cy, &cw, &ch)) {
				disp_window(SAFE_X + xx, SAFE_Y + cy, cw, 1);
				disp_push(row + skip, (uint32_t)cw);
			}
		}
	}
	gfx_fill(x, y + (top ? r : 0), w, h - (top ? r : 0) - (bot ? r : 0), c);
}

static int corner_cov(int r, int k, int i)	// 0..16: how much of pixel (k, i) of an r corner is inside the circle
{
	if (k >= r || i >= r) return 16;
	int in = 0;
	for (int sy = 0; sy < 4; sy++)
		for (int sx = 0; sx < 4; sx++) {
			int dx = 8 * r - (8 * k + 2 * sx + 1), dy = 8 * r - (8 * i + 2 * sy + 1);
			if (dx * dx + dy * dy <= 64 * r * r) in++;
		}
	return in;
}

// A rounded rect in c with a rounded inset in fill, t px in; the inset's corners also respect the outer curve
void gfx_round_ring(int x, int y, int w, int h, int r, int t, color_t c, color_t fill, color_t bg)
{
	round_any(x, y, w, h, r, c, bg, bg, 1, 1, 1);
	int ri = r - t, iw = w - 2 * t, ih = h - 2 * t;
	if (ri < 0) ri = 0;
	if (iw <= 0 || ih <= 0) return;
	if (iw > LCD_W) iw = LCD_W;
	color_t row[LCD_W];
	for (int i = 0; i < ri; i++) {
		for (int k = 0; k < iw; k++) row[k] = fill;
		for (int k = 0; k < ri; k++) {
			color_t p = gfx_blend(fill, c, (unsigned)(corner_cov(ri, k, i) * 15 + 8) / 16);
			p = gfx_blend(p, bg, (unsigned)(corner_cov(r, k + t, i + t) * 15 + 8) / 16);
			row[k] = p;
			row[iw - 1 - k] = p;
		}
		for (int pass = 0; pass < 2; pass++) {
			int xx = x + t, cw = iw, cy = pass ? y + t + ih - 1 - i : y + t + i, ch = 1, skip = 0;
			if (xx < 0) skip = -xx;
			if (clip(&xx, &cy, &cw, &ch)) {
				disp_window(SAFE_X + xx, SAFE_Y + cy, cw, 1);
				disp_push(row + skip, (uint32_t)cw);
			}
		}
	}
	gfx_fill(x + t, y + t + ri, iw, ih - 2 * ri, fill);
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
