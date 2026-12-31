// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: when the screen goes to sleep and what wakes it (main.c does it; here so the PC can test it).
// #281: a signal wakes it once, as it starts, and the Backlight time then runs as after a key. Until now it woke for as
// long as the signal was there: a long one had the screen off and on again (with a full redraw) every Backlight time
#pragma once
#include <stdint.h>
enum { IDLE_NONE, IDLE_WAKE, IDLE_SLEEP };
typedef struct { uint32_t ms, hz; uint8_t rx; } idle_t;	// ms: since the last key or new signal; hz, rx: as last seen
typedef struct {
	uint8_t lit;		// the screen is lit
	uint8_t held;		// a key or PTT is down
	uint8_t wake;		// something else wants it lit (a page, the PC)
	uint8_t rx, on_rx;	// receiving; Settings > When idle has "+ signal"
	uint32_t scan_hz;	// scanning: the frequency, else 0
	uint32_t limit;		// Settings > Backlight in ms, 0 always on
} idle_in_t;
static inline int idle_step(idle_t *s, const idle_in_t *in, uint32_t dt)
{
	// a scan set to move on after 5 s can go from one busy channel to the next with no gap: a new signal too
	int fresh = in->rx && (!s->rx || (in->scan_hz && s->hz && in->scan_hz != s->hz));
	s->rx = in->rx; s->hz = in->scan_hz;
	if (in->wake || (fresh && in->on_rx)) { s->ms = 0; return in->lit ? IDLE_NONE : IDLE_WAKE; }
	if (in->held) { s->ms = 0; return IDLE_NONE; }
	s->ms += dt;
	return in->lit && in->limit && s->ms > in->limit ? IDLE_SLEEP : IDLE_NONE;
}
