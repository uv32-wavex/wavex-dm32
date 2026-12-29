// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "gfx.h"

typedef struct {
	char frequency[8];
	char channel[6];
	int wide;
} ui_home_entry_t;

void home_render(const ui_home_entry_t *entry);
void home_draw_frequency(const ui_home_entry_t *entry);
void home_name(void);
void home_pills(void);
void home_meter(void);
void home_info(void);
void home_side_b(void);
const char *home_other_zone(void);	// the lower card's zone, "VFO" (or "-": no other side yet)
void home_gps(void);
void home_update_mic(int visible);
void home_digital_refresh(int visible);
void home_live(void);
extern int pttb_hold;		// (PR #204) SK1 / SK2 hold is transmitting on side B
int side_b_now(void);
