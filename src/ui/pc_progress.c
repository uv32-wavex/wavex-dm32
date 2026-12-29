// SPDX-License-Identifier: GPL-3.0-or-later
#include "pc_progress.h"
#include "board.h"
#include "chrome.h"
#include "fonts.h"
#include "format.h"
#include "icons.h"
#include "mini.h"
#include "ui.h"
#include "draw.h"
#include "language.h"

// 1.3.1: what the PC is doing over the cable (the Channel Manager, the website's pages), on the whole screen: what it
// is, a bar and "n of m", "Keep the cable in"; then a page that says it is done, for a few seconds or until a key.
// The screen it was on comes back after. Kept lit meanwhile (main.c, ui_pc_active). Not over the power-on PIN.
static struct {
	uint32_t note_at, finished_at, drawn_at;
	ui_screen_t previous;
	int finished, settings;
	char title[48];
} pc;
static int pc_has(const char *s, const char *w)	// w somewhere in s
{
	for (; *s; s++) { const char *a = s, *b = w; while (*a && *b && *a == *b) { a++; b++; } if (!*b) return 1; }
	return 0;
}
int pc_progress_active(ui_screen_t screen) { return screen == S_PC || (pc.note_at && millis() - pc.note_at < 3000u); }
static int pc_icon(const char *w)
{
	return pc_has(w, "ettings") ? IC_SETTINGS : pc_has(w, "IDs") ? IC_CONTACTS : pc_has(w, "epeaters") ? IC_REPEAT
	     : pc_has(w, "atellites") ? IC_SAT : pc_has(w, "icture") ? IC_IMAGE : pc_has(w, "GPS") ? IC_GPS : IC_ZONES;
}
static void pc_text_c(int y, const char *t, int big, color_t fg)	// centred, the largest type that fits the width
{
	const font_t *f = big && gfx_text_w(&f_big, t) <= SAFE_W - 16 ? &f_big : gfx_text_w(&f_med, t) <= SAFE_W - 16 ? &f_med : &f_small;
	gfx_text_c(f, SAFE_W / 2, f == &f_big ? y : f == &f_med ? y + 4 : y + 7, t, fg, C_BG);
}
static void pc_bar(uint32_t done, uint32_t total)
{
	char t[32], *p;
	gfx_fill(0, 196, SAFE_W, 44, C_BG);
	if (!total) return;
	uint32_t w = done >= total ? 196u : 196u * done / total;
	gfx_round(22, 198, 196, 14, 7, C_CARD, C_BG);
	if (w >= 14) gfx_round(22, 198, (int)w, 14, 7, C_TEAL, C_CARD);
	p = put_u(t, done, 1, ' '); p = put_s(p, ui_tr(TXT_PC_COUNT_SEPARATOR)); put_u(p, total, 1, ' ');
	gfx_text_c(&f_small, SAFE_W / 2, 218, t, C_DIM, C_BG);
}
// The original English status still controls icons, errors and expiry.
static const char *pc_title_text(const char *title)
{
	static const ui_text_id_t ids[] = {
		TXT_PC_READ_SETTINGS,
		TXT_PC_WRITE_SETTINGS,
		TXT_PC_SETTINGS_SAVED,
		TXT_PC_SETTINGS_FAILED,
		TXT_PC_WRITE_BOOT,
		TXT_PC_BOOT_WRITTEN,
		TXT_PC_WRITE_IDS,
		TXT_PC_IDS_WRITTEN,
		TXT_PC_WRITE_REPEATERS,
		TXT_PC_REPEATERS_WRITTEN,
		TXT_PC_WRITE_CHANNELS,
		TXT_PC_CHANNELS_WRITTEN,
		TXT_PC_READ_CHANNELS,
		TXT_PC_CONTACTS_WRITTEN,
		TXT_PC_READ_CONTACTS,
		TXT_PC_WAYPOINTS_WRITTEN,
		TXT_PC_READ_WAYPOINTS,
		TXT_PC_READ_GPS_TRACK,
		TXT_PC_SATELLITES_WRITTEN,
		TXT_PC_WRITE_SATELLITES,
		TXT_PC_READ_BOOT,
		TXT_PC_READ_IDS,
		TXT_PC_READ_REPEATERS,
		TXT_PC_READ_SATELLITES,
		TXT_PC_READ_ZONES,
	};
	for (unsigned i = 0; i < sizeof ids / sizeof ids[0]; i++)
		if (!strcmp(title, ui_tr_english(ids[i]))) return ui_tr(ids[i]);
	return title;
}
static void pc_progress_draw(uint32_t done, uint32_t total)
{
	color_t c = pc.finished ? (pc_has(pc.title, "failed") ? C_RED : C_GREEN) : C_TEAL;
	char l1[80], *nl = 0;
	const char *title = pc_title_text(pc.title);
	int n = utf8_prefix_len(title, (int)sizeof l1 - 1);
	memcpy(l1, title, n); l1[n] = 0;
	for (char *q = l1; *q; q++) if (*q == '\n') { nl = q; *q = 0; break; }
	gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG);
	status_bar();
	gfx_text_c(&f_med, SAFE_W / 2, 34, pc.finished ? ui_tr(TXT_PC_DONE) : ui_tr(TXT_VAL_PC_LINK), C_DIM, C_BG);
	gfx_round(83, 70, 54, 54, 14, c, C_BG);
	gfx_icon(95, 82, icons[pc_icon(pc.title)], ICON_SIZE, C_WHITE, c);
	pc_text_c(136, l1, 1, C_TEXT);
	if (nl) pc_text_c(170, nl + 1, 0, pc.finished ? C_GREEN : C_TEXT);
	if (!pc.finished) {
		pc_bar(done, total);
		gfx_text_c(&f_small, SAFE_W / 2, 262, ui_tr(TXT_PC_KEEP_CABLE), C_TEXT, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 284, ui_tr(TXT_PC_RADIO_ON), C_DIM, C_BG);
	} else gfx_text_c(&f_tiny, SAFE_W / 2, 290, ui_tr(TXT_PC_BACK_HINT), C_DIM, C_BG);
}
static void pc_progress_leave(ui_screen_t *screen)
{
	if (*screen != S_PC) return;
	*screen = pc.previous; pc.finished = 0; pc.title[0] = 0;
	disp_wake();			// 1.8 (#215): a screen left black after a cable session comes back here
	ui_redraw();
}
void pc_progress_note(ui_screen_t *screen, const char *what, uint32_t done, uint32_t total, int fin)
{
	char t[48];
	if (*screen == S_PIN) return;				// (locked: the PIN screen stays)
	strncpy(t, what, sizeof t - 1); t[sizeof t - 1] = 0;
	if (t[0] >= 'a' && t[0] <= 'z') t[0] = (char)(t[0] - 32);	// "writing channels" -> "Writing channels"
	uint32_t now = millis(); pc.note_at = now ? now : 1;
	if (*screen != S_PC) { pc.previous = *screen; *screen = S_PC; pc.title[0] = 0; }
	if (fin) { pc.finished = 1; pc.finished_at = pc.note_at; pc.settings = pc_has(t, "off and on"); strcpy(pc.title, t); pc_progress_draw(0, 0); return; }
	if (pc.finished || strcmp(t, pc.title)) { pc.finished = 0; strcpy(pc.title, t); pc_progress_draw(done, total); pc.drawn_at = pc.note_at; return; }
	if (pc.drawn_at && pc.note_at - pc.drawn_at < 150u) return;		// the same job: the bar only, at most every 150 ms
	pc.drawn_at = pc.note_at; pc_bar(done, total);
}
void pc_progress_tick(ui_screen_t *screen)			// from ui_tick: back to the screen it was on
{
	if (*screen != S_PC) return;
	uint32_t now = millis();
	if (pc.finished ? now - pc.finished_at > (pc.settings ? 15000u : 4000u) : now - pc.note_at > 3000u) pc_progress_leave(screen);
}


void pc_progress_redraw(void) { pc_progress_draw(0, 0); }
void pc_progress_key(ui_screen_t *screen) { if (pc.finished) pc_progress_leave(screen); }
