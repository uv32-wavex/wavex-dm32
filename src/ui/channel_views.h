// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "radio.h"
#include <stdint.h>

void channels_open(int zone);
void channels_draw(void);
void channels_key(int key);
int channels_back(void);
void zones_open(void);
void zones_draw(void);
void zones_key(int key);
int zones_edit_key(int key);
void find_open(void);
void find_draw(void);
void find_key(int key);
int find_back(void);
void ched_draw(void);
void ched_key(int key);
void channel_delete_elapsed(uint32_t ms);
void channel_name_elapsed(uint32_t ms);
void ched_new_tetra(const chan_t *c);	// the editor on a new TETRA channel, its zone to pick there too
void tetra_zone_name(char *t, uint32_t hz);	// the zone for a TETRA channel on hz, one per 10 MHz: "TETRA 420-430" (t: 17)
int tetra_zone(uint32_t hz);		// that zone among yours, -1 if there is none yet
