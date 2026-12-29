// SPDX-License-Identifier: GPL-3.0-or-later
#include "overlay.h"
#include "draw.h"
#include "fonts.h"
#include "mini.h"

void toast_show(ui_toast_t *toast, int home, const char *s, color_t c)	// a toast in a colour (the mode button: the mode's own)
{
	// 1.3: a message too long for one line of the small type goes on two lines of the tiny one (it was cut off at both ends)
	char l1[80] = {0}, l2[80];
	int n = utf8_prefix_len(s, (int)sizeof l1 - 1);
	memcpy(l1, s, n);
	l2[0] = 0;
	if (s != toast->text) memcpy(toast->text, l1, sizeof toast->text);
	toast->color = c; toast->sequence++;
	int room = home ? 196 : SAFE_W - 24;
	const font_t *f = gfx_text_w(&f_med, l1) <= room ? &f_med : &f_small;
	char *nl = 0;				// (two lines as written: "...\n...")
	for (char *q = l1; *q; q++) if (*q == '\n') { nl = q; break; }
	if (nl) { strcpy(l2, nl + 1); *nl = 0; f = &f_tiny; }
	else if (gfx_text_w(f, l1) > room) {
		int n = (int)strlen(l1), best = -1, bd = 999;
		for (int i = 1; i < n - 1; i++) if (l1[i] == ' ') { int d = i > n / 2 ? i - n / 2 : n / 2 - i; if (d < bd) { bd = d; best = i; } }
		f = &f_tiny;
		if (best > 0 && gfx_text_w(f, l1) > room) { strcpy(l2, l1 + best + 1); l1[best] = 0; }
	}
	color_t fg = c == C_GROUP ? C_TEXT : ink_on(c);	// 1.5: black on the light colours (ink_on)
	toast->remaining_ms = l2[0] ? 2500 : 1500;		// two lines take longer to read
	if (home) {			// home: the message takes the place of the GPS card for a moment
		gfx_round(4, 274, 212, 32, 12, c, C_BG);
		if (l2[0]) { gfx_text_c(f, SAFE_W / 2, 275, l1, fg, c); gfx_text_c(f, SAFE_W / 2, 290, l2, fg, c); }
		else gfx_text_c(f, SAFE_W / 2, f == &f_med ? 278 : f == &f_small ? 280 : 283, l1, fg, c);
		return;
	}
	// elsewhere: over the hint line at the bottom, below the lists and cards
	int w1 = gfx_text_w(f, l1), w2 = l2[0] ? gfx_text_w(f, l2) : 0, w = (w1 > w2 ? w1 : w2) + (f == &f_med ? 28 : 24);
	if (w > SAFE_W) w = SAFE_W;
	if (l2[0]) {
		gfx_round(SAFE_W / 2 - w / 2, 275, w, 33, 14, c, C_BG);
		gfx_text_c(f, SAFE_W / 2, 276, l1, fg, c); gfx_text_c(f, SAFE_W / 2, 291, l2, fg, c);
		return;
	}
	gfx_round(SAFE_W / 2 - w / 2, 277, w, 30, 15, c, C_BG);
	gfx_text_c(f, SAFE_W / 2, f == &f_med ? 280 : f == &f_small ? 283 : 285, l1, fg, c);
}

void toast_repaint(ui_toast_t *toast, int home)
{
	uint32_t ms = toast->remaining_ms;
	toast_show(toast, home, toast->text, toast->color);
	toast->remaining_ms = ms;
}

int toast_expired(ui_toast_t *toast, uint32_t ms)
{
	if (!toast->remaining_ms) return 0;
	toast->remaining_ms = toast->remaining_ms > ms ? toast->remaining_ms - ms : 0;
	return !toast->remaining_ms;
}
