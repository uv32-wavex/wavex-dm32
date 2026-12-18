// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

void radiochk_draw(int full);
void radiochk_key(int key);
void dmrchk_draw(int full);
void dmrchk_tick(uint32_t ms, int visible);
void dmrchk_key(int key);
