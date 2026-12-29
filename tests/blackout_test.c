// SPDX-License-Identifier: GPL-3.0-or-later
// Blackout: rapid toggles, exact restore, and auto themes that cannot override the overlay.
#include <stdio.h>
#include <string.h>
#include "../src/blackout.h"
#include "../src/gfx.h"

static int checks, fails;
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL %s\n", what); } } while (0)

void disp_init(void) {}
void disp_wake(void) {}
void disp_window(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }
void disp_color(color_t c, uint32_t n) { (void)c; (void)n; }
void disp_push(const color_t *px, uint32_t n) { (void)px; (void)n; }

int main(void)
{
	color_t saved_bg, saved_tx;
	CHECK(!blackout_on(), "starts off");
	gfx_theme(3);
	saved_bg = C_BG; saved_tx = C_TEXT;
	CHECK(saved_bg != RGB(0, 0, 0) || saved_tx != RGB(220, 24, 16), "light theme is not the blackout palette");

	blackout_set(1);
	gfx_theme(3);
	CHECK(blackout_on(), "on");
	CHECK(C_BG == RGB(0, 0, 0), "blackout background is black");
	CHECK(C_TEXT == RGB(220, 24, 16), "blackout text is red");
	CHECK(gfx_out_mode == 6, "blackout remaps fixed colours");
	CHECK(gfx_out(C_GREEN) != C_GREEN, "green is remapped");

	gfx_theme(0);	// an auto theme tick must not leave the overlay
	CHECK(C_BG == RGB(0, 0, 0) && C_TEXT == RGB(220, 24, 16), "auto theme cannot override blackout");

	for (int i = 0; i < 20; i++) blackout_toggle();
	CHECK(blackout_on(), "even toggles from on stay on");
	blackout_toggle();
	CHECK(!blackout_on(), "one more toggle restores off");
	gfx_theme(3);
	CHECK(C_BG == saved_bg && C_TEXT == saved_tx, "saved light theme returns");
	CHECK(gfx_out_mode == 0, "light theme output mode returns");

	blackout_toggle();
	gfx_theme(8);
	CHECK(blackout_on() && C_BG == RGB(0, 0, 0), "toggle on from green theme");
	blackout_toggle();
	gfx_theme(8);
	CHECK(!blackout_on() && C_TEXT == RGB(64, 255, 110), "green theme restored");

	printf("%d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
