// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

// The big caller screen (Settings > Display & sound > Big caller): a DMR call heard on the home screen fills it
void caller_track(uint32_t ms);		// every UI tick: follows the calls heard (start, end, time, voice frames)
int caller_open_now(void);		// a call to show: the setting on, a DMR call playing, not sent away by a key
int caller_done(void);			// up now: back home (the call ended 3 s ago, or we transmit)
void caller_draw(int full);		// full: the whole screen; else what changed
void caller_draw_full(void);
void caller_key(int key);		// any key: home, and this call stays there
