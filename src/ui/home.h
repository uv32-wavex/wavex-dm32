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
char *home_heard(char *t);	// DMR: "LH N0CALL Joe  3m", who was heard last here; "" nobody (t: 80 bytes)
void home_heard_tick(uint32_t ms, int visible);
void home_gps(void);
void home_update_mic(int visible);
void home_digital_refresh(int visible);
void home_live(void);
extern int pttb_hold;		// (PR #204) SK1 / SK2 hold is transmitting on side B
int side_b_now(void);
