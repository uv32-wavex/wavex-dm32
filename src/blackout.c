// SPDX-License-Identifier: GPL-3.0-or-later
#include "blackout.h"
#include <stdint.h>

static uint8_t blackout_state;

int blackout_on(void) { return blackout_state; }

void blackout_set(int on)
{
	blackout_state = (uint8_t)(on != 0);
}

void blackout_toggle(void) { blackout_set(!blackout_state); }
